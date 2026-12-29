#include "Engine/TradingEngine.h"

#include <algorithm>
#include <chrono>

#include "Common/AsyncLogger.h"
#include "Common/CpuAffinity.h"

namespace qt {

class TradingEngine::StrategyContextImpl final : public IStrategyContext {
   public:
    StrategyContextImpl(TradingEngine* eng, StrategyId sid) : eng_(eng), sid_(sid) {}

    StrategyId strategy_id() const noexcept override { return sid_; }

    const InstrumentMeta* instrument(InstrumentId id) const noexcept override {
        return eng_->registry_ ? eng_->registry_->get(id) : nullptr;
    }

    InstrumentId lookup_instrument(std::string_view symbol) const noexcept override {
        return eng_->registry_ ? eng_->registry_->find_by_symbol(symbol) : kInvalidInstrumentId;
    }

    const MarketTick* last_tick(InstrumentId id) const noexcept override { return eng_->latest_tick(id); }
    const PositionState* position(InstrumentId id) const noexcept override { return eng_->positions_.get(id); }
    const OrderRecord* order(OrderId local_id) const noexcept override { return eng_->oms_.find(local_id); }

    Money available_cash() const noexcept override { return eng_->positions_.available_cash(); }
    Money daily_pnl() const noexcept override {
        return eng_->registry_ ? eng_->positions_.total_daily_pnl(eng_->latest_ticks_, *eng_->registry_) : 0;
    }
    TimestampNs now_ns() const noexcept override { return eng_->current_time_ns(); }
    bool is_gateway_ready(InstrumentId id) const noexcept override { return eng_->is_gateway_ready_for(id); }

    bool subscribe(InstrumentId id) override { return eng_->subscribe_instrument(sid_, id); }

    OrderId send_order(const OrderRequest& req, RejectReason* out_reason) noexcept override {
        return eng_->submit_order(sid_, req, out_reason);
    }

    bool cancel_order(OrderId local_id, RejectReason* out_reason) noexcept override {
        return eng_->submit_cancel(sid_, local_id, out_reason);
    }

    int cancel_all(InstrumentId id) noexcept override { return eng_->submit_cancel_all(sid_, id); }

   private:
    TradingEngine* eng_;
    StrategyId sid_;
};

TradingEngine::TradingEngine() = default;
TradingEngine::~TradingEngine() { stop(); }

bool TradingEngine::init(const EngineConfig& eng_cfg, const RiskConfig& risk_cfg, InstrumentRegistry* registry,
                         Money initial_cash) {
    if (!registry) return false;
    eng_cfg_ = eng_cfg;
    registry_ = registry;

    const std::size_t n = registry_->size();
    oms_.init(n, static_cast<uint32_t>((wall_now_ns() / 1'000'000'000LL) & 0xFFFFFFULL));
    positions_.init(n, initial_cash);
    risk_.init(risk_cfg, n);

    inst_to_gw_.assign(n, kInvalidGatewayId);
    latest_ticks_.assign(n, MarketTick{});
    has_tick_.assign(n, 0);
    subscribers_.assign(n, {});
    if (eng_cfg_.enable_l2_book) {
        l2_books_.assign(n, L2OrderBook{});
    } else {
        l2_books_.clear();
    }

#if QT_ENABLE_TELEMETRY
    hist_queue_ns_.reset();
    hist_strategy_ns_.reset();
    hist_tick_to_trade_ns_.reset();
#endif
    return true;
}

IMarketSink* TradingEngine::add_market_gateway(const std::string& id, IMarketGateway* gw) {
    auto slot = std::make_unique<MarketFeedSlot>();
    slot->id = id;
    slot->gateway = gw;
    IMarketSink* sink = slot.get();
    market_feeds_.push_back(std::move(slot));
    return sink;
}

ITradeSink* TradingEngine::add_trade_gateway(const std::string& id, ITradeGateway* gw,
                                             const std::vector<Exchange>& route_exchanges, GatewayId* out_gw_id) {
    const GatewayId gw_id = static_cast<GatewayId>(trade_slots_.size());
    auto slot = std::make_unique<TradeExecSlot>();
    slot->gateway_id = gw_id;
    slot->id = id;
    slot->gateway = gw;
    slot->route_exchanges = route_exchanges;
    slot->state = (gw && gw->is_ready()) ? GatewayState::Ready : GatewayState::Disconnected;
    ITradeSink* sink = slot.get();
    trade_slots_.push_back(std::move(slot));
    if (out_gw_id) *out_gw_id = gw_id;

    // Update instrument -> gateway routing table immediately for matching exchanges/capabilities
    if (registry_) {
        for (const auto& meta : registry_->all()) {
            if (inst_to_gw_[meta.id] != kInvalidGatewayId) continue;
            bool match = false;
            if (!route_exchanges.empty()) {
                match = std::find(route_exchanges.begin(), route_exchanges.end(), meta.exch) != route_exchanges.end();
            } else if (gw) {
                const auto cap = gw->capabilities();
                match = cap.supports(meta.exch) && cap.supports(meta.asset_class);
            }
            if (match) {
                inst_to_gw_[meta.id] = gw_id;
            }
        }
    }
    return sink;
}

StrategyId TradingEngine::add_strategy(std::unique_ptr<IStrategy> strategy, const StrategyConfig& cfg) {
    const StrategyId sid = static_cast<StrategyId>(strategies_.size());
    StrategyEntry entry;
    entry.id = sid;
    entry.config = cfg;
    entry.strategy = std::move(strategy);
    entry.ctx = std::make_unique<StrategyContextImpl>(this, sid);
    strategies_.push_back(std::move(entry));
    return sid;
}

bool TradingEngine::init_strategies() {
    for (auto& entry : strategies_) {
        if (!entry.strategy->on_init(*entry.ctx, entry.config)) {
            QT_LOG_ERROR("ENG", "Strategy {} ({}) on_init failed", entry.config.id, entry.strategy->name());
            return false;
        }
    }
    return true;
}

bool TradingEngine::start() {
    /**
     * - 只有一次 if 判断不重试，所以必须用不会伪失败的 compare_exchange_strong
     * - 在状态切换处建立内存屏障
     *   确保 start() 之前完成的配置/策略初始化对新线程可见（release），并能看到其他线程之前的状态修改（acquire）
     *
     */
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return false;
    }
    for (auto& entry : strategies_) {
        entry.strategy->on_start(*entry.ctx);
    }
    // 创建后台线程执行核心交易事件循环
    loop_thread_ = std::thread([this]() { event_loop(); });
    return true;
}

void TradingEngine::stop() {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
        return;
    }
    if (loop_thread_.joinable()) {
        loop_thread_.join();
    }
    for (auto& entry : strategies_) {
        entry.strategy->on_stop(*entry.ctx);
    }
#if QT_ENABLE_TELEMETRY
    if (hist_tick_to_trade_ns_.count() > 0 || hist_queue_ns_.count() > 0) {
        QT_LOG_INFO("TELEM", "{}", hist_queue_ns_.summary("SPSC_Queue"));
        QT_LOG_INFO("TELEM", "{}", hist_strategy_ns_.summary("Strategy_OnTick"));
        QT_LOG_INFO("TELEM", "{}", hist_tick_to_trade_ns_.summary("Tick_To_Trade"));
    }
#endif
}

/**
 * 整个系统唯一的单线程无锁 Actor 核心循环
 * 所有回报、行情、策略、风控、定时回调都在这一条线程内串行执行，热路径零锁
 *
 */
void TradingEngine::event_loop() {
    // 重新命名线程
    set_current_thread_name("qt_engine");
    // 内存锁定: 把进程内存页锁在物理内存中，防止被系统换出引发毫秒级缺页中断抖动
    if (eng_cfg_.lock_memory) {
        lock_process_memory();
    }
    // 线程绑核
    if (eng_cfg_.core_id >= 0) {
        if (!pin_current_thread(eng_cfg_.core_id)) {
            QT_LOG_WARN("ENG", "Failed to pin engine thread to core {}", eng_cfg_.core_id);
        }
    }
    // 设置实时优先级: 启用 SCHED_FIFO，避免被普通系统进程抢占
    if (eng_cfg_.realtime_prio) {
        if (!set_realtime_priority(60)) {
            QT_LOG_WARN("ENG", "Failed to set SCHED_FIFO priority (insufficient privileges)");
        }
    }

    last_timer_ns_ = monotonic_now_ns();
#if QT_ENABLE_TELEMETRY
    last_telemetry_ns_ = last_timer_ns_;
#endif

    // 核心事件循环
    while (running_.load(std::memory_order_acquire)) {
        const std::size_t processed = poll_once();

        const TimestampNs now = monotonic_now_ns();
        // Periodic timer callback every 10ms for strategy timeouts / requotes (no separate timer thread!)
        if (now - last_timer_ns_ >= 10'000'000LL) {
            last_timer_ns_ = now;
            step_timer(now);
        }

#if QT_ENABLE_TELEMETRY
        if (eng_cfg_.telemetry_interval_sec > 0 &&
            (now - last_telemetry_ns_) >= static_cast<TimestampNs>(eng_cfg_.telemetry_interval_sec) * 1'000'000'000LL) {
            last_telemetry_ns_ = now;
            if (hist_queue_ns_.count() > 0) {
                QT_LOG_INFO("TELEM", "{} | {} | drops(md={},exec={})", hist_queue_ns_.summary("Queue"),
                            hist_tick_to_trade_ns_.summary("T2T"), total_market_drops(), total_exec_drops());
            }
        }
#endif

        if (processed == 0) {
            if (eng_cfg_.busy_spin) {
                cpu_relax();
            } else {
                std::this_thread::sleep_for(std::chrono::microseconds(50));
            }
        }
    }

    // Drain residual events cleanly on shutdown
    poll_once();
}

std::size_t TradingEngine::poll_once() noexcept {
    std::size_t total = 0;

    // 1. Priority: drain execution feedback queues first so OMS / Position / Risk stay freshest
    for (auto& slot : trade_slots_) {
        std::size_t batch = 0;
        while (batch < 256) {
            ExecEvent* ev = slot->queue.front();
            if (!ev) break;
            handle_exec_event(*ev);
            slot->queue.pop();
            ++batch;
            ++total;
        }
    }

    // 2. Drain per-feed market queues (round-robin fairness across feeds)
    for (auto& feed : market_feeds_) {
        std::size_t batch = 0;
        while (batch < 256) {
            MarketEvent* ev = feed->queue.front();
            if (!ev) break;
            handle_market_event(*ev);
            feed->queue.pop();
            ++batch;
            ++total;
        }
    }

    return total;
}

void TradingEngine::step_market_event(const MarketEvent& ev) noexcept { handle_market_event(ev); }
void TradingEngine::step_exec_event(const ExecEvent& ev) noexcept { handle_exec_event(ev); }

void TradingEngine::step_timer(TimestampNs now_ns) noexcept {
    for (auto& entry : strategies_) {
        entry.strategy->on_timer(*entry.ctx, now_ns);
    }
}

void TradingEngine::handle_market_event(const MarketEvent& ev) noexcept {
#if QT_ENABLE_TELEMETRY
    const uint64_t deq_tsc = read_tsc();
    if (ev.enqueue_tsc > 0 && deq_tsc >= ev.enqueue_tsc) {
        hist_queue_ns_.record_ns(TscClock::instance().tsc_delta_to_ns(deq_tsc - ev.enqueue_tsc));
    }
#endif

    switch (ev.type) {
        case MarketEventType::Tick: {
            const InstrumentId id = ev.tick.inst_id;
            if (QT_UNLIKELY(id >= latest_ticks_.size())) return;
            latest_ticks_[id] = ev.tick;
            has_tick_[id] = 1;
#if QT_ENABLE_TELEMETRY
            current_tick_recv_tsc_ = ev.tick.recv_tsc;
#endif

            const auto& subs = subscribers_[id];
#if QT_ENABLE_TELEMETRY
            const uint64_t t_start = read_tsc();
#endif
            for (StrategyId sid : subs) {
                auto& entry = strategies_[sid];
                entry.strategy->on_tick(*entry.ctx, latest_ticks_[id]);
            }
#if QT_ENABLE_TELEMETRY
            const uint64_t t_end = read_tsc();
            if (!subs.empty() && t_end >= t_start) {
                hist_strategy_ns_.record_ns(TscClock::instance().tsc_delta_to_ns(t_end - t_start));
            }
            current_tick_recv_tsc_ = 0;
#endif
            break;
        }
        case MarketEventType::L2Order: {
            const InstrumentId id = ev.l2_order.inst_id;
            if (QT_UNLIKELY(id >= subscribers_.size())) return;
            if (id < l2_books_.size()) {
                l2_books_[id].on_l2_order(ev.l2_order);
            }
            for (StrategyId sid : subscribers_[id]) {
                auto& entry = strategies_[sid];
                entry.strategy->on_l2_order(*entry.ctx, ev.l2_order);
            }
            break;
        }
        case MarketEventType::L2Trade: {
            const InstrumentId id = ev.l2_trade.inst_id;
            if (QT_UNLIKELY(id >= subscribers_.size())) return;
            if (id < l2_books_.size()) {
                l2_books_[id].on_l2_trade(ev.l2_trade);
            }
            for (StrategyId sid : subscribers_[id]) {
                auto& entry = strategies_[sid];
                entry.strategy->on_l2_trade(*entry.ctx, ev.l2_trade);
            }
            break;
        }
        case MarketEventType::PhaseChange: {
            for (std::size_t i = 0; i < latest_ticks_.size(); ++i) {
                const InstrumentMeta* meta = registry_->get(static_cast<InstrumentId>(i));
                if (meta && meta->exch == ev.exch) {
                    latest_ticks_[i].phase = ev.phase;
                }
            }
            break;
        }
        default:
            break;
    }
}

void TradingEngine::handle_exec_event(const ExecEvent& ev) noexcept {
    const TimestampNs now = current_time_ns();

    switch (ev.type) {
        case ExecEventType::OrderAck:
        case ExecEventType::OrderReject:
        case ExecEventType::OrderStatus: {
            OrderRecord* ord = oms_.find(ev.order.local_id);
            if (!ord && ev.order.gateway_order_id != 0) {
                ord = oms_.find_by_gateway_id(ev.order.gateway_order_id);
            }
            if (!ord) return;

            const OrderStatus target_status = (ev.type == ExecEventType::OrderAck)      ? OrderStatus::New
                                              : (ev.type == ExecEventType::OrderReject) ? OrderStatus::Rejected
                                                                                        : ev.order.status;
            const Qty released = oms_.apply_status(*ord, target_status, ev.order.gateway_order_id, ev.order.filled_qty,
                                                   ev.order.canceled_qty, ev.order.reason, now);

            if (released > 0) {
                const InstrumentMeta* meta = registry_->get(ord->inst_id);
                if (meta) {
                    positions_.on_order_release(*ord, released, *meta);
                }
            }

            if (ord->strategy_id < strategies_.size()) {
                auto& entry = strategies_[ord->strategy_id];
                entry.strategy->on_order(*entry.ctx, *ord);
            }
            break;
        }
        case ExecEventType::Trade: {
            OrderRecord* ord = oms_.find(ev.trade.local_id);
            if (!ord && ev.trade.gateway_order_id != 0) {
                ord = oms_.find_by_gateway_id(ev.trade.gateway_order_id);
            }
            if (!ord) return;

            TradeRecord trd = ev.trade;
            trd.local_id = ord->local_id;
            trd.inst_id = ord->inst_id;
            trd.strategy_id = ord->strategy_id;
            trd.gateway_id = ord->gateway_id;
            trd.side = ord->side;
            trd.offset = ord->offset;
            trd.user_tag = ord->user_tag;

            const InstrumentMeta* meta = registry_->get(ord->inst_id);
            if (meta) {
                // Compute fee/stamp_duty from instrument metadata if gateway didn't populate them
                if (trd.fee == 0) {
                    const Money notional = calc_notional(trd.price, trd.qty, meta->vol_scale);
                    Rate r = meta->open_fee_rate;
                    if (meta->is_future()) {
                        if (trd.offset == Offset::CloseToday)
                            r = meta->close_today_fee_rate;
                        else if (trd.offset == Offset::Close || trd.offset == Offset::CloseYesterday)
                            r = meta->close_fee_rate;
                    } else if (trd.side == Side::Sell) {
                        r = meta->close_fee_rate > 0 ? meta->close_fee_rate : meta->open_fee_rate;
                    }
                    trd.fee = calc_fee_by_rate(notional, r);
                }
                if (trd.stamp_duty == 0 && !meta->is_future() && trd.side == Side::Sell && meta->stamp_duty_rate > 0) {
                    trd.stamp_duty =
                        calc_fee_by_rate(calc_notional(trd.price, trd.qty, meta->vol_scale), meta->stamp_duty_rate);
                }
                positions_.on_trade(*ord, trd, *meta);
            }

            oms_.apply_trade(*ord, trd.price, trd.qty, now);

            // Consistent callback order in BOTH live and backtest:
            // PositionManager & OrderRecord are already updated BEFORE strategy sees on_trade / on_order!
            if (ord->strategy_id < strategies_.size()) {
                auto& entry = strategies_[ord->strategy_id];
                entry.strategy->on_trade(*entry.ctx, trd);
                if (ord->status == OrderStatus::Filled) {
                    entry.strategy->on_order(*entry.ctx, *ord);
                }
            }

            // Post-fill drawdown kill-switch check
            if (risk_.config().enabled && risk_.config().max_daily_loss > 0) {
                const Money pnl = positions_.total_daily_pnl(latest_ticks_, *registry_);
                if (pnl <= -risk_.config().max_daily_loss && !risk_.is_kill_switch_active()) {
                    QT_LOG_ERROR("RISK", "Daily loss kill-switch triggered: pnl={:.2f}", money_to_double(pnl));
                    risk_.trigger_kill_switch();
                    trigger_emergency_cancel_all();
                }
            }
            break;
        }
        case ExecEventType::CancelReject: {
            OrderRecord* ord = oms_.find(ev.order.local_id);
            if (!ord && ev.order.gateway_order_id != 0) {
                ord = oms_.find_by_gateway_id(ev.order.gateway_order_id);
            }
            if (!ord) return;
            // Revert PendingCancel back to New/PartiallyFilled if order is still alive
            if (ord->status == OrderStatus::PendingCancel) {
                ord->status = (ord->filled_qty > 0) ? OrderStatus::PartiallyFilled : OrderStatus::New;
                ord->cancel_requested = false;
                ord->update_ns = now;
            }
            if (ord->strategy_id < strategies_.size()) {
                auto& entry = strategies_[ord->strategy_id];
                entry.strategy->on_cancel_reject(*entry.ctx, ord->local_id, ev.order.reason);
            }
            break;
        }
        case ExecEventType::PositionSync: {
            const InstrumentMeta* meta = registry_->get(ev.position.inst_id);
            if (meta) {
                positions_.sync_position(ev.position.inst_id, ev.position.long_pre, ev.position.long_today,
                                         ev.position.short_pre, ev.position.short_today, ev.position.long_avg_px,
                                         ev.position.short_avg_px, meta->vol_scale);
            }
            break;
        }
        case ExecEventType::AccountSync: {
            positions_.sync_account(ev.account.available_cash);
            break;
        }
        case ExecEventType::GatewayState: {
            if (ev.gateway_id < trade_slots_.size()) {
                trade_slots_[ev.gateway_id]->state = ev.gw_state.state;
                for (auto& entry : strategies_) {
                    entry.strategy->on_gateway_state(*entry.ctx, ev.gateway_id, ev.gw_state.state);
                }
            }
            break;
        }
    }
}

TimestampNs TradingEngine::current_time_ns() const noexcept {
    return sim_clock_enabled_ ? sim_time_ns_ : monotonic_now_ns();
}

GatewayId TradingEngine::resolve_gateway(InstrumentId inst_id) const noexcept {
    return inst_id < inst_to_gw_.size() ? inst_to_gw_[inst_id] : kInvalidGatewayId;
}

bool TradingEngine::subscribe_instrument(StrategyId sid, InstrumentId inst_id) {
    if (inst_id >= subscribers_.size()) return false;
    auto& subs = subscribers_[inst_id];
    if (std::find(subs.begin(), subs.end(), sid) == subs.end()) {
        subs.push_back(sid);
    }
    for (auto& feed : market_feeds_) {
        if (feed->gateway) {
            feed->gateway->subscribe(inst_id);
        }
    }
    return true;
}

bool TradingEngine::is_gateway_ready_for(InstrumentId inst_id) const noexcept {
    const GatewayId gw_id = resolve_gateway(inst_id);
    if (gw_id >= trade_slots_.size()) return false;
    const auto& slot = trade_slots_[gw_id];
    return slot->gateway != nullptr && (slot->state == GatewayState::Ready || slot->gateway->is_ready());
}

OrderId TradingEngine::submit_order(StrategyId sid, const OrderRequest& req_in, RejectReason* out_reason) noexcept {
    OrderRequest req = req_in;
    auto fail = [&](RejectReason r) -> OrderId {
        if (out_reason) *out_reason = r;
        return kInvalidOrderId;
    };

    const InstrumentMeta* meta = registry_ ? registry_->get(req.inst_id) : nullptr;
    if (!meta) return fail(RejectReason::InvalidInstrument);

    const GatewayId gw_id = (req.gateway_id != kInvalidGatewayId) ? req.gateway_id : resolve_gateway(req.inst_id);
    if (gw_id >= trade_slots_.size() || !trade_slots_[gw_id]->gateway) {
        return fail(RejectReason::GatewayNotReady);
    }
    auto& gw_slot = *trade_slots_[gw_id];
    if (gw_slot.state != GatewayState::Ready && !gw_slot.gateway->is_ready()) {
        return fail(RejectReason::GatewayNotReady);
    }

    req.strategy_id = sid;
    req.gateway_id = gw_id;
#if QT_ENABLE_TELEMETRY
    req.signal_tsc = current_tick_recv_tsc_;
    req.strategy_done_tsc = read_tsc();
#endif
    if (!meta->is_future()) {
        req.offset = Offset::None;
        if (req.biz_type == BusinessType::Future) req.biz_type = BusinessType::Cash;
    } else {
        req.biz_type = BusinessType::Future;
    }

    const TimestampNs now = current_time_ns();
    const MarketTick* tick = latest_tick(req.inst_id);
    const Money daily_pnl = positions_.total_daily_pnl(latest_ticks_, *registry_);

    Money required_cash = 0;
    const RejectReason rr = risk_.check_new_order(req, *meta, tick, oms_, positions_, daily_pnl, now, &required_cash);
    if (rr != RejectReason::None) {
        return fail(rr);
    }

    req.local_id = oms_.next_order_id();
    OrderRecord* ord = oms_.create_order(req, required_cash, now);
    if (!ord) {
        return fail(RejectReason::OrderPoolExhausted);
    }

    // Optimistic freeze BEFORE wire send (rolled back immediately if send_order fails)
    positions_.on_order_submit(req, *meta, required_cash);

    uint64_t gw_order_id = 0;
    const int rc = gw_slot.gateway->send_order(req, &gw_order_id);
#if QT_ENABLE_TELEMETRY
    const uint64_t sent_tsc = read_tsc();
#endif

    if (rc != 0) {
        const Qty rel =
            oms_.apply_status(*ord, OrderStatus::Rejected, 0, 0, req.qty, RejectReason::GatewaySendFailed, now);
        positions_.on_order_release(*ord, rel, *meta);
        return fail(RejectReason::GatewaySendFailed);
    }

    if (gw_order_id != 0) {
        oms_.bind_gateway_order_id(req.local_id, gw_order_id);
    }
    risk_.record_order_sent(req.inst_id, now);

#if QT_ENABLE_TELEMETRY
    if (req.signal_tsc > 0 && sent_tsc >= req.signal_tsc) {
        hist_tick_to_trade_ns_.record_ns(TscClock::instance().tsc_delta_to_ns(sent_tsc - req.signal_tsc));
    }
#endif

    if (out_reason) *out_reason = RejectReason::None;
    return req.local_id;
}

bool TradingEngine::submit_cancel(StrategyId /*sid*/, OrderId local_id, RejectReason* out_reason) noexcept {
    auto fail = [&](RejectReason r) -> bool {
        if (out_reason) *out_reason = r;
        return false;
    };

    OrderRecord* ord = oms_.find(local_id);
    if (!ord || !ord->is_active()) {
        return fail(RejectReason::InvalidInstrument);
    }
    if (ord->gateway_id >= trade_slots_.size() || !trade_slots_[ord->gateway_id]->gateway) {
        return fail(RejectReason::GatewayNotReady);
    }
    auto& gw_slot = *trade_slots_[ord->gateway_id];
    if (gw_slot.state != GatewayState::Ready && !gw_slot.gateway->is_ready()) {
        return fail(RejectReason::GatewayNotReady);
    }

    const TimestampNs now = current_time_ns();
    const RejectReason rr = risk_.check_cancel(*ord, latest_tick(ord->inst_id), now);
    if (rr != RejectReason::None) {
        return fail(rr);
    }

    CancelRequest creq{};
    creq.local_id = ord->local_id;
    creq.gateway_order_id = ord->gateway_order_id;
    creq.inst_id = ord->inst_id;
    creq.strategy_id = ord->strategy_id;
    creq.gateway_id = ord->gateway_id;
#if QT_ENABLE_TELEMETRY
    creq.submit_tsc = read_tsc();
#endif

    if (gw_slot.gateway->cancel_order(creq) != 0) {
        return fail(RejectReason::GatewaySendFailed);
    }

    oms_.mark_pending_cancel(local_id, now);
    risk_.record_cancel_sent(ord->inst_id, now);
    if (out_reason) *out_reason = RejectReason::None;
    return true;
}

int TradingEngine::submit_cancel_all(StrategyId sid, InstrumentId inst_id) noexcept {
    const auto* active = oms_.active_orders(inst_id);
    if (!active || active->count == 0) return 0;

    // Copy active IDs locally so state updates cannot mutate iteration
    std::array<OrderId, OrderManager::kMaxActivePerInst> copy_ids = active->ids;
    const uint16_t cnt = active->count;
    int sent = 0;
    for (uint16_t i = 0; i < cnt; ++i) {
        const OrderRecord* ord = oms_.find(copy_ids[i]);
        if (!ord || !ord->is_active()) continue;
        if (sid != kInvalidStrategyId && ord->strategy_id != sid) continue;
        if (submit_cancel(sid, ord->local_id, nullptr)) {
            ++sent;
        }
    }
    return sent;
}

void TradingEngine::trigger_emergency_cancel_all() noexcept {
    if (!registry_) return;
    for (const auto& meta : registry_->all()) {
        submit_cancel_all(kInvalidStrategyId, meta.id);
    }
}

uint64_t TradingEngine::total_market_drops() const noexcept {
    uint64_t sum = 0;
    for (const auto& f : market_feeds_) sum += f->drops.load(std::memory_order_relaxed);
    return sum;
}

uint64_t TradingEngine::total_exec_drops() const noexcept {
    uint64_t sum = 0;
    for (const auto& t : trade_slots_) sum += t->drops.load(std::memory_order_relaxed);
    return sum;
}

}  // namespace qt
