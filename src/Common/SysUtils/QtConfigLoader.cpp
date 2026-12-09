#include "QtConfigLoader.h"

#include <yaml-cpp/yaml.h>

#include "Common/Base/StdUtils.hpp"

NS_QT_BEGIN

namespace {

template <typename T>
T getOr(const YAML::Node& node, const char* key, const T& defVal) {
    if (!node || !node.IsMap()) return defVal;
    const YAML::Node child = node[key];
    if (!child || child.IsNull()) return defVal;
    try {
        return child.as<T>();
    } catch (...) {
        return defVal;
    }
}

bool hasKey(const YAML::Node& node, const char* key) {
    if (!node || !node.IsMap()) return false;
    const YAML::Node child = node[key];
    return static_cast<bool>(child) && !child.IsNull();
}

void parseStringOrList(const YAML::Node& node, std::vector<std::string>& out) {
    if (!node || node.IsNull()) return;
    if (node.IsScalar()) {
        std::string s = node.as<std::string>();
        if (!s.empty()) out.emplace_back(std::move(s));
    } else if (node.IsSequence()) {
        for (const auto& item : node) {
            if (item && item.IsScalar()) {
                std::string s = item.as<std::string>();
                if (!s.empty()) out.emplace_back(std::move(s));
            }
        }
    }
}

void parseBaseFiles(const YAML::Node& node, BaseFilesConfig& out) {
    if (!node || !node.IsMap()) return;
    out.session = getOr<std::string>(node, "session", "");
    parseStringOrList(node["commodity"], out.commodities);
    parseStringOrList(node["contract"], out.contracts);
    out.holiday = getOr<std::string>(node, "holiday", "");
    out.hot = getOr<std::string>(node, "hot", "");
    out.second = getOr<std::string>(node, "second", "");
    const YAML::Node rules = node["rules"];
    if (rules && rules.IsMap()) {
        for (const auto& kv : rules) {
            if (kv.first.IsScalar() && kv.second.IsScalar()) {
                out.rules[kv.first.as<std::string>()] = kv.second.as<std::string>();
            }
        }
    }
}

void parseDataStore(const YAML::Node& node, DataStoreConfig& out) {
    if (!node || !node.IsMap()) return;
    out.module = getOr<std::string>(node, "module", "");
    out.path = getOr<std::string>(node, "path", "");
    out.his_path = getOr<std::string>(node, "his_path", "");
    out.adjfactor = getOr<std::string>(node, "adjfactor", "");
    out.adjust_flag = getOr<uint32_t>(node, "adjust_flag", 0);
    out.raw_yaml = YAML::Dump(node);
}

void parseRiskMon(const YAML::Node& node, RiskMonConfig& out) {
    if (!node || !node.IsMap()) return;
    out.active = getOr<bool>(node, "active", false);
    out.module = getOr<std::string>(node, "module", "");
    out.name = getOr<std::string>(node, "name", "");
    out.raw_yaml = YAML::Dump(node);
}

void parseParser(const YAML::Node& node, ParserConfig& out) {
    if (!node || !node.IsMap()) return;
    out.active = getOr<bool>(node, "active", false);
    out.id = getOr<std::string>(node, "id", "");
    out.module = getOr<std::string>(node, "module", "");
    out.code = getOr<std::string>(node, "code", "");
    out.filter = getOr<std::string>(node, "filter", "");
    out.check_time = getOr<bool>(node, "check_time", false);
    out.core = getOr<int32_t>(node, "core", -1);

    out.mode = getOr<std::string>(node, "mode", "");
    out.file = getOr<std::string>(node, "file", "");
    out.interval_ms = getOr<uint32_t>(node, "interval_ms", 500);
    out.loop = getOr<bool>(node, "loop", false);
    out.rewrite_time = getOr<bool>(node, "rewrite_time", false);
    out.use_local_time = getOr<bool>(node, "use_local_time", true);
    out.start_date = getOr<uint32_t>(node, "start_date", 0);
    out.start_time = getOr<uint32_t>(node, "start_time", 0);
    out.has_time_step_ms = hasKey(node, "time_step_ms");
    out.time_step_ms = getOr<uint32_t>(node, "time_step_ms", 0);
    out.base_price = getOr<double>(node, "base_price", 10.0);
    out.volatility = getOr<double>(node, "volatility", 0.001);
    out.price_tick = getOr<double>(node, "price_tick", 0.01);
    out.seed = getOr<uint32_t>(node, "seed", 42);

    const YAML::Node prices = node["prices"];
    if (prices && prices.IsMap()) {
        for (const auto& kv : prices) {
            if (kv.first.IsScalar() && kv.second.IsScalar()) {
                try {
                    out.prices[kv.first.as<std::string>()] = kv.second.as<double>();
                } catch (...) {
                }
            }
        }
    }

    out.raw_yaml = YAML::Dump(node);
}

void parseTrader(const YAML::Node& node, TraderConfig& out) {
    if (!node || !node.IsMap()) return;
    out.active = getOr<bool>(node, "active", false);
    out.id = getOr<std::string>(node, "id", "");
    out.module = getOr<std::string>(node, "module", "");
    out.user = getOr<std::string>(node, "user", "");
    out.pass = getOr<std::string>(node, "pass", "");
    out.savedata = getOr<bool>(node, "savedata", false);
    out.ignore_selfmatch = getOr<bool>(node, "ignore_selfmatch", false);

    const YAML::Node risk = node["riskmon"];
    if (risk && risk.IsMap()) {
        out.riskmon.active = getOr<bool>(risk, "active", false);
        const YAML::Node policy = risk["policy"];
        if (policy && policy.IsMap()) {
            for (const auto& kv : policy) {
                if (!kv.first.IsScalar() || !kv.second.IsMap()) continue;
                TraderRiskPolicyConfig p;
                p.cancel_total_limits = getOr<uint32_t>(kv.second, "cancel_total_limits", 0);
                p.cancel_times_boundary = getOr<uint32_t>(kv.second, "cancel_times_boundary", 0);
                p.cancel_stat_timespan = getOr<uint32_t>(kv.second, "cancel_stat_timespan", 0);
                p.order_total_limits = getOr<uint32_t>(kv.second, "order_total_limits", 0);
                p.order_times_boundary = getOr<uint32_t>(kv.second, "order_times_boundary", 0);
                p.order_stat_timespan = getOr<uint32_t>(kv.second, "order_stat_timespan", 0);
                out.riskmon.policy[kv.first.as<std::string>()] = p;
            }
        }
    }

    // XTP fields
    out.acckey = getOr<std::string>(node, "acckey", "");
    out.host = getOr<std::string>(node, "host", "");
    out.port = getOr<int32_t>(node, "port", 0);
    out.client = getOr<int32_t>(node, "client", 1);
    out.quick = getOr<bool>(node, "quick", false);
    out.flowdir = getOr<std::string>(node, "flowdir", "");
    out.hbinterval = getOr<uint32_t>(node, "hbinterval", 15);
    out.xtpmodule = getOr<std::string>(node, "xtpmodule", "");

    // Mock fields
    out.init_cash = getOr<double>(node, "init_cash", 1000000.0);
    out.commission_rate = getOr<double>(node, "commission_rate", 0.0003);
    out.fill_mode = getOr<std::string>(node, "fill_mode", "");
    out.fill_delay_ms = getOr<uint32_t>(node, "fill_delay_ms", 100);
    out.t_plus_one = getOr<bool>(node, "t_plus_one", true);
    out.trading_date = getOr<uint32_t>(node, "trading_date", 0);

    const YAML::Node initPos = node["init_positions"];
    if (initPos && initPos.IsSequence()) {
        for (const auto& item : initPos) {
            if (!item || !item.IsMap()) continue;
            InitPositionConfig pos;
            pos.exchg = getOr<std::string>(item, "exchg", "");
            pos.code = getOr<std::string>(item, "code", "");
            pos.pre_pos = getOr<double>(item, "pre_pos", 0.0);
            pos.avg_price = getOr<double>(item, "avg_price", 0.0);
            out.init_positions.emplace_back(std::move(pos));
        }
    }

    out.raw_yaml = YAML::Dump(node);
}

void parseStrategy(const YAML::Node& node, HftStrategyConfig& out) {
    if (!node || !node.IsMap()) return;
    out.active = getOr<bool>(node, "active", false);
    out.id = getOr<std::string>(node, "id", "");
    out.name = getOr<std::string>(node, "name", "");
    out.trader = getOr<std::string>(node, "trader", "");
    out.agent = getOr<bool>(node, "agent", true);
    out.slippage = getOr<int32_t>(node, "slippage", 0);

    const YAML::Node params = node["params"];
    if (params && params.IsMap()) {
        for (const auto& kv : params) {
            if (kv.first.IsScalar() && kv.second.IsScalar()) {
                out.params[kv.first.as<std::string>()] = kv.second.as<std::string>();
            }
        }
        out.raw_yaml = YAML::Dump(params);
    }
}

void parseLoggerItem(const YAML::Node& node, LoggerItemConfig& out) {
    if (!node || !node.IsMap()) return;
    out.async = getOr<bool>(node, "async", false);
    out.level = getOr<std::string>(node, "level", "info");
    const YAML::Node sinks = node["sinks"];
    if (sinks && sinks.IsSequence()) {
        for (const auto& s : sinks) {
            if (!s || !s.IsMap()) continue;
            LogSinkConfig sink;
            sink.type = getOr<std::string>(s, "type", "");
            sink.filename = getOr<std::string>(s, "filename", "");
            sink.pattern = getOr<std::string>(s, "pattern", "");
            sink.truncate = getOr<bool>(s, "truncate", false);
            out.sinks.emplace_back(std::move(sink));
        }
    }
}

bool parseLogNode(const YAML::Node& root, LogConfig& out) {
    if (!root || !root.IsMap()) return false;
    for (const auto& kv : root) {
        if (!kv.first.IsScalar() || !kv.second.IsMap()) continue;
        std::string key = kv.first.as<std::string>();
        if (key == "dyn_pattern") {
            for (const auto& pkv : kv.second) {
                if (!pkv.first.IsScalar() || !pkv.second.IsMap()) continue;
                LoggerItemConfig item;
                parseLoggerItem(pkv.second, item);
                out.dyn_patterns[pkv.first.as<std::string>()] = std::move(item);
            }
        } else {
            LoggerItemConfig item;
            parseLoggerItem(kv.second, item);
            out.loggers[std::move(key)] = std::move(item);
        }
    }
    return true;
}

void parseCommodityRule(const YAML::Node& node, CommodityRuleConfig& out) {
    if (!node || !node.IsMap()) return;
    out.name = getOr<std::string>(node, "name", "");
    out.session = getOr<std::string>(node, "session", "");
    out.holiday = getOr<std::string>(node, "holiday", "");
    out.pricetick = getOr<double>(node, "pricetick", 0.0);
    out.volscale = getOr<uint32_t>(node, "volscale", 1);
    out.has_category = hasKey(node, "category");
    out.category = getOr<uint32_t>(node, "category", 0);
    out.covermode = getOr<uint32_t>(node, "covermode", 0);
    out.pricemode = getOr<uint32_t>(node, "pricemode", 0);
    out.has_trademode = hasKey(node, "trademode");
    out.trademode = getOr<uint32_t>(node, "trademode", 0);
    out.lotstick = getOr<double>(node, "lotstick", 1.0);
    out.minlots = getOr<double>(node, "minlots", 1.0);
}

}  // namespace

bool QtConfigLoader::loadAppConfig(const std::string& filename, QtAppConfig& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;

        out = QtAppConfig{};
        parseBaseFiles(root["basefiles"], out.basefiles);

        const YAML::Node env = root["env"];
        if (env && env.IsMap()) {
            out.env.name = getOr<std::string>(env, "name", "hft");
            out.env.mode = getOr<std::string>(env, "mode", "product");
            out.env.filters = getOr<std::string>(env, "filters", "");
            out.env.fees = getOr<std::string>(env, "fees", "");
            out.env.spsc_enabled = getOr<bool>(env, "spsc_enabled", true);
            out.env.engine_core = getOr<int32_t>(env, "engine_core", -1);
            out.env.has_busy_spin = hasKey(env, "busy_spin");
            out.env.busy_spin = getOr<bool>(env, "busy_spin", out.env.engine_core >= 0);
            const YAML::Node prod = env["product"];
            if (prod && prod.IsMap()) {
                out.env.product.session = getOr<std::string>(prod, "session", "");
            }
            parseRiskMon(env["riskmon"], out.env.riskmon);
        }

        const YAML::Node data = root["data"];
        if (data && data.IsMap()) {
            out.data.align_by_section = getOr<bool>(data, "align_by_section", false);
            parseDataStore(data["store"], out.data.store);
        }

        out.bspolicy = getOr<std::string>(root, "bspolicy", "");

        const YAML::Node notifier = root["notifier"];
        if (notifier && notifier.IsMap()) {
            out.notifier.active = getOr<bool>(notifier, "active", false);
            out.notifier.url = getOr<std::string>(notifier, "url", "");
        }

        auto loadParserSeq = [&](const YAML::Node& seq) {
            if (!seq || !seq.IsSequence()) return;
            for (const auto& item : seq) {
                ParserConfig p;
                parseParser(item, p);
                out.parsers.emplace_back(std::move(p));
            }
        };
        const YAML::Node parsers = root["parsers"];
        if (parsers) {
            if (parsers.IsScalar()) {
                std::string pfile = parsers.as<std::string>();
                if (StdFile::exists(pfile.c_str())) {
                    YAML::Node ext = YAML::LoadFile(pfile);
                    loadParserSeq(ext["parsers"]);
                }
            } else if (parsers.IsSequence()) {
                loadParserSeq(parsers);
            }
        }

        auto loadTraderSeq = [&](const YAML::Node& seq) {
            if (!seq || !seq.IsSequence()) return;
            for (const auto& item : seq) {
                TraderConfig t;
                parseTrader(item, t);
                out.traders.emplace_back(std::move(t));
            }
        };
        const YAML::Node traders = root["traders"];
        if (traders) {
            if (traders.IsScalar()) {
                std::string tfile = traders.as<std::string>();
                if (StdFile::exists(tfile.c_str())) {
                    YAML::Node ext = YAML::LoadFile(tfile);
                    loadTraderSeq(ext["traders"]);
                }
            } else if (traders.IsSequence()) {
                loadTraderSeq(traders);
            }
        }

        const YAML::Node strategies = root["strategies"];
        if (strategies && strategies.IsMap()) {
            const YAML::Node hft = strategies["hft"];
            if (hft && hft.IsSequence()) {
                for (const auto& item : hft) {
                    HftStrategyConfig s;
                    parseStrategy(item, s);
                    out.strategies_hft.emplace_back(std::move(s));
                }
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadBacktestConfig(const std::string& filename, QtBacktestConfig& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;

        out = QtBacktestConfig{};
        const YAML::Node rep = root["replayer"];
        if (rep && rep.IsMap()) {
            out.replayer.mode = getOr<std::string>(rep, "mode", "csv");
            out.replayer.path = getOr<std::string>(rep, "path", "");
            out.replayer.adjfactor = getOr<std::string>(rep, "adjfactor", "");
            out.replayer.fees = getOr<std::string>(rep, "fees", "");
            out.replayer.stime = getOr<uint64_t>(rep, "stime", 0);
            out.replayer.etime = getOr<uint64_t>(rep, "etime", 0);
            out.replayer.cache_clear_days = getOr<uint32_t>(rep, "cache_clear_days", 0);
            out.replayer.tick = getOr<bool>(rep, "tick", false);
            out.replayer.adjust_flag = getOr<uint32_t>(rep, "adjust_flag", 0);
            out.replayer.align_by_section = getOr<bool>(rep, "align_by_section", false);
            out.replayer.dont_simtick_if_notrade = getOr<bool>(rep, "dont_simtick_if_notrade", false);
            out.replayer.has_store = hasKey(rep, "store");
            if (out.replayer.has_store) {
                parseDataStore(rep["store"], out.replayer.store);
            }
            parseBaseFiles(rep["basefiles"], out.replayer.basefiles);
        }

        const YAML::Node hft = root["hft"];
        if (hft && hft.IsMap()) {
            out.hft.module = getOr<std::string>(hft, "module", "");
            out.hft.use_newpx = getOr<bool>(hft, "use_newpx", false);
            out.hft.error_rate = getOr<uint32_t>(hft, "error_rate", 0);
            out.hft.match_this_tick = getOr<bool>(hft, "match_this_tick", false);
            parseStrategy(hft["strategy"], out.hft.strategy);
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadLogConfig(const std::string& filename, LogConfig& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        out = LogConfig{};
        return parseLogNode(root, out);
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadLogConfigFromContent(const std::string& content, LogConfig& out) {
    try {
        YAML::Node root = YAML::Load(content);
        out = LogConfig{};
        return parseLogNode(root, out);
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadSessions(const std::string& filename, std::vector<SessionItemConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& kv : root) {
            if (!kv.first.IsScalar() || !kv.second.IsMap()) continue;
            SessionItemConfig s;
            s.id = kv.first.as<std::string>();
            s.name = getOr<std::string>(kv.second, "name", "");
            s.offset = getOr<int32_t>(kv.second, "offset", 0);
            if (hasKey(kv.second, "auction") && kv.second["auction"].IsMap()) {
                s.has_single_auction = true;
                s.single_auction.from = getOr<uint32_t>(kv.second["auction"], "from", 0);
                s.single_auction.to = getOr<uint32_t>(kv.second["auction"], "to", 0);
            } else if (hasKey(kv.second, "auctions") && kv.second["auctions"].IsSequence()) {
                for (const auto& a : kv.second["auctions"]) {
                    if (a && a.IsMap()) {
                        s.auctions.push_back({getOr<uint32_t>(a, "from", 0), getOr<uint32_t>(a, "to", 0)});
                    }
                }
            }
            const YAML::Node secs = kv.second["sections"];
            if (secs && secs.IsSequence()) {
                for (const auto& sec : secs) {
                    if (sec && sec.IsMap()) {
                        s.sections.push_back({getOr<uint32_t>(sec, "from", 0), getOr<uint32_t>(sec, "to", 0)});
                    }
                }
            }
            out.emplace_back(std::move(s));
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadCommodities(const std::string& filename, std::vector<CommodityItemConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& exKv : root) {
            if (!exKv.first.IsScalar() || !exKv.second.IsMap()) continue;
            std::string exchg = exKv.first.as<std::string>();
            for (const auto& pidKv : exKv.second) {
                if (!pidKv.first.IsScalar() || !pidKv.second.IsMap()) continue;
                CommodityItemConfig item;
                item.exchg = exchg;
                item.pid = pidKv.first.as<std::string>();
                parseCommodityRule(pidKv.second, item.rule);
                out.emplace_back(std::move(item));
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadContracts(const std::string& filename, std::vector<ContractItemConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& exKv : root) {
            if (!exKv.first.IsScalar() || !exKv.second.IsMap()) continue;
            std::string exchgKey = exKv.first.as<std::string>();
            for (const auto& codeKv : exKv.second) {
                if (!codeKv.first.IsScalar() || !codeKv.second.IsMap()) continue;
                const YAML::Node& jc = codeKv.second;
                ContractItemConfig item;
                item.exchg_key = exchgKey;
                item.code = codeKv.first.as<std::string>();
                item.name = getOr<std::string>(jc, "name", "");
                item.exchg = getOr<std::string>(jc, "exchg", exchgKey);
                item.has_product = hasKey(jc, "product");
                item.product = getOr<std::string>(jc, "product", "");
                item.has_rules = hasKey(jc, "rules") && jc["rules"].IsMap();
                if (item.has_rules) {
                    parseCommodityRule(jc["rules"], item.rules);
                }
                item.maxmarketqty = getOr<uint32_t>(jc, "maxmarketqty", 1000000);
                item.maxlimitqty = getOr<uint32_t>(jc, "maxlimitqty", 1000000);
                item.minmarketqty = getOr<uint32_t>(jc, "minmarketqty", 1);
                item.minlimitqty = getOr<uint32_t>(jc, "minlimitqty", 1);
                item.opendate = getOr<uint32_t>(jc, "opendate", 0);
                item.expiredate = getOr<uint32_t>(jc, "expiredate", 0);
                item.longmarginratio = getOr<double>(jc, "longmarginratio", 0.0);
                item.shortmarginratio = getOr<double>(jc, "shortmarginratio", 0.0);
                out.emplace_back(std::move(item));
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadHolidays(const std::string& filename, std::vector<HolidayItemConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& kv : root) {
            if (!kv.first.IsScalar() || !kv.second.IsSequence()) continue;
            HolidayItemConfig h;
            h.id = kv.first.as<std::string>();
            for (const auto& d : kv.second) {
                if (d && d.IsScalar()) {
                    h.dates.push_back(d.as<uint32_t>());
                }
            }
            out.emplace_back(std::move(h));
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadHotRules(const std::string& filename, std::vector<HotSwitchItemConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& exKv : root) {
            if (!exKv.first.IsScalar() || !exKv.second.IsMap()) continue;
            std::string exchg = exKv.first.as<std::string>();
            for (const auto& pidKv : exKv.second) {
                if (!pidKv.first.IsScalar() || !pidKv.second.IsSequence()) continue;
                std::string pid = pidKv.first.as<std::string>();
                for (const auto& h : pidKv.second) {
                    if (!h || !h.IsMap()) continue;
                    HotSwitchItemConfig item;
                    item.exchg = exchg;
                    item.pid = pid;
                    item.from = getOr<std::string>(h, "from", "");
                    item.to = getOr<std::string>(h, "to", "");
                    item.date = getOr<uint32_t>(h, "date", 0);
                    item.oldclose = getOr<double>(h, "oldclose", 0.0);
                    item.newclose = getOr<double>(h, "newclose", 0.0);
                    out.emplace_back(std::move(item));
                }
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadFeeTemplates(const std::string& filename, std::vector<FeeTemplateItemConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& kv : root) {
            if (!kv.first.IsScalar() || !kv.second.IsMap()) continue;
            FeeTemplateItemConfig f;
            f.full_pid = kv.first.as<std::string>();
            f.open = getOr<double>(kv.second, "open", 0.0);
            f.close = getOr<double>(kv.second, "close", 0.0);
            f.closetoday = getOr<double>(kv.second, "closetoday", 0.0);
            f.byvolume = getOr<bool>(kv.second, "byvolume", false);
            f.margin = getOr<double>(kv.second, "margin", 0.0);
            out.emplace_back(std::move(f));
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadActionPolicies(const std::string& filename, std::vector<ActionPolicyGroupConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& kv : root) {
            if (!kv.first.IsScalar() || !kv.second.IsMap()) continue;
            ActionPolicyGroupConfig gp;
            gp.group_name = kv.first.as<std::string>();
            const YAML::Node orders = kv.second["order"];
            if (orders && orders.IsSequence()) {
                for (const auto& o : orders) {
                    if (!o || !o.IsMap()) continue;
                    ActionRuleItemConfig r;
                    r.action = getOr<std::string>(o, "action", "");
                    r.limit = getOr<uint32_t>(o, "limit", 0);
                    r.limit_s = getOr<uint32_t>(o, "limit_s", 0);
                    r.limit_l = getOr<uint32_t>(o, "limit_l", 0);
                    r.pure = getOr<bool>(o, "pure", false);
                    gp.orders.emplace_back(std::move(r));
                }
            }
            const YAML::Node filters = kv.second["filters"];
            if (filters && filters.IsSequence()) {
                for (const auto& f : filters) {
                    if (f && f.IsScalar()) gp.filters.emplace_back(f.as<std::string>());
                }
            }
            out.emplace_back(std::move(gp));
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadFilterConfig(const std::string& filename, FilterConfig& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out = FilterConfig{};
        const YAML::Node sf = root["strategy_filters"];
        if (sf && sf.IsMap()) {
            for (const auto& kv : sf) {
                if (!kv.first.IsScalar() || !kv.second.IsMap()) continue;
                out.strategy_filters.push_back(
                    {kv.first.as<std::string>(), getOr<std::string>(kv.second, "action", ""),
                     getOr<double>(kv.second, "target", 0.0)});
            }
        }
        const YAML::Node cf = root["code_filters"];
        if (cf && cf.IsMap()) {
            for (const auto& kv : cf) {
                if (!kv.first.IsScalar() || !kv.second.IsMap()) continue;
                out.code_filters.push_back(
                    {kv.first.as<std::string>(), getOr<std::string>(kv.second, "action", ""),
                     getOr<double>(kv.second, "target", 0.0)});
            }
        }
        const YAML::Node ef = root["executer_filters"];
        if (ef && ef.IsMap()) {
            for (const auto& kv : ef) {
                if (!kv.first.IsScalar() || !kv.second.IsScalar()) continue;
                out.executer_filters[kv.first.as<std::string>()] = kv.second.as<bool>();
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool QtConfigLoader::loadAdjFactors(const std::string& filename, std::vector<AdjFactorContractConfig>& out) {
    if (!StdFile::exists(filename.c_str())) return false;
    try {
        YAML::Node root = YAML::LoadFile(filename);
        if (!root || !root.IsMap()) return false;
        out.clear();
        for (const auto& exKv : root) {
            if (!exKv.first.IsScalar() || !exKv.second.IsMap()) continue;
            std::string exchg = exKv.first.as<std::string>();
            for (const auto& codeKv : exKv.second) {
                if (!codeKv.first.IsScalar() || !codeKv.second.IsSequence()) continue;
                AdjFactorContractConfig c;
                c.exchg = exchg;
                c.code = codeKv.first.as<std::string>();
                for (const auto& item : codeKv.second) {
                    if (!item || !item.IsMap()) continue;
                    c.factors.push_back({getOr<uint32_t>(item, "date", 0), getOr<double>(item, "factor", 1.0)});
                }
                out.emplace_back(std::move(c));
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

NS_QT_END
