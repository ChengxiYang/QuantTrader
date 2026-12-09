#pragma once

#include <string>
#include <vector>

#include "Includes/QtConfig.hpp"

NS_QT_BEGIN

class QtConfigLoader {
   public:
    static bool loadAppConfig(const std::string& filename, QtAppConfig& out);
    static bool loadBacktestConfig(const std::string& filename, QtBacktestConfig& out);
    static bool loadLogConfig(const std::string& filename, LogConfig& out);
    static bool loadLogConfigFromContent(const std::string& content, LogConfig& out);

    static bool loadSessions(const std::string& filename, std::vector<SessionItemConfig>& out);
    static bool loadCommodities(const std::string& filename, std::vector<CommodityItemConfig>& out);
    static bool loadContracts(const std::string& filename, std::vector<ContractItemConfig>& out);
    static bool loadHolidays(const std::string& filename, std::vector<HolidayItemConfig>& out);
    static bool loadHotRules(const std::string& filename, std::vector<HotSwitchItemConfig>& out);

    static bool loadFeeTemplates(const std::string& filename, std::vector<FeeTemplateItemConfig>& out);
    static bool loadActionPolicies(const std::string& filename, std::vector<ActionPolicyGroupConfig>& out);
    static bool loadFilterConfig(const std::string& filename, FilterConfig& out);
    static bool loadAdjFactors(const std::string& filename, std::vector<AdjFactorContractConfig>& out);
};

NS_QT_END
