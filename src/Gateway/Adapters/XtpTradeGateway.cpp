// XTP Cash Equities / ETF Trade Gateway Plugin Skeleton (Step 2 ready).
// Demonstrates the exact C ABI plugin contract, int64_t <-> XTP field mapping
// (fixing XTP_POSITION_EFFECT_INIT, OrderType/TIF, BusinessType, synchronous order_xtp_id,
// and direct order_client_id mapping), with zero hot-path locks/allocations/WtKVCache.

#include <atomic>
#include <cstring>
#include <string>

#include "Common/Clock.h"
#include "Common/Macros.h"
#include "Gateway/GatewayPlugin.h"
#include "xtp_trader_api.h"

namespace qt {

class XtpTradeGateway final : public ITradeGateway, public XTP::API::TraderSpi {
   public:
    ~XtpTradeGateway() override { stop(); }

    const char* name() const noexcept override { return "XtpTradeGateway"; }

    GatewayCapabilities capabilities() const noexcept override {
        GatewayCapabilities cap{};
        cap.exchange_mask = exch_bit(Exchange::SSE) | exch_bit(Exchange::SZSE);
        cap.asset_class_mask = asset_bit(AssetClass::Stock) | asset_bit(AssetClass::ETF);
        cap.supports_fak_fok = true;
        cap.supports_cancel_all = false;
        cap.supports_etf_create_redeem = true;
        return cap;
    }

    bool init(GatewayId gateway_id,
              const char* /*yaml_cfg*/,
              const InstrumentRegistry* registry,
              ITradeSink* sink) override {
        gateway_id_ = gateway_id;
        registry_ = registry;
        sink_ = sink;
        return registry_ != nullptr && sink_ != nullptr;
    }

    bool start() override {
        // Step 2: create XTP::API::TraderApi with XTP_LOG_LEVEL_WARNING,
        // subscribe XTP_TERT_QUICK, Login(), and transition ready_ on successful login + sync.
        return true;
    }

    void stop() override {
        ready_.store(false, std::memory_order_release);
        if (api_) {
            api_->RegisterSpi(nullptr);
            api_->Release();
            api_ = nullptr;
        }
    }

    bool is_ready() const noexcept override { return ready_.load(std::memory_order_acquire); }

    int send_order(const OrderRequest& req, uint64_t* out_gw_order_id) noexcept override {
        if (!api_ || !is_ready() || !registry_) return -1;
        const InstrumentMeta* meta = registry_->get(req.inst_id);
        if (!meta) return -2;

        XTPOrderInsertInfo xtp{};
        xtp.order_client_id = static_cast<uint32_t>(req.local_id & 0xFFFFFFFFULL);
        copy_cstr(xtp.ticker, meta->code.view());
        if (meta->exch == Exchange::SSE) {
            xtp.market = XTP_MKT_SH_A;
        } else if (meta->exch == Exchange::SZSE) {
            xtp.market = XTP_MKT_SZ_A;
        } else {
            return -3;
        }
        xtp.price = price_to_double(req.price);
        xtp.quantity = req.qty;
        xtp.price_type = map_price_type(req.order_type, req.tif, meta->exch);
        xtp.side = (req.side == Side::Buy) ? XTP_SIDE_BUY : XTP_SIDE_SELL;
        // Cash stocks/ETFs MUST use XTP_POSITION_EFFECT_INIT (per XTP SDK spec).
        xtp.position_effect = XTP_POSITION_EFFECT_INIT;
        xtp.business_type = (req.biz_type == BusinessType::EtfCreateRedeem)
                                ? XTP_BUSINESS_TYPE_ETF
                                : XTP_BUSINESS_TYPE_CASH;

        const uint64_t xtp_id = api_->InsertOrder(&xtp, session_id_);
        if (xtp_id == 0) {
            return -4;
        }
        if (out_gw_order_id) {
            *out_gw_order_id = xtp_id;
        }
        return 0;
    }

    int cancel_order(const CancelRequest& req) noexcept override {
        if (!api_ || !is_ready() || req.gateway_order_id == 0) return -1;
        const uint64_t cxl_id = api_->CancelOrder(req.gateway_order_id, session_id_);
        return cxl_id != 0 ? 0 : -2;
    }

    // XTP SPI callbacks push trivially-copyable ExecEvent into lock-free SPSC sink_ (zero lock, zero alloc).
    void OnOrderEvent(XTPOrderInfo* order_info, XTPRI* error_info, uint64_t /*session_id*/) override {
        if (!order_info || !sink_) return;
        ExecEvent ev{};
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.order.local_id = order_info->order_client_id;
        ev.order.gateway_order_id = order_info->order_xtp_id;
        ev.order.filled_qty = order_info->qty_traded;
        ev.order.canceled_qty = (order_info->order_status == XTP_ORDER_STATUS_CANCELED ||
                                 order_info->order_status == XTP_ORDER_STATUS_PARTTRADEDNOTQUEUEING)
                                    ? order_info->qty_left
                                    : 0;
        if (error_info && error_info->error_id != 0) {
            ev.type = ExecEventType::OrderReject;
            ev.order.status = OrderStatus::Rejected;
            ev.order.reason = RejectReason::ExchangeRejected;
            copy_cstr(ev.order.msg, error_info->error_msg);
        } else if (order_info->order_status == XTP_ORDER_STATUS_REJECTED) {
            ev.type = ExecEventType::OrderReject;
            ev.order.status = OrderStatus::Rejected;
            ev.order.reason = RejectReason::ExchangeRejected;
        } else {
            ev.type = ExecEventType::OrderStatus;
            ev.order.status = map_order_status(order_info->order_status);
        }
        sink_->on_exec_event(ev);
    }

    void OnTradeEvent(XTPTradeReport* trade_info, uint64_t /*session_id*/) override {
        if (!trade_info || !sink_) return;
        ExecEvent ev{};
        ev.type = ExecEventType::Trade;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.trade.local_id = trade_info->order_client_id;
        ev.trade.gateway_order_id = trade_info->order_xtp_id;
        ev.trade.price = price_from_double(trade_info->price);
        ev.trade.qty = trade_info->quantity;
        ev.trade.side = (trade_info->side == XTP_SIDE_BUY) ? Side::Buy : Side::Sell;
        ev.trade.offset = Offset::None;
        ev.trade.recv_tsc = ev.recv_tsc;
        sink_->on_exec_event(ev);
    }

    void OnCancelOrderError(XTPOrderCancelInfo* cancel_info, XTPRI* error_info, uint64_t /*session_id*/) override {
        if (!cancel_info || !sink_) return;
        ExecEvent ev{};
        ev.type = ExecEventType::CancelReject;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.order.gateway_order_id = cancel_info->order_xtp_id;
        ev.order.reason = RejectReason::ExchangeRejected;
        if (error_info) {
            copy_cstr(ev.order.msg, error_info->error_msg);
        }
        sink_->on_exec_event(ev);
    }

    void OnDisconnected(uint64_t /*session_id*/, int /*reason*/) override {
        ready_.store(false, std::memory_order_release);
        if (!sink_) return;
        ExecEvent ev{};
        ev.type = ExecEventType::GatewayState;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.gw_state.state = GatewayState::Disconnected;
        copy_cstr(ev.gw_state.msg, "XTP disconnected");
        sink_->on_exec_event(ev);
    }

   private:
    static XTP_PRICE_TYPE map_price_type(OrderType ot, TimeInForce tif, Exchange exch) noexcept {
        if (ot == OrderType::Best5Cancel) return XTP_PRICE_BEST5_OR_CANCEL;
        if (ot == OrderType::Best5Limit)  return XTP_PRICE_BEST5_OR_LIMIT;
        if (ot == OrderType::BestOwn)     return XTP_PRICE_FORWARD_BEST;
        if (ot == OrderType::BestOpp)     return XTP_PRICE_REVERSE_BEST_LIMIT;
        if (ot == OrderType::Market) {
            return (exch == Exchange::SSE) ? XTP_PRICE_BEST5_OR_CANCEL : XTP_PRICE_BEST_OR_CANCEL;
        }
        if (tif == TimeInForce::FOK) return XTP_PRICE_ALL_OR_CANCEL;
        if (tif == TimeInForce::FAK) return XTP_PRICE_BEST5_OR_CANCEL;
        return XTP_PRICE_LIMIT;
    }

    static OrderStatus map_order_status(XTP_ORDER_STATUS_TYPE s) noexcept {
        switch (s) {
            case XTP_ORDER_STATUS_INIT:
            case XTP_ORDER_STATUS_NOTRADEQUEUEING:      return OrderStatus::New;
            case XTP_ORDER_STATUS_PARTTRADEDQUEUEING:   return OrderStatus::PartiallyFilled;
            case XTP_ORDER_STATUS_ALLTRADED:            return OrderStatus::Filled;
            case XTP_ORDER_STATUS_PARTTRADEDNOTQUEUEING:
            case XTP_ORDER_STATUS_CANCELED:             return OrderStatus::Canceled;
            case XTP_ORDER_STATUS_REJECTED:             return OrderStatus::Rejected;
            default:                                    return OrderStatus::New;
        }
    }

    GatewayId gateway_id_{kInvalidGatewayId};
    const InstrumentRegistry* registry_{nullptr};
    ITradeSink* sink_{nullptr};
    XTP::API::TraderApi* api_{nullptr};
    uint64_t session_id_{0};
    std::atomic<bool> ready_{false};
};

}  // namespace qt

QT_EXPORT_TRADE_GATEWAY(qt::XtpTradeGateway)
