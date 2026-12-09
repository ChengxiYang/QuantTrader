#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "QtMarcos.h"

NS_QT_BEGIN

// ============================================================================
// 1. 数据存储与读取配置 (IDataReader / IBtDtReader / IRdmDtReader)
// ============================================================================
struct DataStoreConfig {
    std::string module;
    std::string path;
    std::string his_path;
    std::string adjfactor;
    uint32_t adjust_flag = 0;
    std::string raw_yaml;
};

struct DataMgrConfig {
    bool align_by_section = false;
    DataStoreConfig store;
};

// ============================================================================
// 2. 事件广播配置 (EventNotifier)
// ============================================================================
struct NotifierConfig {
    bool active = false;
    std::string url;
};

// ============================================================================
// 3. 日志配置 (WTSLogger)
// ============================================================================
struct LogSinkConfig {
    std::string type;
    std::string filename;
    std::string pattern;
    bool truncate = false;
};

struct LoggerItemConfig {
    bool async = false;
    std::string level;
    std::vector<LogSinkConfig> sinks;
};

struct LogConfig {
    std::unordered_map<std::string, LoggerItemConfig> loggers;
    std::unordered_map<std::string, LoggerItemConfig> dyn_patterns;
};

// ============================================================================
// 4. 风控配置 (Engine RiskMon & Trader Flow Risk)
// ============================================================================
struct RiskMonConfig {
    bool active = false;
    std::string module;
    std::string name;
    std::string raw_yaml;
};

struct TraderRiskPolicyConfig {
    uint32_t cancel_total_limits = 0;
    uint32_t cancel_times_boundary = 0;
    uint32_t cancel_stat_timespan = 0;
    uint32_t order_total_limits = 0;
    uint32_t order_times_boundary = 0;
    uint32_t order_stat_timespan = 0;
};

struct TraderRiskConfig {
    bool active = false;
    std::unordered_map<std::string, TraderRiskPolicyConfig> policy;
};

// ============================================================================
// 5. 行情插件配置 (IParserApi / ParserAdapter / ParserMock)
// ============================================================================
struct ParserConfig {
    bool active = true;
    std::string id;
    std::string module;
    std::string code;
    std::string filter;
    bool check_time = false;
    int32_t core = -1;

    // Mock / 回放行情专用字段
    std::string mode;
    std::string file;
    uint32_t interval_ms = 500;
    bool loop = false;
    bool rewrite_time = false;
    bool use_local_time = true;
    uint32_t start_date = 0;
    uint32_t start_time = 0;
    uint32_t time_step_ms = 0;
    bool has_time_step_ms = false;
    double base_price = 10.0;
    double volatility = 0.001;
    double price_tick = 0.01;
    uint32_t seed = 42;
    std::unordered_map<std::string, double> prices;

    // 预留给自定义极速行情/FPGA插件的原始配置块
    std::string raw_yaml;
};

// ============================================================================
// 6. 交易插件配置 (ITraderApi / TraderAdapter / TraderXTP / TraderMock)
// ============================================================================
struct InitPositionConfig {
    std::string exchg;
    std::string code;
    double pre_pos = 0.0;
    double avg_price = 0.0;
};

struct TraderConfig {
    bool active = true;
    std::string id;
    std::string module;
    std::string user;
    std::string pass;
    bool savedata = false;
    bool ignore_selfmatch = false;
    TraderRiskConfig riskmon;

    // TraderXTP 专用字段
    std::string acckey;
    std::string host;
    int32_t port = 0;
    int32_t client = 1;
    bool quick = false;
    std::string flowdir;
    uint32_t hbinterval = 15;
    std::string xtpmodule;

    // TraderMock 专用字段
    double init_cash = 1000000.0;
    double commission_rate = 0.0003;
    std::string fill_mode;
    uint32_t fill_delay_ms = 100;
    bool t_plus_one = true;
    uint32_t trading_date = 0;
    std::vector<InitPositionConfig> init_positions;

    // 预留给自定义交易网关插件的原始配置块
    std::string raw_yaml;
};

// ============================================================================
// 7. 高频/套利策略配置 (HftStrategy)
// ============================================================================
struct HftStrategyConfig {
    bool active = true;
    std::string id;
    std::string name;
    std::string trader;
    bool agent = true;
    int32_t slippage = 0;
    std::unordered_map<std::string, std::string> params;
    std::string raw_yaml;

    bool has(const char* key) const {
        return key != nullptr && params.find(key) != params.end();
    }

    std::string getString(const char* key, const std::string& defVal = "") const {
        if (key == nullptr) return defVal;
        auto it = params.find(key);
        return it == params.end() ? defVal : it->second;
    }

    double getDouble(const char* key, double defVal = 0.0) const {
        if (key == nullptr) return defVal;
        auto it = params.find(key);
        if (it == params.end() || it->second.empty()) return defVal;
        return std::strtod(it->second.c_str(), nullptr);
    }

    int32_t getInt32(const char* key, int32_t defVal = 0) const {
        if (key == nullptr) return defVal;
        auto it = params.find(key);
        if (it == params.end() || it->second.empty()) return defVal;
        return static_cast<int32_t>(std::strtol(it->second.c_str(), nullptr, 10));
    }

    uint32_t getUInt32(const char* key, uint32_t defVal = 0) const {
        if (key == nullptr) return defVal;
        auto it = params.find(key);
        if (it == params.end() || it->second.empty()) return defVal;
        return static_cast<uint32_t>(std::strtoul(it->second.c_str(), nullptr, 10));
    }

    bool getBool(const char* key, bool defVal = false) const {
        if (key == nullptr) return defVal;
        auto it = params.find(key);
        if (it == params.end() || it->second.empty()) return defVal;
        const std::string& v = it->second;
        if (v == "true" || v == "True" || v == "TRUE" || v == "1" || v == "yes" || v == "on") return true;
        if (v == "false" || v == "False" || v == "FALSE" || v == "0" || v == "no" || v == "off") return false;
        return defVal;
    }
};

// ============================================================================
// 8. 主程序与回测运行配置 (QtRunner / QtHftEngine / QtBtRunner / HisDataReplayer)
// ============================================================================
struct BaseFilesConfig {
    std::string session;
    std::vector<std::string> commodities;
    std::vector<std::string> contracts;
    std::string holiday;
    std::string hot;
    std::string second;
    std::unordered_map<std::string, std::string> rules;
};

struct ProductEnvConfig {
    std::string session;
};

struct EnvConfig {
    std::string name = "hft";
    std::string mode = "product";
    std::string filters;
    std::string fees;
    bool spsc_enabled = true;
    int32_t engine_core = -1;
    bool busy_spin = false;
    bool has_busy_spin = false;
    ProductEnvConfig product;
    RiskMonConfig riskmon;
};

struct QtAppConfig {
    BaseFilesConfig basefiles;
    EnvConfig env;
    DataMgrConfig data;
    std::string bspolicy;
    NotifierConfig notifier;
    std::vector<ParserConfig> parsers;
    std::vector<TraderConfig> traders;
    std::vector<HftStrategyConfig> strategies_hft;
};

struct MatchEngineConfig {
    double cancelrate = 0.0;
};

struct ReplayerConfig {
    std::string mode = "csv";
    std::string path;
    std::string adjfactor;
    std::string fees;
    uint64_t stime = 0;
    uint64_t etime = 0;
    uint32_t cache_clear_days = 0;
    bool tick = false;
    uint32_t adjust_flag = 0;
    bool align_by_section = false;
    bool dont_simtick_if_notrade = false;
    bool has_store = false;
    DataStoreConfig store;
    BaseFilesConfig basefiles;
};

struct HftMockerConfig {
    std::string module;
    bool use_newpx = false;
    uint32_t error_rate = 0;
    bool match_this_tick = false;
    HftStrategyConfig strategy;
};

struct QtBacktestConfig {
    ReplayerConfig replayer;
    HftMockerConfig hft;
};

// ============================================================================
// 9. 基础数据与规则配置文件结构 (sessions / commodities / contracts / holidays / hot / fees / bspolicy / filters / adjfactor)
// ============================================================================
struct SessionSectionConfig {
    uint32_t from = 0;
    uint32_t to = 0;
};

struct SessionItemConfig {
    std::string id;
    std::string name;
    int32_t offset = 0;
    bool has_single_auction = false;
    SessionSectionConfig single_auction;
    std::vector<SessionSectionConfig> auctions;
    std::vector<SessionSectionConfig> sections;
};

struct CommodityRuleConfig {
    std::string name;
    std::string session;
    std::string holiday;
    double pricetick = 0.0;
    uint32_t volscale = 1;
    bool has_category = false;
    uint32_t category = 0;
    uint32_t covermode = 0;
    uint32_t pricemode = 0;
    bool has_trademode = false;
    uint32_t trademode = 0;
    double lotstick = 1.0;
    double minlots = 1.0;
};

struct CommodityItemConfig {
    std::string exchg;
    std::string pid;
    CommodityRuleConfig rule;
};

struct ContractItemConfig {
    std::string exchg_key;
    std::string code;
    std::string name;
    std::string exchg;
    std::string product;
    bool has_product = false;
    bool has_rules = false;
    CommodityRuleConfig rules;
    uint32_t maxmarketqty = 1000000;
    uint32_t maxlimitqty = 1000000;
    uint32_t minmarketqty = 1;
    uint32_t minlimitqty = 1;
    uint32_t opendate = 0;
    uint32_t expiredate = 0;
    double longmarginratio = 0.0;
    double shortmarginratio = 0.0;
};

struct HolidayItemConfig {
    std::string id;
    std::vector<uint32_t> dates;
};

struct HotSwitchItemConfig {
    std::string exchg;
    std::string pid;
    std::string from;
    std::string to;
    uint32_t date = 0;
    double oldclose = 0.0;
    double newclose = 0.0;
};

struct FeeTemplateItemConfig {
    std::string full_pid;
    double open = 0.0;
    double close = 0.0;
    double closetoday = 0.0;
    bool byvolume = false;
    double margin = 0.0;
};

struct ActionRuleItemConfig {
    std::string action;
    uint32_t limit = 0;
    uint32_t limit_s = 0;
    uint32_t limit_l = 0;
    bool pure = false;
};

struct ActionPolicyGroupConfig {
    std::string group_name;
    std::vector<ActionRuleItemConfig> orders;
    std::vector<std::string> filters;
};

struct FilterEntryConfig {
    std::string key;
    std::string action;
    double target = 0.0;
};

struct FilterConfig {
    std::vector<FilterEntryConfig> strategy_filters;
    std::vector<FilterEntryConfig> code_filters;
    std::unordered_map<std::string, bool> executer_filters;
};

struct AdjFactorRecordConfig {
    uint32_t date = 0;
    double factor = 1.0;
};

struct AdjFactorContractConfig {
    std::string exchg;
    std::string code;
    std::vector<AdjFactorRecordConfig> factors;
};

NS_QT_END
