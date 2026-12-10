#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "BacktestEngine.h"
#include "Common/AsyncLogger.h"
#include "Strategy/StrategyFactory.h"

int main(int argc, char* argv[]) {
    std::string config_path = "./config.yaml";
    std::string csv_path = "./sample_ticks.csv";

    for (int i = 1; i < argc; ++i) {
        if ((std::strcmp(argv[i], "-c") == 0 || std::strcmp(argv[i], "--config") == 0) && i + 1 < argc) {
            config_path = argv[++i];
        } else if ((std::strcmp(argv[i], "-d") == 0 || std::strcmp(argv[i], "--data") == 0) && i + 1 < argc) {
            csv_path = argv[++i];
        }
    }

    qt::AppConfig cfg;
    if (!qt::load_app_config(config_path, cfg)) {
        std::fprintf(stderr, "Failed to load config: %s\n", config_path.c_str());
        return 1;
    }

    qt::AsyncLogger::instance().start("", qt::LogLevel::Warn, true, -1);

    qt::InstrumentRegistry registry;
    if (!registry.load_from_json_pair(cfg.commodities_file, cfg.contracts_file)) {
        std::fprintf(stderr, "Failed to load instruments\n");
        return 1;
    }

    qt::BacktestConfig bt_cfg{};
    qt::BacktestEngine bt;
    if (!bt.init(bt_cfg, cfg.risk, &registry)) {
        std::fprintf(stderr, "Failed to init BacktestEngine\n");
        return 1;
    }

    for (const auto& sc : cfg.strategies) {
        if (!sc.active) continue;
        auto stra = qt::create_builtin_strategy(sc.type);
        if (stra) bt.add_strategy(std::move(stra), sc);
    }

    std::vector<qt::MarketTick> ticks;
    if (!bt.load_csv_ticks(csv_path, ticks)) {
        std::fprintf(stderr, "Failed to load CSV ticks: %s\n", csv_path.c_str());
        return 1;
    }

    const qt::BacktestReport rep = bt.run(ticks);
    std::printf("Backtest finished: ticks=%lu orders=%lu trades=%lu realized=%.2f unrealized=%.2f fees=%.2f net=%.2f cash=%.2f\n",
                rep.ticks_processed, rep.orders_sent, rep.trades_executed,
                qt::money_to_double(rep.realized_pnl), qt::money_to_double(rep.unrealized_pnl),
                qt::money_to_double(rep.total_fees), qt::money_to_double(rep.net_pnl),
                qt::money_to_double(rep.final_cash));

    qt::AsyncLogger::instance().stop();
    return 0;
}
