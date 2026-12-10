/*!
 * \file WTSBaseDataMgr.cpp
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief
 */
#include "QtBaseDataMgr.h"

#include "Common/SysUtils/QtConfigLoader.h"

#include "Includes/QtContractInfo.hpp"
#include "Includes/QtSessionInfo.hpp"
#include "Common/Base/StdUtils.hpp"
#include "Common/Base/StrUtil.hpp"
#include "QtLogger.h"

const char* DEFAULT_HOLIDAY_TPL = "CHINA";

WTSBaseDataMgr::WTSBaseDataMgr() = default;

WTSBaseDataMgr::~WTSBaseDataMgr() = default;

WTSCommodityInfo* WTSBaseDataMgr::getCommodity(const char* exchgpid) {
    auto it = m_mapCommodities.find(exchgpid);
    return it == m_mapCommodities.end() ? NULL : it->second.get();
}

WTSCommodityInfo* WTSBaseDataMgr::getCommodity(const char* exchg, const char* pid) {
    char key[64] = {0};
    fmt::format_to(key, "{}.{}", exchg, pid);

    auto it = m_mapCommodities.find(key);
    return it == m_mapCommodities.end() ? NULL : it->second.get();
}

WTSContractInfo* WTSBaseDataMgr::getContract(const char* code, const char* exchg /* = "" */, uint32_t uDate /* = 0 */) {
    auto lKey = std::string(code);

    if (strlen(exchg) == 0) {
        auto it = m_mapContracts.find(lKey);
        if (it == m_mapContracts.end()) return NULL;

        const auto& ayInst = it->second;
        for (WTSContractInfo* cInfo : ayInst) {
            if (uDate == 0 || (cInfo->getOpenDate() <= uDate && cInfo->getExpireDate() >= uDate)) return cInfo;
        }
        return NULL;
    } else {
        auto sKey = std::string(exchg);
        auto it = m_mapExchgContract.find(sKey);
        if (it != m_mapExchgContract.end()) {
            const auto& contractList = it->second;
            auto it2 = contractList.find(lKey);
            if (it2 != contractList.end()) {
                WTSContractInfo* cInfo = it2->second.get();
                if (uDate == 0 || (cInfo->getOpenDate() <= uDate && cInfo->getExpireDate() >= uDate)) return cInfo;
            }
            return NULL;
        }
    }

    return NULL;
}

uint32_t WTSBaseDataMgr::getContractSize(const char* exchg /* = "" */, uint32_t uDate /* = 0 */) {
    uint32_t ret = 0;
    if (strlen(exchg) > 0) {
        auto it = m_mapExchgContract.find(std::string(exchg));
        if (it != m_mapExchgContract.end()) {
            for (const auto& kv : it->second) {
                WTSContractInfo* cInfo = kv.second.get();
                if (uDate == 0 || (cInfo->getOpenDate() <= uDate && cInfo->getExpireDate() >= uDate)) ret++;
            }
        }
    } else {
        for (const auto& exKv : m_mapExchgContract) {
            for (const auto& kv : exKv.second) {
                WTSContractInfo* cInfo = kv.second.get();
                if (uDate == 0 || (cInfo->getOpenDate() <= uDate && cInfo->getExpireDate() >= uDate)) ret++;
            }
        }
    }

    return ret;
}

std::vector<WTSContractInfo*> WTSBaseDataMgr::getContracts(const char* exchg /* = "" */, uint32_t uDate /* = 0 */) {
    std::vector<WTSContractInfo*> ay;
    if (strlen(exchg) > 0) {
        auto it = m_mapExchgContract.find(std::string(exchg));
        if (it != m_mapExchgContract.end()) {
            for (const auto& kv : it->second) {
                WTSContractInfo* cInfo = kv.second.get();
                if (uDate == 0 || (cInfo->getOpenDate() <= uDate && cInfo->getExpireDate() >= uDate))
                    ay.push_back(cInfo);
            }
        }
    } else {
        for (const auto& exKv : m_mapExchgContract) {
            for (const auto& kv : exKv.second) {
                WTSContractInfo* cInfo = kv.second.get();
                if (uDate == 0 || (cInfo->getOpenDate() <= uDate && cInfo->getExpireDate() >= uDate))
                    ay.push_back(cInfo);
            }
        }
    }

    return ay;
}

std::vector<WTSSessionInfo*> WTSBaseDataMgr::getAllSessions() {
    std::vector<WTSSessionInfo*> ay;
    ay.reserve(m_mapSessions.size());
    for (const auto& kv : m_mapSessions) {
        ay.push_back(kv.second.get());
    }
    return ay;
}

WTSSessionInfo* WTSBaseDataMgr::getSession(const char* sid) {
    auto it = m_mapSessions.find(sid);
    return it == m_mapSessions.end() ? NULL : it->second.get();
}

WTSSessionInfo* WTSBaseDataMgr::getSessionByCode(const char* code, const char* exchg /* = "" */) {
    WTSContractInfo* ct = getContract(code, exchg);
    if (ct == NULL) return NULL;

    return ct->getCommInfo()->getSessionInfo();
}

bool WTSBaseDataMgr::isHoliday(const char* pid, uint32_t uDate, bool isTpl /* = false */) {
    uint32_t wd = TimeUtils::getWeekDay(uDate);
    if (wd == 0 || wd == 6) return true;

    std::string tplid = pid;
    if (!isTpl) tplid = getTplIDByPID(pid);

    auto it = m_mapTradingDay.find(tplid.c_str());
    if (it != m_mapTradingDay.end()) {
        const TradingDayTpl& tpl = it->second;
        return (tpl._holidays.find(uDate) != tpl._holidays.end());
    }

    return false;
}

void WTSBaseDataMgr::release() {
    m_mapContracts.clear();
    m_mapExchgContract.clear();
    m_mapSessions.clear();
    m_mapCommodities.clear();
}

bool WTSBaseDataMgr::loadSessions(const char* filename) {
    if (!StdFile::exists(filename)) {
        WTSLogger::error("Trading sessions configuration file {} not exists", filename);
        return false;
    }

    std::vector<SessionItemConfig> sessions;
    if (!QtConfigLoader::loadSessions(filename, sessions)) {
        WTSLogger::error("Loading session config file {} failed", filename);
        return false;
    }

    for (const auto& item : sessions) {
        auto sInfo = WTSSessionInfo::create(item.id.c_str(), item.name.c_str(), item.offset);

        if (item.has_single_auction) {
            sInfo->setAuctionTime(item.single_auction.from, item.single_auction.to);
        } else if (!item.auctions.empty()) {
            for (const auto& sec : item.auctions) {
                sInfo->addAuctionTime(sec.from, sec.to);
            }
        }

        if (item.sections.empty()) continue;

        for (const auto& sec : item.sections) {
            sInfo->addTradingSection(sec.from, sec.to);
        }

        m_mapSessions[item.id] = std::move(sInfo);
    }

    return true;
}

void parseCommodity(WTSCommodityInfo* pCommInfo, const CommodityRuleConfig& rule) {
    pCommInfo->setPriceTick(rule.pricetick);
    pCommInfo->setVolScale(rule.volscale);
    pCommInfo->setCategory(rule.has_category ? (ContractCategory)rule.category : CC_Stock);
    pCommInfo->setCoverMode((CoverMode)rule.covermode);
    pCommInfo->setPriceMode((PriceMode)rule.pricemode);
    pCommInfo->setTradingMode(rule.has_trademode ? (TradingMode)rule.trademode : TM_Both);
    pCommInfo->setLotsTick(rule.lotstick);
    pCommInfo->setMinLots(rule.minlots);
}

bool WTSBaseDataMgr::loadCommodities(const char* filename) {
    if (!StdFile::exists(filename)) {
        WTSLogger::error("Commodities configuration file {} not exists", filename);
        return false;
    }

    std::vector<CommodityItemConfig> commodities;
    if (!QtConfigLoader::loadCommodities(filename, commodities)) {
        WTSLogger::error("Loading commodities config file {} failed", filename);
        return false;
    }

    for (const auto& item : commodities) {
        if (item.rule.session.empty()) {
            WTSLogger::warn("No session configured for {}.{}", item.exchg.c_str(), item.pid.c_str());
            continue;
        }

        auto pCommInfo = WTSCommodityInfo::create(
            item.pid.c_str(), item.rule.name.c_str(), item.exchg.c_str(), item.rule.session.c_str(),
            item.rule.holiday.c_str());
        parseCommodity(pCommInfo.get(), item.rule);

        WTSSessionInfo* sInfo = getSession(item.rule.session.c_str());
        pCommInfo->setSessionInfo(sInfo);

        std::string key = fmt::format("{}.{}", item.exchg.c_str(), item.pid.c_str());
        m_mapCommodities[key] = std::move(pCommInfo);

        m_mapSessionCode[item.rule.session].insert(key);
    }

    WTSLogger::info("Commodities configuration file {} loaded", filename);
    return true;
}

bool WTSBaseDataMgr::loadContracts(const char* filename) {
    if (!StdFile::exists(filename)) {
        WTSLogger::error("Contracts configuration file {} not exists", filename);
        return false;
    }

    std::vector<ContractItemConfig> contracts;
    if (!QtConfigLoader::loadContracts(filename, contracts)) {
        WTSLogger::error("Loading contracts config file {} failed", filename);
        return false;
    }

    for (const auto& item : contracts) {
        WTSCommodityInfo* commInfo = NULL;
        std::string pid;
        if (item.has_product) {
            pid = item.product;
            commInfo = getCommodity(item.exchg.c_str(), pid.c_str());
        } else if (item.has_rules) {
            pid = item.code;
            std::string sid = item.rules.session.empty() ? "ALLDAY" : item.rules.session;
            std::string hid = item.rules.holiday;

            auto newComm = WTSCommodityInfo::create(pid.c_str(), item.name.c_str(), item.exchg_key.c_str(),
                                                    sid.c_str(), hid.c_str());
            commInfo = newComm.get();
            parseCommodity(commInfo, item.rules);
            WTSSessionInfo* sInfo = getSession(sid.c_str());
            commInfo->setSessionInfo(sInfo);

            std::string key = fmt::format("{}.{}", item.exchg_key.c_str(), pid.c_str());
            m_mapCommodities[key] = std::move(newComm);
            m_mapSessionCode[sid].insert(key);

            WTSLogger::debug("Commodity {} has been automatically added", key.c_str());
        }

        if (commInfo == NULL) {
            WTSLogger::warn("Commodity {}.{} not found, contract {} skipped", item.exchg.c_str(), item.product.c_str(),
                            item.code.c_str());
            continue;
        }

        auto cInfoPtr =
            WTSContractInfo::create(item.code.c_str(), item.name.c_str(), item.exchg.c_str(), pid.c_str());
        WTSContractInfo* cInfo = cInfoPtr.get();

        cInfo->setCommInfo(commInfo);
        cInfo->setVolumeLimits(item.maxmarketqty, item.maxlimitqty, item.minmarketqty, item.minlimitqty);
        cInfo->setDates(item.opendate, item.expiredate);
        cInfo->setMarginRatios(item.longmarginratio, item.shortmarginratio);

        std::string exchgKey(cInfo->getExchg());
        std::string codeKey(cInfo->getCode());
        m_mapExchgContract[exchgKey][codeKey] = std::move(cInfoPtr);

        commInfo->addCode(item.code.c_str());

        m_mapContracts[codeKey].push_back(cInfo);
    }

    WTSLogger::info("Contracts configuration file {} loaded, {} exchanges", filename, m_mapExchgContract.size());
    return true;
}

bool WTSBaseDataMgr::loadHolidays(const char* filename) {
    if (!StdFile::exists(filename)) {
        WTSLogger::error("Holidays configuration file {} not exists", filename);
        return false;
    }

    std::vector<HolidayItemConfig> holidays;
    if (!QtConfigLoader::loadHolidays(filename, holidays)) {
        WTSLogger::error("Loading holidays config file {} failed", filename);
        return false;
    }

    for (const auto& item : holidays) {
        TradingDayTpl& trdDayTpl = m_mapTradingDay[item.id];
        for (uint32_t dt : item.dates) {
            trdDayTpl._holidays.insert(dt);
        }
    }

    return true;
}

uint64_t WTSBaseDataMgr::getBoundaryTime(const char* stdPID, uint32_t tDate, bool isSession /* = false */,
                                         bool isStart /* = true */) {
    if (tDate == 0) tDate = TimeUtils::getCurDate();

    std::string tplid = stdPID;
    bool isTpl = false;
    WTSSessionInfo* sInfo = NULL;
    if (isSession) {
        sInfo = getSession(stdPID);
        tplid = DEFAULT_HOLIDAY_TPL;
        isTpl = true;
    } else {
        WTSCommodityInfo* cInfo = getCommodity(stdPID);
        if (cInfo == NULL) return 0;

        sInfo = cInfo->getSessionInfo();
    }

    if (sInfo == NULL) return 0;

    uint32_t weekday = TimeUtils::getWeekDay(tDate);
    if (weekday == 6 || weekday == 0) {
        if (isStart)
            tDate = getNextTDate(tplid.c_str(), tDate, 1, isTpl);
        else
            tDate = getPrevTDate(tplid.c_str(), tDate, 1, isTpl);
    }

    // 不偏移的最简单,只需要直接返回开盘和收盘时间即可
    if (sInfo->getOffsetMins() == 0) {
        if (isStart)
            return (uint64_t)tDate * 10000 + sInfo->getOpenTime();
        else
            return (uint64_t)tDate * 10000 + sInfo->getCloseTime();
    }

    if (sInfo->getOffsetMins() < 0) {
        // 往前偏移,就是交易日推后,一般用于外盘
        // 这个比较简单,只需要按自然日取即可
        if (isStart)
            return (uint64_t)tDate * 10000 + sInfo->getOpenTime();
        else
            return (uint64_t)TimeUtils::getNextDate(tDate) * 10000 + sInfo->getCloseTime();
    } else {
        // 往后偏移,一般国内期货夜盘都是这个,即夜盘算是第二个交易日
        // 这个比较复杂,主要节假日后第一天的边界很麻烦（如一般情况的周一）
        // 这种情况唯一方便的就是,收盘时间不需要处理
        if (!isStart) return (uint64_t)tDate * 10000 + sInfo->getCloseTime();

        // 想到一个简单的办法,就是不管怎么样,开始时间一定是上一个交易日的晚上
        // 所以我只需要拿到上一个交易日即可
        tDate = getPrevTDate(tplid.c_str(), tDate, 1, isTpl);
        return (uint64_t)tDate * 10000 + sInfo->getOpenTime();
    }
}

uint32_t WTSBaseDataMgr::calcTradingDate(const char* stdPID, uint32_t uDate, uint32_t uTime,
                                         bool isSession /* = false */) {
    if (uDate == 0) {
        TimeUtils::getDateTime(uDate, uTime);
        uTime /= 100000;
    }

    std::string tplid = stdPID;
    bool isTpl = false;
    WTSSessionInfo* sInfo = NULL;
    if (isSession) {
        sInfo = getSession(stdPID);
        tplid = DEFAULT_HOLIDAY_TPL;
        isTpl = true;
    } else {
        WTSCommodityInfo* cInfo = getCommodity(stdPID);
        if (cInfo == NULL) return uDate;

        sInfo = cInfo->getSessionInfo();
    }

    if (sInfo == NULL) return uDate;

    uint32_t offMin = sInfo->offsetTime(uTime, true);
    // 7*24交易时间单独算
    uint32_t total_mins = sInfo->getTradingMins();
    if (total_mins == 1440) {
        if (sInfo->getOffsetMins() > 0 && uTime > offMin) {
            return TimeUtils::getNextDate(uDate, 1);
        } else if (sInfo->getOffsetMins() < 0 && uTime < offMin) {
            return TimeUtils::getNextDate(uDate, -1);
        }

        return uDate;
    }

    uint32_t weekday = TimeUtils::getWeekDay(uDate);
    if (sInfo->getOffsetMins() > 0) {
        // 如果向后偏移,且当前时间大于偏移时间,说明向后跨日了
        // 这时交易日=下一个交易日
        if (uTime > offMin) {
            // 如,20151016 23:00,偏移300分钟,为5:00
            return getNextTDate(tplid.c_str(), uDate, 1, isTpl);
        } else if (weekday == 6 || weekday == 0) {
            // 如,20151017 1:00,周六,交易日为20151019
            return getNextTDate(tplid.c_str(), uDate, 1, isTpl);
        }
    } else if (sInfo->getOffsetMins() < 0) {
        // 如果向前偏移,且当前时间小于偏移时间,说明还是前一个交易日
        // 这时交易日=前一个交易日
        if (uTime < offMin) {
            // 如20151017 1:00,偏移-300分钟,为20:00
            return getPrevTDate(tplid.c_str(), uDate, 1, isTpl);
        } else if (weekday == 6 || weekday == 0) {
            // 因为向前偏移,如果在周末,则直接到下一个交易日
            return getNextTDate(tplid.c_str(), uDate, 1, isTpl);
        }
    } else if (weekday == 6 || weekday == 0) {
        // 如果没有偏移,且在周末,则直接读取下一个交易日
        return getNextTDate(tplid.c_str(), uDate, 1, isTpl);
        ;
    }

    // 其他情况,交易日=自然日
    return uDate;
}

uint32_t WTSBaseDataMgr::getTradingDate(const char* pid, uint32_t uOffDate /* = 0 */, uint32_t uOffMinute /* = 0 */,
                                        bool isTpl /* = false */) {
    const char* tplID = isTpl ? pid : getTplIDByPID(pid);

    uint32_t curDate = TimeUtils::getCurDate();
    auto it = m_mapTradingDay.find(tplID);
    if (it == m_mapTradingDay.end()) {
        return curDate;
    }

    TradingDayTpl* tpl = (TradingDayTpl*)&it->second;
    if (tpl->_cur_tdate != 0 && uOffDate == 0) return tpl->_cur_tdate;

    if (uOffDate == 0) uOffDate = curDate;

    uint32_t weekday = TimeUtils::getWeekDay(uOffDate);

    if (weekday == 6 || weekday == 0) {
        // 如果没有偏移,且在周末,则直接读取下一个交易日
        tpl->_cur_tdate = getNextTDate(tplID, uOffDate, 1, true);
        uOffDate = tpl->_cur_tdate;
    }

    // 其他情况,交易日=自然日
    return uOffDate;
}

uint32_t WTSBaseDataMgr::getNextTDate(const char* pid, uint32_t uDate, int days /* = 1 */, bool isTpl /* = false */) {
    uint32_t curDate = uDate;
    int left = days;
    while (true) {
        tm t;
        memset(&t, 0, sizeof(tm));
        t.tm_year = curDate / 10000 - 1900;
        t.tm_mon = (curDate % 10000) / 100 - 1;
        t.tm_mday = curDate % 100;
        // t.tm_isdst
        time_t ts = mktime(&t);
        ts += 86400;

        tm* newT = localtime(&ts);
        curDate = (newT->tm_year + 1900) * 10000 + (newT->tm_mon + 1) * 100 + newT->tm_mday;
        if (newT->tm_wday != 0 && newT->tm_wday != 6 && !isHoliday(pid, curDate, isTpl)) {
            // 如果不是周末,也不是节假日,则剩余的天数-1
            left--;
            if (left == 0) return curDate;
        }
    }
}

uint32_t WTSBaseDataMgr::getPrevTDate(const char* pid, uint32_t uDate, int days /* = 1 */, bool isTpl /* = false */) {
    uint32_t curDate = uDate;
    int left = days;
    while (true) {
        tm t;
        memset(&t, 0, sizeof(tm));
        t.tm_year = curDate / 10000 - 1900;
        t.tm_mon = (curDate % 10000) / 100 - 1;
        t.tm_mday = curDate % 100;
        // t.tm_isdst
        time_t ts = mktime(&t);
        ts -= 86400;

        tm* newT = localtime(&ts);
        curDate = (newT->tm_year + 1900) * 10000 + (newT->tm_mon + 1) * 100 + newT->tm_mday;
        if (newT->tm_wday != 0 && newT->tm_wday != 6 && !isHoliday(pid, curDate, isTpl)) {
            // 如果不是周末,也不是节假日,则剩余的天数-1
            left--;
            if (left == 0) return curDate;
        }
    }
}

bool WTSBaseDataMgr::isTradingDate(const char* pid, uint32_t uDate, bool isTpl /* = false */) {
    uint32_t wd = TimeUtils::getWeekDay(uDate);
    if (wd != 0 && wd != 6 && !isHoliday(pid, uDate, isTpl)) {
        return true;
    }

    return false;
}

void WTSBaseDataMgr::setTradingDate(const char* pid, uint32_t uDate, bool isTpl /* = false */) {
    std::string tplID = pid;
    if (!isTpl) tplID = getTplIDByPID(pid);

    auto it = m_mapTradingDay.find(tplID);
    if (it == m_mapTradingDay.end()) return;

    TradingDayTpl* tpl = (TradingDayTpl*)&it->second;
    tpl->_cur_tdate = uDate;
}

CodeSet* WTSBaseDataMgr::getSessionComms(const char* sid) {
    auto it = m_mapSessionCode.find(sid);
    if (it == m_mapSessionCode.end()) return NULL;

    return (CodeSet*)&it->second;
}

const char* WTSBaseDataMgr::getTplIDByPID(const char* pid) {
    const StringVector& ay = StrUtil::split(pid, ".");
    WTSCommodityInfo* commInfo = getCommodity(ay[0].c_str(), ay[1].c_str());
    if (commInfo == NULL) return "";

    return commInfo->getTradingTpl();
}