/*!
 * \file WtHftTicker.h
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief
 */
#pragma once

#include <atomic>
#include <stdint.h>

#include "Common/Base/StdUtils.hpp"
#include "Includes/WTSMarcos.h"

NS_WTP_BEGIN
class WTSSessionInfo;
class IDataReader;
class QTTickData;

class WtHftEngine;

class WtHftRtTicker {
   public:
    WtHftRtTicker(WtHftEngine* engine);
    ~WtHftRtTicker();

   public:
    void init(IDataReader* store, const char* sessionID);
    void on_tick(QTTickData* curTick);

    void run();
    void stop();

   private:
    void trigger_price(QTTickData* curTick);

   private:
    WTSSessionInfo* _s_info;
    WtHftEngine* _engine;
    IDataReader* _store;

    uint32_t _date;
    uint32_t _time;

    uint32_t _cur_pos;

    StdUniqueMutex _mtx;
    std::atomic<uint64_t> _next_check_time;
    std::atomic<uint32_t> _last_emit_pos;

    bool _stopped;
    StdThreadPtr _thrd;
};

NS_WTP_END