/*!
 * \file IBaseDataMgr.h
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief 基础数据管理器接口定义
 */
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

#include "FasterDefs.h"
#include "QtMarcos.h"

NS_QT_BEGIN
typedef CodeSet ContractSet;

class QTContractInfo;

class QTSessionInfo;
class QTCommodityInfo;

typedef wt_hashset<uint32_t> HolidaySet;
typedef struct _TradingDayTpl {
    uint32_t _cur_tdate;
    HolidaySet _holidays;

    _TradingDayTpl() : _cur_tdate(0) {}
} TradingDayTpl;

class IBaseDataMgr {
   public:
    virtual QTCommodityInfo* getCommodity(const char* exchgpid) = 0;
    virtual QTCommodityInfo* getCommodity(const char* exchg, const char* pid) = 0;

    virtual QTContractInfo* getContract(const char* code, const char* exchg = "", uint32_t uDate = 0) = 0;
    virtual std::vector<QTContractInfo*> getContracts(const char* exchg = "", uint32_t uDate = 0) = 0;

    virtual QTSessionInfo* getSession(const char* sid) = 0;
    virtual QTSessionInfo* getSessionByCode(const char* code, const char* exchg = "") = 0;
    virtual std::vector<QTSessionInfo*> getAllSessions() = 0;

    virtual bool isHoliday(const char* pid, uint32_t uDate, bool isTpl = false) = 0;

    virtual uint32_t calcTradingDate(const char* stdPID, uint32_t uDate, uint32_t uTime, bool isSession = false) = 0;
    virtual uint64_t getBoundaryTime(const char* stdPID, uint32_t tDate, bool isSession = false,
                                     bool isStart = true) = 0;

    virtual uint32_t getContractSize(const char* exchg = "", uint32_t uDate = 0) { return 0; }
};
NS_QT_END