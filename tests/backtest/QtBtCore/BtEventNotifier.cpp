/*!
 * \file EventCaster.cpp
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief
 */
#include "BtEventNotifier.h"

#include "Common/Base/DLLHelper.hpp"
#include "Common/Base/TimeUtils.hpp"
#include "Includes/QtConfig.hpp"

#include "Common/Tools/QtLogger.h"

#include "Common/Tools/QtHelper.h"

#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
namespace rj = rapidjson;

USING_NS_QT;

void on_mq_log(unsigned long id, const char* message, bool bServer) {}

BtEventNotifier::BtEventNotifier() : _mq_sid(0) {}

BtEventNotifier::~BtEventNotifier() {
    if (_remover && _mq_sid != 0) _remover(_mq_sid);
}

bool BtEventNotifier::init(const NotifierConfig& cfg) {
    if (!cfg.active) return false;

    m_strURL = cfg.url;
    std::string module = DLLHelper::wrap_module("QtMsgQue", "lib");
    // 先看工作目录下是否有对应模块
    std::string dllpath = WtHelper::getCWD() + module;
    // 如果没有,则再看模块目录,即dll同目录下
    if (!StdFile::exists(dllpath.c_str())) dllpath = WtHelper::getInstDir() + module;

    DllHandle dllInst = DLLHelper::load_library(dllpath.c_str());
    if (dllInst == NULL) {
        WTSLogger::error("MQ module %{} loading failed", dllpath.c_str());
        return false;
    }

    _creator = (FuncBtCreateMQServer)DLLHelper::get_symbol(dllInst, "create_server");
    if (_creator == NULL) {
        DLLHelper::free_library(dllInst);
        WTSLogger::error("MQ module {} is not compatible", dllpath.c_str());
        return false;
    }

    _remover = (FuncBtDestroyMQServer)DLLHelper::get_symbol(dllInst, "destroy_server");
    _publisher = (FuncBtPublishMessage)DLLHelper::get_symbol(dllInst, "publish_message");
    _register = (FuncBtRegCallbacks)DLLHelper::get_symbol(dllInst, "regiter_callbacks");

    // 注册回调函数
    _register(on_mq_log);

    // 创建一个MQServer
    _mq_sid = _creator(m_strURL.c_str(), true);

    WTSLogger::info("EventNotifier initialized with channel {}", m_strURL.c_str());

    return true;
}

void BtEventNotifier::notifyEvent(const char* evtType) {
    if (_publisher) _publisher(_mq_sid, "BT_EVENT", evtType, (unsigned long)strlen(evtType));
}

void BtEventNotifier::notifyData(const char* topic, void* data, uint32_t dataLen) {
    if (_publisher) _publisher(_mq_sid, topic, (const char*)data, dataLen);
}

void BtEventNotifier::notifyFund(const char* topic, uint32_t uDate, double total_profit, double dynprofit,
                               double dynbalance, double total_fee) {
    std::string output;
    {
        rj::Document root(rj::kObjectType);
        rj::Document::AllocatorType& allocator = root.GetAllocator();

        root.AddMember("date", uDate, allocator);
        root.AddMember("total_profit", total_profit, allocator);
        root.AddMember("dynprofit", dynprofit, allocator);
        root.AddMember("dynbalance", dynbalance, allocator);
        root.AddMember("total_fee", total_fee, allocator);

        rj::StringBuffer sb;
        rj::PrettyWriter<rj::StringBuffer> writer(sb);
        root.Accept(writer);

        output = sb.GetString();
    }

    if (_publisher) _publisher(_mq_sid, topic, (const char*)output.c_str(), (unsigned long)output.size());
}
