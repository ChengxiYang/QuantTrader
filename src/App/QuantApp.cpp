#include "App/QuantApp.h"

#include <chrono>
#include <filesystem>
#include <thread>

#include "Common/AsyncLogger.h"
#include "Common/Clock.h"
#include "Common/SignalHandler.h"
#include "Strategy/StrategyFactory.h"

namespace qt {

namespace {

std::string resolve_relative_file(const std::string& base_dir, const std::string& path) {
    namespace fs = std::filesystem;
    if (path.empty()) return "";
    fs::path p(path);
    if (p.is_absolute() || fs::exists(p)) return p.string();
    fs::path rel = fs::path(base_dir) / p;
    return rel.string();
}

}  // namespace

bool QuantApp::init(const std::string& config_path, const std::string& plugin_dir) {
    install_signal_handlers();
    reset_stop_flag();

    if (!load_app_config(config_path, config_)) {
        std::fprintf(stderr, "[QuantTrader] Failed to load config: %s\n", config_path.c_str());
        return false;
    }

    AsyncLogger::instance().start(config_.log.file_path, config_.log.level, config_.log.to_console,
                                  config_.log.pin_core);
#if QT_ENABLE_TELEMETRY
    TscClock::instance().calibrate(15);
#endif

    const std::string cfg_dir = std::filesystem::path(config_path).parent_path().string();

    bool loaded_inst = false;
    if (!config_.instruments_file.empty()) {
        loaded_inst = registry_.load_from_yaml(resolve_relative_file(cfg_dir, config_.instruments_file));
    } else if (!config_.commodities_file.empty() && !config_.contracts_file.empty()) {
        loaded_inst = registry_.load_from_json_pair(
            resolve_relative_file(cfg_dir, config_.commodities_file),
            resolve_relative_file(cfg_dir, config_.contracts_file));
    }
    if (!loaded_inst || registry_.size() == 0) {
        QT_LOG_ERROR("APP", "Failed to load instrument metadata");
        return false;
    }
    QT_LOG_INFO("APP", "Loaded {} instruments into InstrumentRegistry", registry_.size());

    if (!engine_.init(config_.engine, config_.risk, &registry_)) {
        QT_LOG_ERROR("APP", "TradingEngine init failed");
        return false;
    }

    // Load downstream trade gateway .so plugins
    for (const auto& tg_cfg : config_.trade_gateways) {
        if (!tg_cfg.active) continue;
        TradeGatewayPlugin plug;
        if (!plug.load(tg_cfg.plugin_path, plugin_dir)) {
            QT_LOG_ERROR("APP", "Failed to load trade gateway plugin {} ({})", tg_cfg.id, tg_cfg.plugin_path);
            return false;
        }
        std::vector<Exchange> route_exchs;
        for (const auto& es : tg_cfg.exchanges) {
            const Exchange ex = exchange_from_string(es);
            if (ex != Exchange::Unknown) route_exchs.push_back(ex);
        }
        GatewayId gw_id = kInvalidGatewayId;
        ITradeSink* sink = engine_.add_trade_gateway(tg_cfg.id, plug.get(), route_exchs, &gw_id);
        if (!plug.get()->init(gw_id, tg_cfg.raw_yaml.c_str(), &registry_, sink)) {
            QT_LOG_ERROR("APP", "Trade gateway {} init() failed", tg_cfg.id);
            return false;
        }
        QT_LOG_INFO("APP", "Loaded trade gateway plugin '{}' (id={}, gw_id={})",
                    plug.get()->name(), tg_cfg.id, gw_id);
        trade_plugins_.push_back(std::move(plug));
    }

    // Load upstream market gateway .so plugins
    for (const auto& mg_cfg : config_.market_gateways) {
        if (!mg_cfg.active) continue;
        MarketGatewayPlugin plug;
        if (!plug.load(mg_cfg.plugin_path, plugin_dir)) {
            QT_LOG_ERROR("APP", "Failed to load market gateway plugin {} ({})", mg_cfg.id, mg_cfg.plugin_path);
            return false;
        }
        IMarketSink* sink = engine_.add_market_gateway(mg_cfg.id, plug.get());
        if (!plug.get()->init(mg_cfg.raw_yaml.c_str(), &registry_, sink)) {
            QT_LOG_ERROR("APP", "Market gateway {} init() failed", mg_cfg.id);
            return false;
        }
        QT_LOG_INFO("APP", "Loaded market gateway plugin '{}' (id={})", plug.get()->name(), mg_cfg.id);
        market_plugins_.push_back(std::move(plug));
    }

    // Instantiate built-in strategies (static, zero .so overhead)
    for (const auto& sc : config_.strategies) {
        if (!sc.active) continue;
        auto stra = create_builtin_strategy(sc.type);
        if (!stra) {
            QT_LOG_ERROR("APP", "Unknown built-in strategy type '{}' for id '{}'", sc.type, sc.id);
            return false;
        }
        engine_.add_strategy(std::move(stra), sc);
    }

    if (!engine_.init_strategies()) {
        return false;
    }

    return true;
}

bool QuantApp::start() {
    if (started_) return true;

    // 1. Start core TradingEngine event loop FIRST so all SPSC queues are live before gateways push!
    if (!engine_.start()) {
        QT_LOG_ERROR("APP", "Failed to start TradingEngine");
        return false;
    }

    // 2. Start downstream trade gateways
    for (auto& tp : trade_plugins_) {
        if (!tp.get()->start()) {
            QT_LOG_ERROR("APP", "Failed to start trade gateway '{}'", tp.get()->name());
            stop();
            return false;
        }
    }

    // 3. Start upstream market gateways LAST
    for (auto& mp : market_plugins_) {
        if (!mp.get()->start()) {
            QT_LOG_ERROR("APP", "Failed to start market gateway '{}'", mp.get()->name());
            stop();
            return false;
        }
    }

    started_ = true;
    QT_LOG_INFO("APP", "QuantTrader started cleanly");
    return true;
}

void QuantApp::run_until_stop(int max_run_sec) {
    const auto t0 = std::chrono::steady_clock::now();
    while (!stop_requested()) {
        if (max_run_sec > 0) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - t0).count();
            if (elapsed >= max_run_sec) break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    stop();
}

void QuantApp::stop() {
    if (!started_) {
        market_plugins_.clear();
        trade_plugins_.clear();
        AsyncLogger::instance().stop();
        return;
    }
    started_ = false;
    QT_LOG_INFO("APP", "Shutting down QuantTrader...");

    // Strict reverse-order graceful shutdown:
    // 1. Stop market feeds so no new quotes enter SPSC queues
    for (auto& mp : market_plugins_) {
        if (mp.get()) mp.get()->stop();
    }
    // 2. Stop trade gateways so no new exec callbacks enter SPSC queues
    for (auto& tp : trade_plugins_) {
        if (tp.get()) tp.get()->stop();
    }
    // 3. Stop TradingEngine event loop & drain residual events
    engine_.stop();
    // 4. Destroy & unload plugins safely
    market_plugins_.clear();
    trade_plugins_.clear();
    // 5. Flush & stop async logger last
    AsyncLogger::instance().stop();
}

}  // namespace qt
