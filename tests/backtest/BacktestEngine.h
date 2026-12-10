#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Core/Config.h"
#include "Core/Instrument.h"
#include "Core/MarketData.h"
#include "Engine/TradingEngine.h"

namespace qt {

struct BacktestConfig {
    Money       initial_cash{money_from_double(5'000'000.0)};
    TimestampNs order_latency_ns{500'000LL};  // 0.5ms simulated wire latency (prevents look-ahead)
    bool        queue_simulation{true};
};

struct BacktestReport {
    uint64_t ticks_processed{0};
    uint64_t orders_sent{0};
    uint64_t trades_executed{0};
    Money    realized_pnl{0};
    Money    unrealized_pnl{0};
    Money    total_fees{0};
    Money    net_pnl{0};
    Money    final_cash{0};
};

// Unified, zero-lookahead HFT BacktestEngine.
// Reuses the exact live TradingEngine + OrderManager + PositionManager + PreTradeRiskEngine!
class BacktestEngine {
   public:
    BacktestEngine();
    ~BacktestEngine();

    bool init(const BacktestConfig& bt_cfg,
              const RiskConfig& risk_cfg,
              InstrumentRegistry* registry);

    void set_initial_position(InstrumentId id,
                              Qty long_pre,
                              Qty short_pre,
                              Price long_avg_px,
                              Price short_avg_px);

    StrategyId add_strategy(std::unique_ptr<IStrategy> strategy, const StrategyConfig& cfg);

    // Load historical ticks from CSV (same schema as config/sample_ticks.csv).
    bool load_csv_ticks(const std::string& csv_path, std::vector<MarketTick>& out_ticks) const;

    // Run deterministic replay over time-sorted ticks.
    BacktestReport run(const std::vector<MarketTick>& ticks);

    TradingEngine& engine() noexcept { return engine_; }

   private:
    class SimExchangeGateway;

    BacktestConfig bt_cfg_{};
    InstrumentRegistry* registry_{nullptr};
    TradingEngine engine_;
    std::unique_ptr<SimExchangeGateway> sim_gw_;
    ITradeSink* exec_sink_{nullptr};
};

}  // namespace qt
