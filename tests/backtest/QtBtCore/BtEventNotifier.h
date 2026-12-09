/*!
 * \file EventCaster.h
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief UDP广播对象定义
 */
#pragma once

#include <queue>

#include "Common/Base/StdUtils.hpp"
#include "Includes/QtMarcos.h"
#include "Includes/QtObject.hpp"

typedef unsigned long (*FuncBtCreateMQServer)(const char*, bool);
typedef void (*FuncBtDestroyMQServer)(unsigned long);
typedef void (*FuncBtPublishMessage)(unsigned long, const char*, const char*, unsigned long);

typedef void (*FuncBtLogCallback)(unsigned long, const char*, bool);
typedef void (*FuncBtRegCallbacks)(FuncBtLogCallback);

NS_QT_BEGIN
struct NotifierConfig;

class BtEventNotifier {
   public:
    BtEventNotifier();
    ~BtEventNotifier();

   public:
    bool init(const NotifierConfig& cfg);
    void notifyEvent(const char* evtType);
    void notifyData(const char* topic, void* data, uint32_t dataLen);
    void notifyFund(const char* topic, uint32_t uDate, double total_profit, double dynprofit, double dynbalance,
                    double total_fee);

   private:
    std::string m_strURL;
    uint32_t _mq_sid;
    FuncBtCreateMQServer _creator;
    FuncBtDestroyMQServer _remover;
    FuncBtPublishMessage _publisher;
    FuncBtRegCallbacks _register;
};

NS_QT_END