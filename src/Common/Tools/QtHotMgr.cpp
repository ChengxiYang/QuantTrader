#include "QtHotMgr.h"

#include "Common/SysUtils/QtConfigLoader.h"

#include "Includes/QtSwitchItem.hpp"
#include "Common/Base/CodeHelper.hpp"
#include "Common/Base/StdUtils.hpp"
#include "Common/Base/StrUtil.hpp"
#include "Common/Base/TimeUtils.hpp"
#include "Common/Base/decimal.h"

WTSHotMgr::WTSHotMgr() : m_bInitialized(false) {}

WTSHotMgr::~WTSHotMgr() = default;

const char* WTSHotMgr::getRuleTag(const char* stdCode) {
    if (m_mapCustRules.empty()) return "";

    auto len = strlen(stdCode);
    if (stdCode[len - 1] == '+' || stdCode[len - 1] == '-') len--;

    auto idx = StrUtil::findLast(stdCode, '.');
    if (idx == std::string::npos) {
        auto it = m_mapCustRules.find(std::string(stdCode, len));
        if (it == m_mapCustRules.end()) return "";

        return it->first.c_str();
    }

    const char* tail = stdCode + idx + 1;
    auto it = m_mapCustRules.find(std::string(tail, len - idx - 1));
    if (it == m_mapCustRules.end()) return "";

    return it->first.c_str();
}

double WTSHotMgr::getRuleFactor(const char* ruleTag, const char* fullPid, uint32_t uDate /* = 0 */) {
    auto tagIt = m_mapCustRules.find(ruleTag);
    if (tagIt == m_mapCustRules.end()) return 1.0;

    const auto& prodMap = tagIt->second;
    auto prodIt = prodMap.find(fullPid);
    if (prodIt == prodMap.end() || prodIt->second.empty()) return 1.0;

    const auto& dtMap = prodIt->second;
    if (uDate == 0) {
        return dtMap.rbegin()->second->get_factor();
    }

    auto it = dtMap.lower_bound(uDate);
    if (it == dtMap.end()) {
        return dtMap.rbegin()->second->get_factor();
    } else {
        WTSSwitchItem* pItem = it->second.get();
        if (pItem->switch_date() == uDate) {
            return pItem->get_factor();
        } else {
            if (it == dtMap.begin()) {
                return 1.0;
            } else {
                --it;
                return it->second->get_factor();
            }
        }
    }
}

bool WTSHotMgr::loadHots(const char* filename) {
    loadCustomRules("HOT", filename);
    m_bInitialized = true;
    return true;
}

const char* WTSHotMgr::getPrevRawCode(const char* exchg, const char* pid, uint32_t dt) {
    static thread_local char fullPid[64] = {0};
    fmtutil::format_to(fullPid, "{}.{}", exchg, pid);

    return getPrevCustomRawCode("HOT", fullPid, dt);
}

const char* WTSHotMgr::getRawCode(const char* exchg, const char* pid, uint32_t dt) {
    static thread_local char fullPid[64] = {0};
    fmtutil::format_to(fullPid, "{}.{}", exchg, pid);

    return getCustomRawCode("HOT", fullPid, dt);
}

bool WTSHotMgr::isHot(const char* exchg, const char* rawCode, uint32_t dt) {
    static thread_local char fullCode[64] = {0};
    fmtutil::format_to(fullCode, "{}.{}", exchg, rawCode);

    return isCustomHot("HOT", fullCode, dt);
}

bool WTSHotMgr::splitHotSecions(const char* exchg, const char* pid, uint32_t sDt, uint32_t eDt, HotSections& sections) {
    static thread_local char fullPid[64] = {0};
    fmtutil::format_to(fullPid, "{}.{}", exchg, pid);

    return splitCustomSections("HOT", fullPid, sDt, eDt, sections);
}

bool WTSHotMgr::loadSeconds(const char* filename) { return loadCustomRules("2ND", filename); }

const char* WTSHotMgr::getPrevSecondRawCode(const char* exchg, const char* pid, uint32_t dt) {
    static thread_local char fullPid[64] = {0};
    fmtutil::format_to(fullPid, "{}.{}", exchg, pid);

    return getPrevCustomRawCode("2ND", fullPid, dt);
}

const char* WTSHotMgr::getSecondRawCode(const char* exchg, const char* pid, uint32_t dt) {
    static thread_local char fullPid[64] = {0};
    fmtutil::format_to(fullPid, "{}.{}", exchg, pid);

    return getCustomRawCode("2ND", fullPid, dt);
}

bool WTSHotMgr::isSecond(const char* exchg, const char* rawCode, uint32_t dt) {
    static thread_local char fullCode[64] = {0};
    fmtutil::format_to(fullCode, "{}.{}", exchg, rawCode);

    return isCustomHot("2NDT", fullCode, dt);
}

bool WTSHotMgr::splitSecondSecions(const char* exchg, const char* pid, uint32_t sDt, uint32_t eDt,
                                   HotSections& sections) {
    static thread_local char fullPid[64] = {0};
    fmtutil::format_to(fullPid, "{}.{}", exchg, pid);

    return splitCustomSections("2ND", fullPid, sDt, eDt, sections);
}

bool WTSHotMgr::loadCustomRules(const char* tag, const char* filename) {
    if (!StdFile::exists(filename)) {
        return false;
    }

    std::vector<HotSwitchItemConfig> items;
    if (!QtConfigLoader::loadHotRules(filename, items)) return false;

    auto& prodMap = m_mapCustRules[tag];

    std::unordered_map<std::string, double> factorMap;
    std::unordered_map<std::string, std::string> lastCodeMap;

    for (const auto& item : items) {
        std::string fullPid = fmt::format("{}.{}", item.exchg, item.pid);
        auto& dateMap = prodMap[fullPid];
        if (factorMap.find(fullPid) == factorMap.end()) {
            factorMap[fullPid] = 1.0;
        }

        auto pItem = WTSSwitchItem::create(item.exchg.c_str(), item.pid.c_str(), item.from.c_str(), item.to.c_str(),
                                           item.date);

        double& factor = factorMap[fullPid];
        factor *= (decimal::eq(item.oldclose, 0.0) ? 1.0 : (item.oldclose / item.newclose));
        pItem->set_factor(factor);
        uint32_t swDate = pItem->switch_date();
        dateMap[swDate] = std::move(pItem);
        lastCodeMap[fullPid] = fmt::format("{}.{}", item.exchg, item.to);
    }

    for (const auto& kv : lastCodeMap) {
        m_mapCustCodes[tag].insert(kv.second);
    }
    return true;
}

const char* WTSHotMgr::getPrevCustomRawCode(const char* tag, const char* fullPid, uint32_t dt /* = 0 */) {
    if (m_mapCustRules.empty()) return "";

    if (dt == 0) dt = TimeUtils::getCurDate();

    auto tagIt = m_mapCustRules.find(tag);
    if (tagIt == m_mapCustRules.end()) return "";

    auto prodIt = tagIt->second.find(fullPid);
    if (prodIt == tagIt->second.end() || prodIt->second.empty()) return "";

    const auto& dtMap = prodIt->second;
    auto cit = dtMap.lower_bound(dt);
    if (cit != dtMap.end()) {
        if (dt < cit->first) {
            if (cit == dtMap.begin()) return "";
            --cit;
        }
        if (cit == dtMap.begin()) return "";
        --cit;
        return cit->second->to();
    } else {
        --cit;
        if (cit == dtMap.begin()) return "";
        --cit;
        return cit->second->to();
    }
}

const char* WTSHotMgr::getCustomRawCode(const char* tag, const char* fullPid, uint32_t dt /* = 0 */) {
    if (m_mapCustRules.empty()) return "";

    if (dt == 0) dt = TimeUtils::getCurDate();

    auto tagIt = m_mapCustRules.find(tag);
    if (tagIt == m_mapCustRules.end()) return "";

    auto prodIt = tagIt->second.find(fullPid);
    if (prodIt == tagIt->second.end() || prodIt->second.empty()) return "";

    const auto& dtMap = prodIt->second;
    auto cit = dtMap.lower_bound(dt);
    if (cit != dtMap.end()) {
        if (dt < cit->first) {
            if (cit == dtMap.begin()) return "";
            --cit;
        }
        return cit->second->to();
    } else {
        return dtMap.rbegin()->second->to();
    }
}

bool WTSHotMgr::isCustomHot(const char* tag, const char* fullCode, uint32_t dt /* = 0 */) {
    if (m_mapCustRules.empty()) return false;

    const auto& curHotCodes = m_mapCustCodes[tag];
    if (curHotCodes.empty()) return false;

    if (dt == 0) {
        return curHotCodes.find(fullCode) != curHotCodes.end();
    }

    auto idx = StrUtil::findFirst(fullCode, '.');
    const char* rawCode = fullCode + idx + 1;
    std::string fullPid(fullCode, idx);
    fullPid += ".";
    fullPid += CodeHelper::rawMonthCodeToRawCommID(rawCode);

    auto tagIt = m_mapCustRules.find(tag);
    if (tagIt == m_mapCustRules.end()) return false;

    auto prodIt = tagIt->second.find(fullPid);
    if (prodIt == tagIt->second.end() || prodIt->second.empty()) return false;

    const auto& dtMap = prodIt->second;
    auto cit = dtMap.lower_bound(dt);
    if (cit != dtMap.end()) {
        WTSSwitchItem* pItem = cit->second.get();
        if (pItem->switch_date() > dt) {
            if (cit == dtMap.begin()) return false;
            --cit;
        }
        pItem = cit->second.get();
        if (strcmp(pItem->to(), rawCode) == 0) return true;
    } else if (!dtMap.empty()) {
        WTSSwitchItem* pItem = dtMap.rbegin()->second.get();
        if (strcmp(pItem->to(), rawCode) == 0) return true;
    }

    return false;
}

bool WTSHotMgr::splitCustomSections(const char* tag, const char* fullPid, uint32_t sDt, uint32_t eDt,
                                    HotSections& sections) {
    if (m_mapCustRules.empty()) return false;

    auto tagIt = m_mapCustRules.find(tag);
    if (tagIt == m_mapCustRules.end()) return false;

    auto prodIt = tagIt->second.find(fullPid);
    if (prodIt == tagIt->second.end() || prodIt->second.empty()) return false;

    const auto& dtMap = prodIt->second;
    uint32_t leftDate = sDt;
    uint32_t lastDate = 0;
    const char* curHot = "";
    double prevFactor = 1.0;
    for (const auto& kv : dtMap) {
        uint32_t curDate = kv.first;
        WTSSwitchItem* hotItem = kv.second.get();

        if (curDate > eDt) {
            sections.emplace_back(HotSection(hotItem->from(), leftDate, eDt, prevFactor));
        } else if (leftDate < curDate) {
            if (strlen(hotItem->from()) > 0) {
                sections.emplace_back(
                    HotSection(hotItem->from(), leftDate, TimeUtils::getNextDate(curDate, -1), prevFactor));
            }
            leftDate = curDate;
        }

        lastDate = curDate;
        prevFactor = hotItem->get_factor();
        curHot = hotItem->to();
    }

    if (leftDate >= lastDate && lastDate != 0) {
        sections.emplace_back(HotSection(curHot, leftDate, eDt, prevFactor));
    }

    return true;
}

void WTSHotMgr::release() { m_mapCustRules.clear(); }
