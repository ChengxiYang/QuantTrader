#include "QtFilterMgr.h"

#include <filesystem>

#include "Common/Base/CodeHelper.hpp"

#include "Common/SysUtils/QtConfigLoader.h"
#include "Common/Tools/QtLogger.h"

#include "Common/Tools/EventNotifier.h"

USING_NS_QT;

void WtFilterMgr::load_filters(const char* fileName) {
    if (_filter_file.empty() && (strlen(fileName) == 0)) return;

    if (strlen(fileName) > 0) _filter_file = fileName;

    if (!StdFile::exists(_filter_file.c_str())) {
        WTSLogger::debug("Filters configuration file {} not exists", _filter_file);
        return;
    }

    std::error_code ec;
    auto ftime = std::filesystem::last_write_time(std::filesystem::path(_filter_file), ec);
    uint64_t lastModTime = ec ? 0 : static_cast<uint64_t>(ftime.time_since_epoch().count());
    if (lastModTime <= _filter_timestamp) return;

    if (_filter_timestamp != 0) {
        WTSLogger::info("Filters configuration file {} modified, will be reloaded", _filter_file);
        if (_notifier) _notifier->notify_event("Filter file has been reloaded");
    }

    FilterConfig cfg;
    if (!QtConfigLoader::loadFilterConfig(_filter_file, cfg)) return;

    _filter_timestamp = lastModTime;

    _stra_filters.clear();
    _code_filters.clear();
    _exec_filters.clear();

    // 读策略过滤器
    for (const auto& entry : cfg.strategy_filters) {
        FilterAction fAct = FA_None;
        if (qt_stricmp(entry.action.c_str(), "ignore") == 0)
            fAct = FA_Ignore;
        else if (qt_stricmp(entry.action.c_str(), "redirect") == 0)
            fAct = FA_Redirect;

        if (fAct == FA_None) {
            WTSLogger::error("Action {} of strategy filter {} not recognized", entry.action, entry.key);
            continue;
        }

        FilterItem& fItem = _stra_filters[entry.key];
        fItem._key = entry.key;
        fItem._action = fAct;
        fItem._target = entry.target;

        WTSLogger::info("Strategy filter {} loaded", entry.key);
    }

    // 读代码过滤器
    for (const auto& entry : cfg.code_filters) {
        FilterAction fAct = FA_None;
        if (qt_stricmp(entry.action.c_str(), "ignore") == 0)
            fAct = FA_Ignore;
        else if (qt_stricmp(entry.action.c_str(), "redirect") == 0)
            fAct = FA_Redirect;

        if (fAct == FA_None) {
            WTSLogger::error("Action {} of code filter {} not recognized", entry.action, entry.key);
            continue;
        }

        FilterItem& fItem = _code_filters[entry.key];
        fItem._key = entry.key;
        fItem._action = fAct;
        fItem._target = entry.target;

        WTSLogger::info("Code filter {} loaded", entry.key);
    }

    // 读通道过滤器
    for (const auto& kv : cfg.executer_filters) {
        WTSLogger::info("Executer {} is {}", kv.first, kv.second ? "disabled" : "enabled");
        _exec_filters[kv.first] = kv.second;
    }
}

bool WtFilterMgr::is_filtered_by_executer(const char* execid) {
    auto it = _exec_filters.find(execid);
    if (it == _exec_filters.end()) return false;

    return it->second;
}

const char* FLTACT_NAMEs[] = {"Ignore", "Redirect"};

bool WtFilterMgr::is_filtered_by_strategy(const char* straName, double& targetPos, bool isDiff /* = false */) {
    auto it = _stra_filters.find(straName);
    if (it != _stra_filters.end()) {
        const FilterItem& fItem = it->second;
        if (isDiff) {
            // 如果过滤器触发，并且是增量头寸，则直接过滤掉
            WTSLogger::info("[Filters] Strategy filter {} triggered, the change of position ignored directly",
                            straName);
            return true;
        }

        WTSLogger::info("[Filters] Strategy filter {} triggered, action: {}", straName,
                        fItem._action <= FA_Redirect ? FLTACT_NAMEs[fItem._action] : "Unknown");
        if (fItem._action == FA_Ignore) {
            return true;
        } else if (fItem._action == FA_Redirect) {
            // 只有不是增量的时候,才有效
            targetPos = fItem._target;
        }

        return false;
    }

    return false;
}

bool WtFilterMgr::is_filtered_by_code(const char* stdCode, double& targetPos) {
    CodeHelper::CodeInfo cInfo = CodeHelper::extractStdCode(stdCode, NULL);
    auto cit = _code_filters.find(stdCode);
    if (cit != _code_filters.end()) {
        const FilterItem& fItem = cit->second;
        WTSLogger::info("[Filters] Code filter {} triggered, action: {}", stdCode,
                        fItem._action <= FA_Redirect ? FLTACT_NAMEs[fItem._action] : "Unknown");
        if (fItem._action == FA_Ignore) {
            return true;
        } else if (fItem._action == FA_Redirect) {
            targetPos = fItem._target;
        }

        return false;
    }

    cit = _code_filters.find(cInfo.stdCommID());
    if (cit != _code_filters.end()) {
        const FilterItem& fItem = cit->second;
        WTSLogger::info("[Filters] CommID filter {} triggered, action: {}", cInfo.stdCommID(),
                        fItem._action <= FA_Redirect ? FLTACT_NAMEs[fItem._action] : "Unknown");
        if (fItem._action == FA_Ignore) {
            return true;
        } else if (fItem._action == FA_Redirect) {
            targetPos = fItem._target;
        }

        return false;
    }

    return false;
}
