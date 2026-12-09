#include "QtRunner.h"

#include "Common/Base/StrUtil.hpp"
#include "Includes/WTSContractInfo.hpp"
#include "Includes/WTSVariant.hpp"

#include "Common/SysUtils/SignalHook.hpp"
#include "Common/SysUtils/WTSCfgLoader.h"
#include "Common/Tools/WTSLogger.h"

#include "../../StrategyEngine/WtCore/WtDiffExecuter.h"
#include "../../StrategyEngine/arbi/WtArbiExecuter.h"
#include "../../StrategyEngine/WtCore/WtHelper.h"
#include "../../StrategyEngine/cta/CtaStraContext.h"
#include "../../StrategyEngine/hft/HftStraContext.h"

const char* getBinDir() {
    static std::string basePath;
    if (basePath.empty()) {
        basePath = boost::filesystem::initial_path().string();

        basePath = StrUtil::standardisePath(basePath);
    }

    return basePath.c_str();
}

QtRunner::QtRunner() : _is_hft(false), _to_exit(false) {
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
    _config = WTSCfgLoader::load_from_file(filename);
    if (_config == NULL) {
        WTSLogger::error("Loading config file {} failed", filename);
        return false;
    }

    // 基础数据文件
    QTVariant* cfgBF = _config->get("basefiles");
    if (cfgBF->get("session")) _bd_mgr.loadSessions(cfgBF->getCString("session"));

    QTVariant* cfgItem = cfgBF->get("commodity");
    if (cfgItem) {
        if (cfgItem->type() == QTVariant::VT_String) {
            _bd_mgr.loadCommodities(cfgItem->asCString());
        } else if (cfgItem->type() == QTVariant::VT_Array) {
            for (uint32_t i = 0; i < cfgItem->size(); i++) {
                _bd_mgr.loadCommodities(cfgItem->get(i)->asCString());
            }
        }
    }

    cfgItem = cfgBF->get("contract");
    if (cfgItem) {
        if (cfgItem->type() == QTVariant::VT_String) {
            _bd_mgr.loadContracts(cfgItem->asCString());
        } else if (cfgItem->type() == QTVariant::VT_Array) {
            for (uint32_t i = 0; i < cfgItem->size(); i++) {
                _bd_mgr.loadContracts(cfgItem->get(i)->asCString());
            }
        }
    }

    if (cfgBF->get("holiday")) _bd_mgr.loadHolidays(cfgBF->getCString("holiday"));

    if (cfgBF->get("hot")) _hot_mgr.loadHots(cfgBF->getCString("hot"));

    if (cfgBF->get("second")) _hot_mgr.loadSeconds(cfgBF->getCString("second"));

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

    if (cfgBF->has("rules")) {
        auto cfgRules = cfgBF->get("rules");
        auto tags = cfgRules->memberNames();
        for (const std::string& ruleTag : tags) {
            _hot_mgr.loadCustomRules(ruleTag.c_str(), cfgRules->getCString(ruleTag.c_str()));
            WTSLogger::info("{} rules loaded from {}", ruleTag, cfgRules->getCString(ruleTag.c_str()));
        }
    }

    // 初始化运行环境
    initEngine();

    // 初始化数据管理
    initDataMgr();

    if (!initActionPolicy()) return false;

    // 初始化行情通道
    QTVariant* cfgParser = _config->get("parsers");
    if (cfgParser) {
        if (cfgParser->type() == QTVariant::VT_String) {
            const char* filename = cfgParser->asCString();
            if (StdFile::exists(filename)) {
                WTSLogger::info("Reading parser config from {}...", filename);
                QTVariant* var = WTSCfgLoader::load_from_file(filename);
                if (var) {
                    if (!initParsers(var->get("parsers"))) WTSLogger::error("Loading parsers failed");
                    var->release();
                } else {
                    WTSLogger::error("Loading parser config {} failed", filename);
                }
            } else {
                WTSLogger::error("Parser configuration {} not exists", filename);
            }
        } else if (cfgParser->type() == QTVariant::VT_Array) {
            initParsers(cfgParser);
        }
    }

    // 初始化交易通道
    QTVariant* cfgTraders = _config->get("traders");
    if (cfgTraders) {
        if (cfgTraders->type() == QTVariant::VT_String) {
            const char* filename = cfgTraders->asCString();
            if (StdFile::exists(filename)) {
                WTSLogger::info("Reading trader config from {}...", filename);
                QTVariant* var = WTSCfgLoader::load_from_file(filename);
                if (var) {
                    if (!initTraders(var->get("traders"))) WTSLogger::error("Loading traders failed");
                    var->release();
                } else {
                    WTSLogger::error("Loading trader config {} failed", filename);
                }
            } else {
                WTSLogger::error("Trader configuration {} not exists", filename);
            }
        } else if (cfgTraders->type() == QTVariant::VT_Array) {
            initTraders(cfgTraders);
        }
    }

    initEvtNotifier();

    // 如果不是高频引擎,则需要配置执行模块
    if (!_is_hft) {
        QTVariant* cfgExec = _config->get("executers");
        if (cfgExec != NULL) {
            if (cfgExec->type() == QTVariant::VT_String) {
                const char* filename = cfgExec->asCString();
                if (StdFile::exists(filename)) {
                    WTSLogger::info("Reading executer config from {}...", filename);
                    QTVariant* var = WTSCfgLoader::load_from_file(filename);
                    if (var) {
                        if (!initExecuters(var->get("executers"))) WTSLogger::error("Loading executers failed");

                        QTVariant* c = var->get("routers");
                        if (c != NULL) _cta_engine.loadRouterRules(c);

                        var->release();
                    } else {
                        WTSLogger::error("Loading executer config {} failed", filename);
                    }
                } else {
                    WTSLogger::error("Trader configuration {} not exists", filename);
                }
            } else if (cfgExec->type() == QTVariant::VT_Array) {
                initExecuters(cfgExec);
            }
        }

        QTVariant* cfgRouter = _config->get("routers");
        if (cfgRouter != NULL) _cta_engine.loadRouterRules(cfgRouter);
    }

    if (!_is_hft)
        initCtaStrategies();
    else
        initHftStrategies();

    return true;
}

bool QtRunner::initCtaStrategies() {
    QTVariant* cfg = _config->get("strategies");
    if (cfg == NULL || cfg->type() != QTVariant::VT_Object) return false;

    cfg = cfg->get("cta");
    if (cfg == NULL || cfg->type() != QTVariant::VT_Array) return false;

    std::string path = WtHelper::getCWD() + "cta/";
    _cta_stra_mgr.loadFactories(path.c_str());

    for (uint32_t idx = 0; idx < cfg->size(); idx++) {
        QTVariant* cfgItem = cfg->get(idx);
        if (!cfgItem->getBoolean("active")) continue;

        const char* id = cfgItem->getCString("id");
        const char* name = cfgItem->getCString("name");
        int32_t slippage = cfgItem->getInt32("slippage");
        CtaStrategyPtr stra = _cta_stra_mgr.createStrategy(name, id);
        stra->self()->init(cfgItem->get("params"));
        CtaStraContext* ctx = new CtaStraContext(&_cta_engine, id, slippage);
        ctx->set_strategy(stra->self());
        _cta_engine.addContext(CtaContextPtr(ctx));
    }

    return true;
}

bool QtRunner::initHftStrategies() {
    QTVariant* cfg = _config->get("strategies");
    if (cfg == NULL || cfg->type() != QTVariant::VT_Object) return false;

    cfg = cfg->get("hft");
    if (cfg == NULL || cfg->type() != QTVariant::VT_Array) return false;

    std::string path = WtHelper::getCWD() + "hft/";
    _hft_stra_mgr.loadFactories(path.c_str());

    for (uint32_t idx = 0; idx < cfg->size(); idx++) {
        QTVariant* cfgItem = cfg->get(idx);
        if (!cfgItem->getBoolean("active")) continue;

        const char* id = cfgItem->getCString("id");
        const char* name = cfgItem->getCString("name");
        bool agent = cfgItem->getBoolean("agent");
        int32_t slippage = cfgItem->getInt32("slippage");
        HftStrategyPtr stra = _hft_stra_mgr.createStrategy(name, id);
        if (stra == NULL) continue;

        stra->self()->init(cfgItem->get("params"));
        HftStraContext* ctx = new HftStraContext(&_hft_engine, id, agent, slippage);
        ctx->set_strategy(stra->self());

        const char* traderid = cfgItem->getCString("trader");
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
    QTVariant* cfg = _config->get("env");
    if (cfg == NULL) return false;

    const char* name = cfg->getCString("name");

    if (strlen(name) == 0 || qt_stricmp(name, "cta") == 0) {
        _is_hft = false;
    } else  // if (qt_stricmp(name, "hft") == 0)
    {
        _is_hft = true;
    }

    if (_is_hft) {
        WTSLogger::info("Trading enviroment initialzied with engine: HFT");
        _hft_engine.init(cfg, &_bd_mgr, &_data_mgr, &_hot_mgr, &_notifier);
        _engine = &_hft_engine;
    } else {
        WTSLogger::info("Trading enviroment initialzied with engine: CTA");
        _cta_engine.init(cfg, &_bd_mgr, &_data_mgr, &_hot_mgr, &_notifier);
        _engine = &_cta_engine;
    }

    _engine->set_adapter_mgr(&_traders);

    return true;
}

bool QtRunner::initActionPolicy() { return _act_policy.init(_config->getCString("bspolicy")); }

bool QtRunner::initDataMgr() {
    QTVariant* cfg = _config->get("data");
    if (cfg == NULL) return false;

    _data_mgr.init(cfg, _engine);
    WTSLogger::info("Data manager initialized");

    return true;
}

bool QtRunner::initParsers(QTVariant* cfgParser) {
    if (cfgParser == NULL) return false;

    uint32_t count = 0;
    for (uint32_t idx = 0; idx < cfgParser->size(); idx++) {
        QTVariant* cfgItem = cfgParser->get(idx);
        if (!cfgItem->getBoolean("active")) continue;

        const char* id = cfgItem->getCString("id");
        // By Wesley @ 2021.12.14
        // 如果id为空，则生成自动id
        std::string realid = id;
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

bool QtRunner::initExecuters(QTVariant* cfgExecuter) {
    if (cfgExecuter == NULL || cfgExecuter->type() != QTVariant::VT_Array) return false;

    std::string path = WtHelper::getCWD() + "executer/";
    _exe_factory.loadFactories(path.c_str());

    uint32_t count = 0;
    for (uint32_t idx = 0; idx < cfgExecuter->size(); idx++) {
        QTVariant* cfgItem = cfgExecuter->get(idx);
        if (!cfgItem->getBoolean("active")) continue;

        const char* id = cfgItem->getCString("id");
        std::string name = cfgItem->getCString("name");  // local,diff,arbi,dist
        if (name.empty()) name = "local";

        if (name == "local") {
            WtLocalExecuter* executer = new WtLocalExecuter(&_exe_factory, id, &_data_mgr);
            if (!executer->init(cfgItem)) return false;

            const char* tid = cfgItem->getCString("trader");
            if (strlen(tid) == 0) {
                WTSLogger::error("No Trader configured for Executer {}", id);
            } else {
                TraderAdapterPtr trader = _traders.getAdapter(tid);
                if (trader) {
                    executer->setTrader(trader.get());
                    trader->addSink(executer);
                } else {
                    WTSLogger::error("Trader {} not exists, cannot configured for executer %s", tid, id);
                }
            }

            _cta_engine.addExecuter(ExecCmdPtr(executer));
        } else if (name == "diff") {
            WtDiffExecuter* executer = new WtDiffExecuter(&_exe_factory, id, &_data_mgr, &_bd_mgr);
            if (!executer->init(cfgItem)) return false;

            const char* tid = cfgItem->getCString("trader");
            if (strlen(tid) == 0) {
                WTSLogger::error("No Trader configured for Executer {}", id);
            } else {
                TraderAdapterPtr trader = _traders.getAdapter(tid);
                if (trader) {
                    executer->setTrader(trader.get());
                    trader->addSink(executer);
                } else {
                    WTSLogger::error("Trader {} not exists, cannot configured for executer %s", tid, id);
                }
            }

            _cta_engine.addExecuter(ExecCmdPtr(executer));
        } else if (name == "arbi") {
            QtArbiExecuter* executer = new QtArbiExecuter(&_exe_factory, id, &_data_mgr);
            if (!executer->init(cfgItem)) return false;

            const char* tid = cfgItem->getCString("trader");
            if (strlen(tid) == 0) {
                WTSLogger::error("No Trader configured for Executer {}", id);
            } else {
                TraderAdapterPtr trader = _traders.getAdapter(tid);
                if (trader) {
                    executer->setTrader(trader.get());
                    trader->addSink(executer);
                } else {
                    WTSLogger::error("Trader {} not exists, cannot configured for executer {}", tid, id);
                }
            }

            _cta_engine.addExecuter(ExecCmdPtr(executer));
        } else {
            WtDistExecuter* executer = new WtDistExecuter(id);
            if (!executer->init(cfgItem)) return false;

            _cta_engine.addExecuter(ExecCmdPtr(executer));
        }
        count++;
    }

    WTSLogger::info("{} executers loaded", count);

    return true;
}

bool QtRunner::initTraders(QTVariant* cfgTrader) {
    if (cfgTrader == NULL || cfgTrader->type() != QTVariant::VT_Array) return false;

    uint32_t count = 0;
    for (uint32_t idx = 0; idx < cfgTrader->size(); idx++) {
        QTVariant* cfgItem = cfgTrader->get(idx);
        if (!cfgItem->getBoolean("active")) continue;

        const char* id = cfgItem->getCString("id");

        TraderAdapterPtr adapter(new TraderAdapter(&_notifier));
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
    QTVariant* cfg = _config->get("notifier");
    if (cfg == NULL || cfg->type() != QTVariant::VT_Object) return false;

    _notifier.init(cfg);

    return true;
}