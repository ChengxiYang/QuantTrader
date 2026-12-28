#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "Common/Clock.h"
#ifndef QT_ENABLE_TELEMETRY
#define QT_ENABLE_TELEMETRY 0
#endif
#if QT_ENABLE_TELEMETRY
#include "Common/LatencyHistogram.h"
#endif
#include "Common/SPSCQueue.h"
#include "Core/Config.h"
#include "Core/Instrument.h"
#include "Core/MarketData.h"
#include "Core/Order.h"
#include "Engine/IStrategy.h"
#include "Engine/L2OrderBook.h"
#include "Engine/OrderManager.h"
#include "Engine/PositionManager.h"
#include "Engine/PreTradeRiskEngine.h"
#include "Gateway/IMarketGateway.h"
#include "Gateway/ITradeGateway.h"

namespace qt {

// Single-threaded lock-free Actor TradingEngine.
// - Each upstream MarketGateway writes to its OWN dedicated SPSCQueue<MarketEvent, 16384>.
// - Each downstream TradeGateway writes to its OWN dedicated SPSCQueue<ExecEvent, 8192>.
// - One pinned core thread drains ExecQueues first (keeping OMS/Pos/Risk fresh), then MarketQueues.
// - Supports both live background loop (start/stop) and deterministic synchronous stepping (Backtest/Tests).
class TradingEngine {
   public:
    static constexpr std::size_t kMarketQueueCap = 16384;
    static constexpr std::size_t kExecQueueCap   = 8192;

    TradingEngine();
    ~TradingEngine();

    TradingEngine(const TradingEngine&) = delete;
    TradingEngine& operator=(const TradingEngine&) = delete;

    bool init(const EngineConfig& eng_cfg,
              const RiskConfig& risk_cfg,
              InstrumentRegistry* registry,
              Money initial_cash = money_from_double(10'000'000.0));

    // Register gateways BEFORE start(). Returns dedicated per-gateway SPSC sinks.
    IMarketSink* add_market_gateway(const std::string& id, IMarketGateway* gw);
    ITradeSink*  add_trade_gateway(const std::string& id,
                                   ITradeGateway* gw,
                                   const std::vector<Exchange>& route_exchanges,
                                   GatewayId* out_gw_id = nullptr);

    // Register a built-in strategy instance (owned by engine) BEFORE start().
    StrategyId add_strategy(std::unique_ptr<IStrategy> strategy, const StrategyConfig& cfg);

    // Initialize all registered strategies & route instrument -> gateway mapping.
    bool init_strategies();

    // Live mode: starts pinned event loop thread BEFORE external gateways begin pumping.
    bool start();
    void stop();

    // Synchronous / Backtest mode hooks (call ONLY when background thread is not running).
    void set_simulated_clock(bool enabled) noexcept { sim_clock_enabled_ = enabled; }
    void set_sim_time_ns(TimestampNs ns) noexcept { sim_time_ns_ = ns; }
    void step_market_event(const MarketEvent& ev) noexcept;
    void step_exec_event(const ExecEvent& ev) noexcept;
    std::size_t poll_once() noexcept;
    void step_timer(TimestampNs now_ns) noexcept;

    // Accessors for inspection / telemetry / tests.
    const InstrumentRegistry* registry() const noexcept { return registry_; }
    OrderManager&       oms() noexcept { return oms_; }
    const OrderManager& oms() const noexcept { return oms_; }
    PositionManager&       positions() noexcept { return positions_; }
    const PositionManager& positions() const noexcept { return positions_; }
    PreTradeRiskEngine&       risk() noexcept { return risk_; }
    const PreTradeRiskEngine& risk() const noexcept { return risk_; }

    const MarketTick* latest_tick(InstrumentId id) const noexcept {
        return (id < has_tick_.size() && has_tick_[id]) ? &latest_ticks_[id] : nullptr;
    }

#if QT_ENABLE_TELEMETRY
    const LatencyHistogram& hist_queue_ns() const noexcept { return hist_queue_ns_; }
    const LatencyHistogram& hist_strategy_ns() const noexcept { return hist_strategy_ns_; }
    const LatencyHistogram& hist_tick_to_trade_ns() const noexcept { return hist_tick_to_trade_ns_; }
#endif
    uint64_t total_market_drops() const noexcept;
    uint64_t total_exec_drops() const noexcept;

   private:
    class StrategyContextImpl;

    struct MarketFeedSlot : public IMarketSink {
        std::string id;
        IMarketGateway* gateway{nullptr};
        SPSCQueue<MarketEvent, kMarketQueueCap> queue;
        alignas(kCacheLineSize) std::atomic<uint64_t> drops{0};

        void on_tick(const MarketTick& tick) noexcept override {
#if QT_ENABLE_TELEMETRY
            const uint64_t enq = read_tsc();
#else
            constexpr uint64_t enq = 0;
#endif
            if (QT_UNLIKELY(!queue.try_emplace(MarketEvent::make_tick(tick, enq)))) {
                drops.fetch_add(1, std::memory_order_relaxed);
            }
        }
        void on_l2_order(const L2Order& ord) noexcept override {
#if QT_ENABLE_TELEMETRY
            const uint64_t enq = read_tsc();
#else
            constexpr uint64_t enq = 0;
#endif
            if (QT_UNLIKELY(!queue.try_emplace(MarketEvent::make_l2_order(ord, enq)))) {
                drops.fetch_add(1, std::memory_order_relaxed);
            }
        }
        void on_l2_trade(const L2Trade& trd) noexcept override {
#if QT_ENABLE_TELEMETRY
            const uint64_t enq = read_tsc();
#else
            constexpr uint64_t enq = 0;
#endif
            if (QT_UNLIKELY(!queue.try_emplace(MarketEvent::make_l2_trade(trd, enq)))) {
                drops.fetch_add(1, std::memory_order_relaxed);
            }
        }
        void on_phase_change(Exchange exch, TradingPhase phase) noexcept override {
#if QT_ENABLE_TELEMETRY
            const uint64_t enq = read_tsc();
#else
            constexpr uint64_t enq = 0;
#endif
            if (QT_UNLIKELY(!queue.try_emplace(MarketEvent::make_phase_change(exch, phase, enq)))) {
                drops.fetch_add(1, std::memory_order_relaxed);
            }
        }
    };

    struct TradeExecSlot : public ITradeSink {
        GatewayId gateway_id{kInvalidGatewayId};
        std::string id;
        ITradeGateway* gateway{nullptr};
        std::vector<Exchange> route_exchanges;
        GatewayState state{GatewayState::Disconnected};
        SPSCQueue<ExecEvent, kExecQueueCap> queue;
        alignas(kCacheLineSize) std::atomic<uint64_t> drops{0};

        void on_exec_event(const ExecEvent& ev) noexcept override {
            if (QT_UNLIKELY(!queue.try_push(ev))) {
                drops.fetch_add(1, std::memory_order_relaxed);
            }
        }
    };

    struct StrategyEntry {
        StrategyId id{0};
        StrategyConfig config;
        std::unique_ptr<IStrategy> strategy;
        std::unique_ptr<StrategyContextImpl> ctx;
    };

    void event_loop();
    void handle_market_event(const MarketEvent& ev) noexcept;
    void handle_exec_event(const ExecEvent& ev) noexcept;

    TimestampNs current_time_ns() const noexcept;
    GatewayId   resolve_gateway(InstrumentId inst_id) const noexcept;
    bool        subscribe_instrument(StrategyId sid, InstrumentId inst_id);
    OrderId     submit_order(StrategyId sid, const OrderRequest& req_in, RejectReason* out_reason) noexcept;
    bool        submit_cancel(StrategyId sid, OrderId local_id, RejectReason* out_reason) noexcept;
    int         submit_cancel_all(StrategyId sid, InstrumentId inst_id) noexcept;
    bool        is_gateway_ready_for(InstrumentId inst_id) const noexcept;
    void        trigger_emergency_cancel_all() noexcept;

    EngineConfig eng_cfg_{};
    InstrumentRegistry* registry_{nullptr};

    OrderManager       oms_;
    PositionManager    positions_;
    PreTradeRiskEngine risk_;

    std::vector<std::unique_ptr<MarketFeedSlot>> market_feeds_;
    std::vector<std::unique_ptr<TradeExecSlot>>  trade_slots_;
    std::vector<StrategyEntry>                   strategies_;

    // O(1) flat tables indexed by InstrumentId
    std::vector<GatewayId>               inst_to_gw_;
    std::vector<MarketTick>              latest_ticks_;
    std::vector<uint8_t>                 has_tick_;
    std::vector<L2OrderBook>             l2_books_;
    std::vector<std::vector<StrategyId>> subscribers_;

#if QT_ENABLE_TELEMETRY
    // Latency & telemetry state (compiled out completely when QT_ENABLE_TELEMETRY=0)
    uint64_t current_tick_recv_tsc_{0};
    LatencyHistogram hist_queue_ns_;
    LatencyHistogram hist_strategy_ns_;
    LatencyHistogram hist_tick_to_trade_ns_;
    TimestampNs last_telemetry_ns_{0};
#endif

    bool sim_clock_enabled_{false};
    TimestampNs sim_time_ns_{0};
    TimestampNs last_timer_ns_{0};

    std::atomic<bool> running_{false};
    std::thread       loop_thread_;
};

}  // namespace qt
