/*!
 * \file ActionPolicyMgr.cpp
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief
 */
#include "ActionPolicyMgr.h"

#include "Common/Base/StdUtils.hpp"

#include "Common/SysUtils/QtConfigLoader.h"
#include "Common/Tools/QtLogger.h"

USING_NS_QT;

ActionPolicyMgr::ActionPolicyMgr() {}

ActionPolicyMgr::~ActionPolicyMgr() {}

bool ActionPolicyMgr::init(const char* filename) {
    std::vector<ActionPolicyGroupConfig> groups;
    if (!QtConfigLoader::loadActionPolicies(filename, groups)) return false;

    for (const auto& group : groups) {
        ActionRuleGroup& gp = _rules[group.group_name];

        for (const auto& item : group.orders) {
            ActionRule aRule;
            const char* action = item.action.c_str();
            if (qt_stricmp(action, "open") == 0)
                aRule._atype = AT_Open;
            else if (qt_stricmp(action, "close") == 0)
                aRule._atype = AT_Close;
            else if (qt_stricmp(action, "closetoday") == 0)
                aRule._atype = AT_CloseToday;
            else if (qt_stricmp(action, "closeyestoday") == 0)
                aRule._atype = AT_CloseYestoday;
            else {
                WTSLogger::error("Loading action policy failed: unrecognized type {}", action);
                continue;
            }

            aRule._limit = item.limit;
            aRule._limit_s = item.limit_s;
            aRule._limit_l = item.limit_l;
            aRule._pure = item.pure;
            gp.emplace_back(aRule);
        }

        for (const auto& commid : group.filters) {
            _comm_rule_map[commid] = group.group_name;
        }
    }
    return true;
}

const ActionRuleGroup& ActionPolicyMgr::getActionRules(const char* pid) {
    std::string gpName = "default";

    {  // 先找到品种对应的规则组名称
        auto it = _comm_rule_map.find(pid);
        if (it != _comm_rule_map.end()) gpName = it->second;
    }

    {
        auto it = _rules.find(gpName);
        if (it == _rules.end()) {
            it = _rules.find("default");
            WTSLogger::error("Action policy group {} not exists, changed to default group", gpName.c_str());
        }

        assert(it != _rules.end());
        return it->second;
    }
}
