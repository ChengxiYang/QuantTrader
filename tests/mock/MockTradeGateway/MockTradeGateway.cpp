// High-Fidelity Multi-Asset Mock Trade Gateway (.so Plugin).
// Supports:
//   - A-share T+1 stocks, T+0/T+1 ETFs, and CFFEX/SHFE/INE/DCE/CZCE Futures (Long/Short + Today/Yesterday)
//   - Non-blocking delayed/partial fills (never sleeps inside send_order or blocks cancel_order!)
//   - Initial cash & initial position sync via ExecEvent on start()

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <yaml-cpp/yaml.h>

#include "Common/Clock.h"
#include "Common/CpuAffinity.h"
#include "Gateway/GatewayPlugin.h"

namespace qt {

class MockTradeGateway final : public ITradeGateway {
   public:
    ~MockTradeGateway() override { stop(); }

    const char* name() const noexcept override { return "MockTradeGateway"; }

    GatewayCapabilities capabilities() const noexcept override { return caps_; }

    bool init(GatewayId gateway_id,
              const char* yaml_cfg,
              const InstrumentRegistry* registry,
              ITradeSink* sink) override {
        gateway_id_ = gateway_id;
        registry_ = registry;
        sink_ = sink;
        if (!registry_ || !sink_) return false;

        // Default: support all exchanges & asset classes unless restricted by config
        caps_.exchange_mask = 0;
        caps_.asset_class_mask = 0;
        caps_.supports_fak_fok = true;
        caps_.supports_cancel_all = true;
        caps_.supports_etf_create_redeem = true;

        try {
            if (yaml_cfg && yaml_cfg[0] != '\0') {
                YAML::Node cfg = YAML::Load(yaml_cfg);
                init_cash_ = money_from_double(cfg["init_cash"].as<double>(5'000'000.0));
                fill_mode_ = cfg["fill_mode"].as<std::string>("instant");
                fill_delay_ms_ = std::max(0, cfg["fill_delay_ms"].as<int>(10));
                if (const auto& exs = cfg["exchanges"]; exs && exs.IsSequence()) {
                    uint32_t mask = 0;
                    for (const auto& e : exs) {
                        const Exchange ex = exchange_from_string(e.as<std::string>());
                        if (ex != Exchange::Unknown) mask |= exch_bit(ex);
                    }
                    caps_.exchange_mask = mask;
                }
                if (const auto& ips = cfg["init_positions"]; ips && ips.IsSequence()) {
                    for (const auto& p : ips) {
                        InitPos ip{};
                        const Exchange ex = exchange_from_string(p["exchg"].as<std::string>(""));
                        const std::string code = p["code"].as<std::string>("");
                        ip.inst_id = registry_->find_by_exch_code(ex, code);
                        ip.long_pre = p["long_pre"].as<Qty>(p["pre_pos"].as<Qty>(0));
                        ip.long_today = p["long_today"].as<Qty>(0);
                        ip.short_pre = p["short_pre"].as<Qty>(0);
                        ip.short_today = p["short_today"].as<Qty>(0);
                        ip.long_avg_px = price_from_double(p["avg_price"].as<double>(0.0));
                        ip.short_avg_px = price_from_double(p["short_avg_price"].as<double>(0.0));
                        if (ip.inst_id != kInvalidInstrumentId) {
                            init_positions_.push_back(ip);
                        }
                    }
                }
            }
        } catch (...) {
            return false;
        }
        return true;
    }

    bool start() override {
        bool expected = false;
        if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return true;
        }
        ready_.store(true, std::memory_order_release);

        // Emit account sync, position syncs, and GatewayState::Ready into SPSC sink
        {
            ExecEvent ev{};
            ev.type = ExecEventType::AccountSync;
            ev.gateway_id = gateway_id_;
            ev.recv_tsc = read_tsc();
            ev.account.available_cash = init_cash_;
            ev.account.total_equity = init_cash_;
            sink_->on_exec_event(ev);
        }
        for (const auto& ip : init_positions_) {
            ExecEvent ev{};
            ev.type = ExecEventType::PositionSync;
            ev.gateway_id = gateway_id_;
            ev.recv_tsc = read_tsc();
            ev.position.inst_id = ip.inst_id;
            ev.position.long_pre = ip.long_pre;
            ev.position.long_today = ip.long_today;
            ev.position.short_pre = ip.short_pre;
            ev.position.short_today = ip.short_today;
            ev.position.long_avg_px = ip.long_avg_px;
            ev.position.short_avg_px = ip.short_avg_px;
            sink_->on_exec_event(ev);
        }
        {
            ExecEvent ev{};
            ev.type = ExecEventType::GatewayState;
            ev.gateway_id = gateway_id_;
            ev.recv_tsc = read_tsc();
            ev.gw_state.state = GatewayState::Ready;
            copy_cstr(ev.gw_state.msg, "MockTradeGateway ready");
            sink_->on_exec_event(ev);
        }

        if (fill_mode_ != "instant") {
            worker_ = std::thread([this]() { delayed_fill_loop(); });
        }
        return true;
    }

    void stop() override {
        ready_.store(false, std::memory_order_release);
        bool expected = true;
        if (!running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
            return;
        }
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    bool is_ready() const noexcept override { return ready_.load(std::memory_order_acquire); }

    int send_order(const OrderRequest& req, uint64_t* out_gw_order_id) noexcept override {
        if (!is_ready() || !sink_) return -1;
        const uint64_t gw_id = next_gw_oid_.fetch_add(1, std::memory_order_relaxed);
        if (out_gw_order_id) *out_gw_order_id = gw_id;

        if (fill_mode_ == "instant") {
            emit_ack(req.local_id, gw_id, req.inst_id);
            emit_trade(req.local_id, gw_id, req.inst_id, req.side, req.offset, req.price, req.qty);
            return 0;
        }

        // Enqueue non-blocking pending order (can be canceled before due_ns!)
        PendingOrder po{};
        po.req = req;
        po.gw_order_id = gw_id;
        po.due_ns = monotonic_now_ns() + static_cast<TimestampNs>(fill_delay_ms_) * 1'000'000LL;
        po.remaining = req.qty;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            pending_.emplace(req.local_id, po);
        }
        emit_ack(req.local_id, gw_id, req.inst_id);
        return 0;
    }

    int cancel_order(const CancelRequest& req) noexcept override {
        if (!is_ready() || !sink_) return -1;
        Qty canceled_qty = 0;
        uint64_t gw_id = req.gateway_order_id;
        bool found = false;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            auto it = pending_.find(req.local_id);
            if (it != pending_.end()) {
                canceled_qty = it->second.remaining;
                gw_id = it->second.gw_order_id;
                pending_.erase(it);
                found = true;
            }
        }
        if (found) {
            ExecEvent ev{};
            ev.type = ExecEventType::OrderStatus;
            ev.gateway_id = gateway_id_;
            ev.recv_tsc = read_tsc();
            ev.order.local_id = req.local_id;
            ev.order.gateway_order_id = gw_id;
            ev.order.inst_id = req.inst_id;
            ev.order.status = OrderStatus::Canceled;
            ev.order.canceled_qty = canceled_qty;
            sink_->on_exec_event(ev);
        } else {
            ExecEvent ev{};
            ev.type = ExecEventType::CancelReject;
            ev.gateway_id = gateway_id_;
            ev.recv_tsc = read_tsc();
            ev.order.local_id = req.local_id;
            ev.order.gateway_order_id = gw_id;
            ev.order.reason = RejectReason::ExchangeRejected;
            copy_cstr(ev.order.msg, "Order already terminal");
            sink_->on_exec_event(ev);
        }
        return 0;
    }

   private:
    struct InitPos {
        InstrumentId inst_id{kInvalidInstrumentId};
        Qty   long_pre{0};
        Qty   long_today{0};
        Qty   short_pre{0};
        Qty   short_today{0};
        Price long_avg_px{0};
        Price short_avg_px{0};
    };

    struct PendingOrder {
        OrderRequest req;
        uint64_t     gw_order_id{0};
        TimestampNs  due_ns{0};
        Qty          remaining{0};
        bool         first_fill_done{false};
    };

    void emit_ack(OrderId local_id, uint64_t gw_id, InstrumentId inst_id) noexcept {
        ExecEvent ev{};
        ev.type = ExecEventType::OrderAck;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.order.local_id = local_id;
        ev.order.gateway_order_id = gw_id;
        ev.order.inst_id = inst_id;
        ev.order.status = OrderStatus::New;
        sink_->on_exec_event(ev);
    }

    void emit_trade(OrderId local_id,
                    uint64_t gw_id,
                    InstrumentId inst_id,
                    Side side,
                    Offset offset,
                    Price px,
                    Qty qty) noexcept {
        ExecEvent ev{};
        ev.type = ExecEventType::Trade;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.trade.trade_id = next_trade_id_.fetch_add(1, std::memory_order_relaxed);
        ev.trade.local_id = local_id;
        ev.trade.gateway_order_id = gw_id;
        ev.trade.inst_id = inst_id;
        ev.trade.side = side;
        ev.trade.offset = offset;
        ev.trade.price = px;
        ev.trade.qty = qty;
        ev.trade.exch_time_ns = wall_now_ns();
        ev.trade.recv_tsc = ev.recv_tsc;
        sink_->on_exec_event(ev);
    }

    void delayed_fill_loop() {
        set_current_thread_name("qt_td_mock");
        while (running_.load(std::memory_order_acquire)) {
            const TimestampNs now = monotonic_now_ns();
            std::vector<PendingOrder> to_fill;
            {
                std::lock_guard<std::mutex> lk(mtx_);
                for (auto it = pending_.begin(); it != pending_.end(); ) {
                    if (now >= it->second.due_ns) {
                        const InstrumentMeta* meta = registry_->get(it->second.req.inst_id);
                        const Qty lot = (meta && meta->lot_size > 0) ? meta->lot_size : 1;
                        if (fill_mode_ == "partial" && !it->second.first_fill_done && it->second.remaining >= lot * 2) {
                            Qty part = (it->second.remaining / (2 * lot)) * lot;
                            part = std::max(lot, part);
                            PendingOrder copy = it->second;
                            copy.remaining = part;
                            to_fill.push_back(copy);
                            it->second.remaining -= part;
                            it->second.first_fill_done = true;
                            it->second.due_ns = now + static_cast<TimestampNs>(fill_delay_ms_) * 1'000'000LL;
                            ++it;
                        } else {
                            to_fill.push_back(it->second);
                            it = pending_.erase(it);
                        }
                    } else {
                        ++it;
                    }
                }
            }
            for (const auto& f : to_fill) {
                emit_trade(f.req.local_id, f.gw_order_id, f.req.inst_id,
                           f.req.side, f.req.offset, f.req.price, f.remaining);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    GatewayId gateway_id_{kInvalidGatewayId};
    const InstrumentRegistry* registry_{nullptr};
    ITradeSink* sink_{nullptr};
    GatewayCapabilities caps_{};
    Money init_cash_{money_from_double(5'000'000.0)};
    std::string fill_mode_{"instant"};
    int fill_delay_ms_{10};
    std::vector<InitPos> init_positions_;

    std::atomic<bool> running_{false};
    std::atomic<bool> ready_{false};
    std::atomic<uint64_t> next_gw_oid_{100000};
    std::atomic<uint64_t> next_trade_id_{1};

    std::mutex mtx_;
    std::unordered_map<OrderId, PendingOrder> pending_;
    std::thread worker_;
};

}  // namespace qt

QT_EXPORT_TRADE_GATEWAY(qt::MockTradeGateway)
