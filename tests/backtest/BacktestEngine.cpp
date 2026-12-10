#include "BacktestEngine.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "Common/Clock.h"

namespace qt {

class BacktestEngine::SimExchangeGateway final : public ITradeGateway {
   public:
    struct SimOrder {
        OrderRequest req;
        uint64_t     gw_order_id{0};
        TimestampNs  activate_ns{0};  // Earliest time order reaches exchange matching engine
        Qty          leaves{0};
        Qty          queue_ahead{0};
        bool         acked{false};
        bool         cancel_requested{false};
        TimestampNs  cancel_activate_ns{0};
    };

    explicit SimExchangeGateway(const BacktestConfig& cfg) : cfg_(cfg) {}

    const char* name() const noexcept override { return "SimExchangeGateway"; }

    GatewayCapabilities capabilities() const noexcept override {
        GatewayCapabilities c{};
        c.exchange_mask = 0;
        c.asset_class_mask = 0;
        c.supports_fak_fok = true;
        c.supports_cancel_all = true;
        return c;
    }

    bool init(GatewayId gateway_id,
              const char* /*yaml_cfg*/,
              const InstrumentRegistry* registry,
              ITradeSink* sink) override {
        gw_id_ = gateway_id;
        registry_ = registry;
        sink_ = sink;
        return registry_ != nullptr && sink_ != nullptr;
    }

    bool start() override {
        ready_ = true;
        return true;
    }

    void stop() override { ready_ = false; }
    bool is_ready() const noexcept override { return ready_; }

    void set_now_ns(TimestampNs ns) noexcept { now_ns_ = ns; }

    int send_order(const OrderRequest& req, uint64_t* out_gw_order_id) noexcept override {
        const uint64_t gw_oid = ++next_gw_oid_;
        if (out_gw_order_id) *out_gw_order_id = gw_oid;

        SimOrder so{};
        so.req = req;
        so.gw_order_id = gw_oid;
        so.activate_ns = now_ns_ + cfg_.order_latency_ns;
        so.leaves = req.qty;
        so.queue_ahead = 0;

        // Estimate initial queue position from current book snapshot (no look-ahead!)
        if (cfg_.queue_simulation) {
            auto it = last_ticks_.find(req.inst_id);
            if (it != last_ticks_.end()) {
                const auto& tk = it->second;
                if (req.side == Side::Buy && req.price == tk.bid_price0) {
                    so.queue_ahead = tk.bid_qty0;
                } else if (req.side == Side::Sell && req.price == tk.ask_price0) {
                    so.queue_ahead = tk.ask_qty0;
                }
            }
        }

        orders_by_inst_[req.inst_id].push_back(so);
        ++orders_sent_;
        return 0;
    }

    int cancel_order(const CancelRequest& req) noexcept override {
        auto it = orders_by_inst_.find(req.inst_id);
        if (it == orders_by_inst_.end()) return -1;
        for (auto& so : it->second) {
            if (so.req.local_id == req.local_id && so.leaves > 0 && !so.cancel_requested) {
                so.cancel_requested = true;
                so.cancel_activate_ns = now_ns_ + cfg_.order_latency_ns;
                return 0;
            }
        }
        return -1;
    }

    // Match ONLY orders belonging to tick.inst_id whose activate_ns <= tick.exch_time_ns.
    void on_market_tick(const MarketTick& tick) noexcept {
        now_ns_ = tick.exch_time_ns;
        last_ticks_[tick.inst_id] = tick;

        auto it = orders_by_inst_.find(tick.inst_id);
        if (it == orders_by_inst_.end() || it->second.empty()) return;

        auto& vec = it->second;
        for (auto oit = vec.begin(); oit != vec.end(); ) {
            SimOrder& so = *oit;

            // 1. Deliver pending ack once latency elapsed
            if (!so.acked && now_ns_ >= so.activate_ns) {
                so.acked = true;
                emit_status(so, OrderStatus::New, 0);
            }

            // 2. Deliver pending cancel once cancel latency elapsed
            if (so.cancel_requested && now_ns_ >= so.cancel_activate_ns) {
                emit_status(so, OrderStatus::Canceled, so.leaves);
                so.leaves = 0;
                oit = vec.erase(oit);
                continue;
            }

            if (!so.acked) {
                ++oit;
                continue;
            }

            // 3. Price/queue matching strictly against current tick (zero future data!)
            Price fill_px = 0;
            Qty   fill_qty = 0;

            if (so.req.side == Side::Buy) {
                if (so.req.order_type != OrderType::Limit ||
                    (tick.ask_price0 > 0 && so.req.price >= tick.ask_price0)) {
                    // Aggressive crossing fill at ask1
                    fill_px = tick.ask_price0 > 0 ? tick.ask_price0 : tick.last_price;
                    const Qty avail = tick.ask_qty0 > 0 ? tick.ask_qty0 : so.leaves;
                    fill_qty = std::min(so.leaves, avail);
                } else if (tick.last_price > 0 && tick.last_price < so.req.price) {
                    // Market traded strictly through our resting bid -> full fill
                    fill_px = so.req.price;
                    fill_qty = so.leaves;
                } else if (tick.last_price == so.req.price && tick.volume > 0) {
                    // Market traded at our resting bid -> advance queue position
                    if (so.queue_ahead >= tick.volume) {
                        so.queue_ahead -= tick.volume;
                    } else {
                        const Qty rem_vol = tick.volume - so.queue_ahead;
                        so.queue_ahead = 0;
                        fill_px = so.req.price;
                        fill_qty = std::min(so.leaves, rem_vol);
                    }
                }
            } else {
                if (so.req.order_type != OrderType::Limit ||
                    (tick.bid_price0 > 0 && so.req.price <= tick.bid_price0)) {
                    // Aggressive crossing fill at bid1
                    fill_px = tick.bid_price0 > 0 ? tick.bid_price0 : tick.last_price;
                    const Qty avail = tick.bid_qty0 > 0 ? tick.bid_qty0 : so.leaves;
                    fill_qty = std::min(so.leaves, avail);
                } else if (tick.last_price > 0 && tick.last_price > so.req.price) {
                    // Market traded strictly through our resting ask -> full fill
                    fill_px = so.req.price;
                    fill_qty = so.leaves;
                } else if (tick.last_price == so.req.price && tick.volume > 0) {
                    if (so.queue_ahead >= tick.volume) {
                        so.queue_ahead -= tick.volume;
                    } else {
                        const Qty rem_vol = tick.volume - so.queue_ahead;
                        so.queue_ahead = 0;
                        fill_px = so.req.price;
                        fill_qty = std::min(so.leaves, rem_vol);
                    }
                }
            }

            // Round fill_qty down to lot_size if partial
            const InstrumentMeta* meta = registry_->get(tick.inst_id);
            const Qty lot = (meta && meta->lot_size > 0) ? meta->lot_size : 1;
            if (fill_qty > 0 && fill_qty < so.leaves && lot > 1) {
                fill_qty = (fill_qty / lot) * lot;
            }

            if (so.req.tif == TimeInForce::FOK && fill_qty < so.leaves) {
                emit_status(so, OrderStatus::Canceled, so.leaves);
                so.leaves = 0;
                oit = vec.erase(oit);
                continue;
            }

            if (fill_qty > 0 && fill_px > 0) {
                so.leaves -= fill_qty;
                emit_trade(so, fill_px, fill_qty);
                ++trades_executed_;
            }

            if (so.leaves == 0) {
                oit = vec.erase(oit);
            } else if (so.req.tif == TimeInForce::FAK) {
                emit_status(so, OrderStatus::Canceled, so.leaves);
                so.leaves = 0;
                oit = vec.erase(oit);
            } else {
                ++oit;
            }
        }
    }

    uint64_t orders_sent() const noexcept { return orders_sent_; }
    uint64_t trades_executed() const noexcept { return trades_executed_; }

   private:
    void emit_status(const SimOrder& so, OrderStatus st, Qty canceled_qty) noexcept {
        ExecEvent ev{};
        ev.type = ExecEventType::OrderStatus;
        ev.gateway_id = gw_id_;
        ev.order.local_id = so.req.local_id;
        ev.order.gateway_order_id = so.gw_order_id;
        ev.order.inst_id = so.req.inst_id;
        ev.order.status = st;
        ev.order.canceled_qty = canceled_qty;
        sink_->on_exec_event(ev);
    }

    void emit_trade(const SimOrder& so, Price px, Qty qty) noexcept {
        ExecEvent ev{};
        ev.type = ExecEventType::Trade;
        ev.gateway_id = gw_id_;
        ev.trade.trade_id = ++next_trade_id_;
        ev.trade.local_id = so.req.local_id;
        ev.trade.gateway_order_id = so.gw_order_id;
        ev.trade.inst_id = so.req.inst_id;
        ev.trade.side = so.req.side;
        ev.trade.offset = so.req.offset;
        ev.trade.price = px;
        ev.trade.qty = qty;
        ev.trade.exch_time_ns = now_ns_;
        sink_->on_exec_event(ev);
    }

    BacktestConfig cfg_;
    GatewayId gw_id_{0};
    const InstrumentRegistry* registry_{nullptr};
    ITradeSink* sink_{nullptr};
    bool ready_{false};
    TimestampNs now_ns_{0};
    uint64_t next_gw_oid_{1000};
    uint64_t next_trade_id_{1};
    uint64_t orders_sent_{0};
    uint64_t trades_executed_{0};
    std::unordered_map<InstrumentId, MarketTick> last_ticks_;
    std::unordered_map<InstrumentId, std::vector<SimOrder>> orders_by_inst_;
};

BacktestEngine::BacktestEngine() = default;
BacktestEngine::~BacktestEngine() = default;

bool BacktestEngine::init(const BacktestConfig& bt_cfg,
                          const RiskConfig& risk_cfg,
                          InstrumentRegistry* registry) {
    if (!registry) return false;
    bt_cfg_ = bt_cfg;
    registry_ = registry;

    EngineConfig eng_cfg{};
    eng_cfg.core_id = -1;
    eng_cfg.busy_spin = false;
    if (!engine_.init(eng_cfg, risk_cfg, registry_, bt_cfg_.initial_cash)) {
        return false;
    }
    engine_.set_simulated_clock(true);

    sim_gw_ = std::make_unique<SimExchangeGateway>(bt_cfg_);
    GatewayId gw_id = kInvalidGatewayId;
    exec_sink_ = engine_.add_trade_gateway("sim_exchange", sim_gw_.get(), {}, &gw_id);
    if (!sim_gw_->init(gw_id, "", registry_, exec_sink_)) return false;
    sim_gw_->start();

    ExecEvent ready_ev{};
    ready_ev.type = ExecEventType::GatewayState;
    ready_ev.gateway_id = gw_id;
    ready_ev.gw_state.state = GatewayState::Ready;
    engine_.step_exec_event(ready_ev);
    return true;
}

void BacktestEngine::set_initial_position(InstrumentId id,
                                          Qty long_pre,
                                          Qty short_pre,
                                          Price long_avg_px,
                                          Price short_avg_px) {
    const InstrumentMeta* meta = registry_->get(id);
    if (!meta) return;
    engine_.positions().sync_position(id, long_pre, 0, short_pre, 0, long_avg_px, short_avg_px, meta->vol_scale);
}

StrategyId BacktestEngine::add_strategy(std::unique_ptr<IStrategy> strategy, const StrategyConfig& cfg) {
    return engine_.add_strategy(std::move(strategy), cfg);
}

bool BacktestEngine::load_csv_ticks(const std::string& csv_path, std::vector<MarketTick>& out_ticks) const {
    std::ifstream ifs(csv_path);
    if (!ifs.is_open()) return false;
    std::string line;
    std::getline(ifs, line);  // skip header
    uint32_t seq = 0;

    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        std::vector<std::string> cols;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) cols.push_back(cell);
        if (cols.size() < 18) continue;

        const Exchange ex = exchange_from_string(cols[0]);
        const InstrumentId id = registry_->find_by_exch_code(ex, cols[1]);
        if (id == kInvalidInstrumentId) continue;

        MarketTick tk{};
        tk.inst_id = id;
        tk.exch = ex;
        tk.phase = TradingPhase::Continuous;
        tk.seq = ++seq;
        tk.exch_time_ns = encode_exchange_time_ns(
            static_cast<uint32_t>(std::stoul(cols[2])),
            static_cast<uint32_t>(std::stoul(cols[3])));
        tk.last_price = price_from_double(std::stod(cols[5]));
        tk.volume = std::stoll(cols[10]);
        tk.total_volume = std::stoll(cols[11]);
        tk.bid_price0 = price_from_double(std::stod(cols[14]));
        tk.bid_qty0 = std::stoll(cols[15]);
        tk.ask_price0 = price_from_double(std::stod(cols[16]));
        tk.ask_qty0 = std::stoll(cols[17]);
        tk.bid_prices[0] = tk.bid_price0;
        tk.bid_qtys[0] = tk.bid_qty0;
        tk.ask_prices[0] = tk.ask_price0;
        tk.ask_qtys[0] = tk.ask_qty0;
        tk.depth = 1;
        out_ticks.push_back(tk);
    }

    std::stable_sort(out_ticks.begin(), out_ticks.end(),
                     [](const MarketTick& a, const MarketTick& b) { return a.exch_time_ns < b.exch_time_ns; });
    return !out_ticks.empty();
}

BacktestReport BacktestEngine::run(const std::vector<MarketTick>& ticks) {
    BacktestReport rep{};
    if (!engine_.init_strategies()) return rep;

    TimestampNs last_timer_ns = 0;
    for (const auto& tk : ticks) {
        engine_.set_sim_time_ns(tk.exch_time_ns);
        sim_gw_->set_now_ns(tk.exch_time_ns);

        // 1. Match resting orders strictly against current tick BEFORE strategy sees tick
        sim_gw_->on_market_tick(tk);
        // 2. Deliver any resulting fills/acks/cancels into TradingEngine (updating OMS + PositionManager)
        engine_.poll_once();

        // 3. Deliver current tick to TradingEngine & strategies (zero look-ahead!)
        engine_.step_market_event(MarketEvent::make_tick(tk, 0));
        // 4. Drain any immediate synchronous events
        engine_.poll_once();

        // 5. Periodic simulated timer (every 50ms of exchange time)
        if (last_timer_ns == 0 || (tk.exch_time_ns - last_timer_ns) >= 50'000'000LL) {
            last_timer_ns = tk.exch_time_ns;
            engine_.step_timer(tk.exch_time_ns);
            engine_.poll_once();
        }
        ++rep.ticks_processed;
    }

    rep.orders_sent = sim_gw_->orders_sent();
    rep.trades_executed = sim_gw_->trades_executed();
    rep.realized_pnl = engine_.positions().total_realized_pnl();
    rep.total_fees = engine_.positions().total_fees();
    rep.final_cash = engine_.positions().available_cash();

    // Mark unrealized PnL to final ticks
    std::vector<MarketTick> final_ticks(registry_->size(), MarketTick{});
    for (std::size_t i = 0; i < registry_->size(); ++i) {
        const MarketTick* lt = engine_.latest_tick(static_cast<InstrumentId>(i));
        if (lt) final_ticks[i] = *lt;
    }
    rep.unrealized_pnl = engine_.positions().total_unrealized_pnl(final_ticks, *registry_);
    rep.net_pnl = rep.realized_pnl + rep.unrealized_pnl;
    return rep;
}

}  // namespace qt
