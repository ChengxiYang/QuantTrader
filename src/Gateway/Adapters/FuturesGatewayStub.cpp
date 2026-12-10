// China Futures Trade Gateway Plugin Extension Skeleton (CFFEX / SHFE / INE / DCE / CZCE).
// Ready for Step 2 integration with CTP / CTP-Mini / FEMAS / REM SDKs via the unified .so plugin ABI.

#include <atomic>

#include "Gateway/GatewayPlugin.h"

namespace qt {

class FuturesGatewayStub final : public ITradeGateway {
   public:
    const char* name() const noexcept override { return "FuturesGatewayStub"; }

    GatewayCapabilities capabilities() const noexcept override {
        GatewayCapabilities cap{};
        cap.exchange_mask = exch_bit(Exchange::CFFEX) | exch_bit(Exchange::SHFE) |
                            exch_bit(Exchange::INE) | exch_bit(Exchange::DCE) |
                            exch_bit(Exchange::CZCE);
        cap.asset_class_mask = asset_bit(AssetClass::Future);
        cap.supports_fak_fok = true;
        cap.supports_cancel_all = false;
        cap.supports_etf_create_redeem = false;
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

    bool start() override { return true; }
    void stop() override { ready_.store(false, std::memory_order_release); }
    bool is_ready() const noexcept override { return ready_.load(std::memory_order_acquire); }

    int send_order(const OrderRequest& /*req*/, uint64_t* /*out_gw_order_id*/) noexcept override {
        // Step 2: map Offset (Open/Close/CloseToday/CloseYesterday), TimeInForce (GFD/FAK/FOK),
        // Price (price_to_double), and Qty to CTP/REM/FEMAS OrderInsert.
        return -1;
    }

    int cancel_order(const CancelRequest& /*req*/) noexcept override { return -1; }

   private:
    GatewayId gateway_id_{kInvalidGatewayId};
    const InstrumentRegistry* registry_{nullptr};
    ITradeSink* sink_{nullptr};
    std::atomic<bool> ready_{false};
};

}  // namespace qt

QT_EXPORT_TRADE_GATEWAY(qt::FuturesGatewayStub)
