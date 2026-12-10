#pragma once

#include <string>
#include <vector>

#include "Core/Config.h"
#include "Core/Instrument.h"
#include "Engine/TradingEngine.h"
#include "Gateway/PluginLoader.h"

namespace qt {

class QuantApp {
   public:
    QuantApp() = default;
    ~QuantApp() { stop(); }

    QuantApp(const QuantApp&) = delete;
    QuantApp& operator=(const QuantApp&) = delete;

    bool init(const std::string& config_path, const std::string& plugin_dir = "./plugins");
    bool start();
    void run_until_stop(int max_run_sec = 0);
    void stop();

    TradingEngine& engine() noexcept { return engine_; }
    const InstrumentRegistry& registry() const noexcept { return registry_; }

   private:
    AppConfig config_;

    // Strict lifecycle ordering: registry outlives engine, engine outlives plugin instances.
    InstrumentRegistry               registry_;
    TradingEngine                    engine_;
    std::vector<TradeGatewayPlugin>  trade_plugins_;
    std::vector<MarketGatewayPlugin> market_plugins_;
    //是否启动标志位，启动后
    bool                             started_{false};
};

}  // namespace qt
