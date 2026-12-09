#include "QtRunner.h"

#include <filesystem>

#include "Common/Base/StrUtil.hpp"
#include "Includes/QtContractInfo.hpp"

#include "Common/SysUtils/SignalHook.hpp"
#include "Common/SysUtils/QtConfigLoader.h"
#include "Common/Tools/QtLogger.h"

#include "../../StrategyEngine/QtCore/QtHelper.h"
#include "../../StrategyEngine/hft/HftStraContext.h"

const char* getBinDir() {
    static std::string basePath;
    if (basePath.empty()) {
        basePath = std::filesystem::current_path().string();
        basePath = StrUtil::standardisePath(basePath);
    }

    return basePath.c_str();
}

QtRunner::QtRunner() : _engine(nullptr), _to_exit(false) {
    install_signal_hooks([](const char* message) { WTSLogger::error(message); },
                         [this](bool bStopped) {
                             _to_exit = bStopped;
                             WTSLogger::info("Exit flag is {}", _to_exit);
                         });
}

QtRunner::~QtRunner() {}

void QtRunner::init(const std::string& filename) {
    WTSLogger::init(filename.c_str());

    WtHelper::setInstDir(getBinDir());

    if (!StdFile::exists(filename.c_str())) {
        WTSLogger::warn("logging configure {} not exists", filename);
    }
}

bool QtRunner::config(const std::string& filename) {
    if (!QtConfigLoader::loadAppConfig(filename, _config)) {
        WTSLogger::error("Loading config file {} failed", filename);
        return false;
    }

    // 基础数据文件
    const auto& cfgBF = _config.basefiles;
    if (!cfgBF.session.empty()) _bd_mgr.loadSessions(cfgBF.session.c_str());

    for (const auto& commFile : cfgBF.commodities) {
        _bd_mgr.loadCommodities(commFile.c_str());
    }

    for (const auto& contFile : cfgBF.contracts) {
        _bd_mgr.loadContracts(contFile.c_str());
    }

    if (!cfgBF.holiday.empty()) _bd_mgr.loadHolidays(cfgBF.holiday.c_str());

    if (!cfgBF.hot.empty()) _hot_mgr.loadHots(cfgBF.hot.c_str());

    if (!cfgBF.second.empty()) _hot_mgr.loadSeconds(cfgBF.second.c_str());

    WTSArray* ayContracts = _bd_mgr.getContracts();
    for (auto it = ayContracts->begin(); it != ayContracts->end(); it++) {
        WTSContractInfo* cInfo = (WTSContractInfo*)(*it);
        bool isHot = _hot_mgr.isHot(cInfo->getExchg(), cInfo->getCode());
        bool isSecond = _hot_mgr.isSecond(cInfo->getExchg(), cInfo->getCode());

        std::string hotCode = cInfo->getFullPid();
        if (isHot)
            hotCode += ".HOT";
        else if (isSecond)
            hotCode += ".2ND";
        else
            hotCode = "";

        cInfo->setHotFlag(isHot ? 1 : (isSecond ? 2 : 0), hotCode.c_str());
    }
    ayContracts->release();

    for (const auto& kv : cfgBF.rules) {
        _hot_mgr.loadCustomRules(kv.first.c_str(), kv.second.c_str());
        WTSLogger::info("{} rules loaded from {}", kv.first, kv.second);
    }

    // 初始化高频运行环境
    initEngine();

    // 初始化数据管理
    initDataMgr();

    if (!initActionPolicy()) return false;

    // 初始化行情通道
    initParsers();

    // 初始化交易通道
    initTraders();

    initEvtNotifier();

    initHftStrategies();

    return true;
}

bool QtRunner::initHftStrategies() {
    if (_config.strategies_hft.empty()) return false;

    std::string path = WtHelper::getCWD() + "hft/";
    _hft_stra_mgr.loadFactories(path.c_str());

    for (const auto& cfgItem : _config.strategies_hft) {
        if (!cfgItem.active) continue;

        const char* id = cfgItem.id.c_str();
        const char* name = cfgItem.name.c_str();
        HftStrategyPtr stra = _hft_stra_mgr.createStrategy(name, id);
        if (stra == NULL) continue;

        stra->self()->init(cfgItem);
        HftStraContext* ctx = new HftStraContext(&_hft_engine, id, cfgItem.agent, cfgItem.slippage);
        ctx->set_strategy(stra->self());

        const char* traderid = cfgItem.trader.c_str();
        TraderAdapterPtr trader = _traders.getAdapter(traderid);
        if (trader) {
            ctx->setTrader(trader.get());
            trader->addSink(ctx);
        } else {
            WTSLogger::error("Trader {} not exists, binding trader to HFT strategy failed", traderid);
        }

        _hft_engine.addContext(HftContextPtr(ctx));
    }

    return true;
}

bool QtRunner::initEngine() {
    WTSLogger::info("Trading environment initialized with engine: HFT");
    _hft_engine.init(_config.env, &_bd_mgr, &_data_mgr, &_hot_mgr, &_notifier);
    _engine = &_hft_engine;
    _engine->set_adapter_mgr(&_traders);

    return true;
}

bool QtRunner::initActionPolicy() { return _act_policy.init(_config.bspolicy.c_str()); }

bool QtRunner::initDataMgr() {
    _data_mgr.init(_config.data, _engine);
    WTSLogger::info("Data manager initialized");

    return true;
}

bool QtRunner::initParsers() {
    uint32_t count = 0;
    for (const auto& cfgItem : _config.parsers) {
        if (!cfgItem.active) continue;

        std::string realid = cfgItem.id;
        if (realid.empty()) {
            static uint32_t auto_parserid = 1000;
            realid = StrUtil::printf("auto_parser_%u", auto_parserid++);
        }

        ParserAdapterPtr adapter(new ParserAdapter);
        adapter->init(realid.c_str(), cfgItem, _engine, &_bd_mgr, &_hot_mgr);
        _parsers.addAdapter(realid.c_str(), adapter);

        count++;
    }

    WTSLogger::info("{} parsers loaded", count);
    return true;
}

bool QtRunner::initTraders() {
    uint32_t count = 0;
    for (const auto& cfgItem : _config.traders) {
        if (!cfgItem.active) continue;

        const char* id = cfgItem.id.c_str();

        TraderAdapterPtr adapter(new TraderAdapter(&_notifier));
        adapter->setBaseDir(WtHelper::getBaseDir());
        adapter->setTimeProvider(&WtHelper::getTime);
        adapter->init(id, cfgItem, &_bd_mgr, &_act_policy);

        _traders.addAdapter(id, adapter);

        count++;
    }

    WTSLogger::info("{} traders loaded", count);

    return true;
}

void QtRunner::run(bool bAsync /* = false */) {
    try {
        _parsers.run();
        _traders.run();

        _engine->run();

        if (!bAsync) {
            while (!_to_exit) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    } catch (...) {
        print_stack_trace([](const char* message) { WTSLogger::error(message); });
    }
}

const char* LOG_TAGS[] = {"all", "debug", "info", "warn", "error", "fatal", "none"};

void QtRunner::handleLogAppend(QTLogLevel ll, const char* msg) { _notifier.notify_log(LOG_TAGS[ll - 100], msg); }

bool QtRunner::initEvtNotifier() {
    if (!_config.notifier.active) return false;

    _notifier.init(_config.notifier);

    return true;
}
