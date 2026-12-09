/*!
 * \file QtBtRunner.cpp
 * \project QuantTrader
 *
 * \brief HFT/Arbi backtest runner
 */
#include "Common/Base/StdUtils.hpp"
#include "Common/Base/cppcli.hpp"

#include "Common/Tools/QtLogger.h"
#include "Common/SysUtils/SignalHook.hpp"
#include "Common/SysUtils/QtConfigLoader.h"

#include "../QtBtCore/HftMocker.h"
#include "../QtBtCore/HisDataReplayer.h"
#include "Common/Tools/QtHelper.h"

int main(int argc, char* argv[]) {
    cppcli::Option opt(argc, argv);
    auto lParam = opt("-l", "--logcfg", "logging configure filepath, logcfgbt.yaml as default", false);
    auto cParam = opt("-c", "--config", "backtest configuration filepath, configbt.yaml as default", false);

    auto hParam = opt("-h", "--help", "gain help doc", false)->asHelpParam();

    opt.parse();

    if (hParam->exists()) return 0;

    std::string filename;
    if (lParam->exists())
        filename = lParam->get<std::string>();
    else
        filename = "./logcfgdt.yaml";
    WTSLogger::init(filename.c_str());

    install_signal_hooks([](const char* message) { WTSLogger::error(message); });

    if (cParam->exists())
        filename = cParam->get<std::string>();
    else
        filename = "./configbt.yaml";

    if (!StdFile::exists(filename.c_str())) {
        fmt::print("configure {} not exists", filename);
        return 0;
    }

    QtBacktestConfig cfg;
    if (!QtConfigLoader::loadBacktestConfig(filename, cfg)) {
        WTSLogger::info("Loading configuration file {} failed", filename);
        return -1;
    }

    WtHelper::setOutputDir("./outputs_bt/");

    HisDataReplayer replayer;
    replayer.init(cfg.replayer);

    if (cfg.hft.module.empty()) {
        WTSLogger::error("Missing 'hft' section in backtest config {}", filename);
        return -1;
    }

    HftMocker* mocker = new HftMocker(&replayer, "hft");
    mocker->init_hft_factory(cfg.hft);
    replayer.register_sink(mocker, cfg.hft.strategy.id.c_str());

    replayer.prepare();
    replayer.run(true);

    printf("press enter key to exit\r\n");
    getchar();

    WTSLogger::stop();
    return 0;
}
