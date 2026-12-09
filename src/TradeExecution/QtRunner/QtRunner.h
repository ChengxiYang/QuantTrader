#pragma once

#include <string>

#include "Includes/ILogHandler.h"

#include "Common/Tools/QtBaseDataMgr.h"
#include "Common/Tools/QtHotMgr.h"

#include "../../StrategyEngine/QtCore/ActionPolicyMgr.h"
#include "../../StrategyEngine/QtCore/EventNotifier.h"
#include "../../StrategyEngine/QtCore/ParserAdapter.h"
#include "../../StrategyEngine/QtCore/QtDtMgr.h"
#include "../../StrategyEngine/QtCore/TraderAdapter.h"
#include "../../StrategyEngine/hft/HftStrategyMgr.h"
#include "../../StrategyEngine/hft/QtHftEngine.h"

NS_QT_BEGIN
class QTVariant;
NS_QT_END

USING_NS_QT;

class QtRunner : public ILogHandler {
   public:
    QtRunner();
    ~QtRunner();

   public:
    void init(const std::string& filename);

    bool config(const std::string& filename);

    void run(bool bAsync = false);

   private:
    bool initTraders(QTVariant* cfgTrader);
    bool initParsers(QTVariant* cfgParser);
    bool initDataMgr();
    bool initEvtNotifier();
    bool initHftStrategies();
    bool initActionPolicy();

    bool initEngine();

    //////////////////////////////////////////////////////////////////////////
    // ILogHandler
   public:
    virtual void handleLogAppend(QTLogLevel ll, const char* msg) override;

   private:
    QTVariant* _config;
    TraderAdapterMgr _traders;
    ParserAdapterMgr _parsers;

    WtHftEngine _hft_engine;
    QtEngine* _engine;

    WtDtMgr _data_mgr;

    WTSBaseDataMgr _bd_mgr;
    WTSHotMgr _hot_mgr;
    EventNotifier _notifier;

    HftStrategyMgr _hft_stra_mgr;
    ActionPolicyMgr _act_policy;

    bool _to_exit;
};
