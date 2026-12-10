#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/AsyncLogger.h"
#include "Core/Types.h"

namespace qt {

struct LogConfig {
    std::string file_path{"./logs/quanttrader.log"};
    LogLevel    level{LogLevel::Info};
    bool        to_console{true};
    int         pin_core{-1};
};

struct EngineConfig {
    int  core_id{-1};          // Isolated CPU core for TradingEngine event loop (-1 = no pin)
    bool busy_spin{false};     // Busy-spin with PAUSE on isolated core
    bool realtime_prio{false}; // Enable SCHED_FIFO priority (requires CAP_SYS_NICE)
    bool lock_memory{false};   // Enable mlockall(MCL_CURRENT | MCL_FUTURE)
    bool enable_l2_book{false};
    int  telemetry_interval_sec{30};
};

struct RiskConfig {
    bool   enabled{true};
    bool   enable_stp{true};                 // Pre-trade self-trade prevention
    bool   enable_price_collar{true};        // A-share 2% price collar
    int    price_collar_bps{200};            // 200 bps = 2%
    int    price_collar_min_ticks{10};       // SSE/SZSE +-10 ticks fallback
    bool   enforce_lot_size{true};
    bool   enforce_trading_phase{false};     // Enforce continuous/auction phase rules
    Qty    max_order_qty{1'000'000};         // Fat-finger single-order qty cap
    Money  max_order_notional{money_from_double(50'000'000.0)};  // Fat-finger single-order notional cap
    Qty    max_net_position{1'000'000};
    int    max_orders_per_sec{200};          // Monotonic sliding-window order rate limit
    int    max_cancels_per_sec{200};         // Monotonic sliding-window cancel rate limit
    int    max_cancels_per_day{5000};        // Daily cancel count cap
    int    max_cancel_ratio_pct{90};         // Cancel/order ratio cap (%) once min_orders reached
    int    cancel_ratio_min_orders{50};
    Money  max_daily_loss{money_from_double(500'000.0)};  // Global kill-switch drawdown
};

struct PluginGatewayConfig {
    std::string id;
    std::string plugin_path;   // e.g. "./plugins/libMockMarketGateway.so" or "MockMarketGateway"
    bool        active{true};
    std::vector<std::string> exchanges;  // Optional routing filter for trade gateways (e.g. ["SSE","SZSE"] or ["CFFEX"])
    std::string raw_yaml;      // Serialized YAML node passed verbatim to plugin init()
};

struct StrategyConfig {
    std::string id;
    std::string type;          // Built-in strategy type: "ObiMarketMaker", "IndexCashCarryArbi", "CalendarSpreadArbi"
    bool        active{true};
    std::unordered_map<std::string, std::string> params;

    std::string get_str(const std::string& key, const std::string& def = "") const;
    int64_t     get_i64(const std::string& key, int64_t def = 0) const;
    double      get_double(const std::string& key, double def = 0.0) const;
    bool        get_bool(const std::string& key, bool def = false) const;
};

struct AppConfig {
    std::string commodities_file;
    std::string contracts_file;
    std::string instruments_file;  // Optional unified instruments.yaml

    LogConfig    log;
    EngineConfig engine;
    RiskConfig   risk;

    std::vector<PluginGatewayConfig> market_gateways;
    std::vector<PluginGatewayConfig> trade_gateways;
    std::vector<StrategyConfig>      strategies;
};

bool load_app_config(const std::string& yaml_path, AppConfig& out);

}  // namespace qt
