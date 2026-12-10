#include "Core/Config.h"

#include <cstdlib>
#include <sstream>

#include <yaml-cpp/yaml.h>

namespace qt {

namespace {

LogLevel parse_log_level(const std::string& s) {
    if (s == "debug" || s == "DEBUG") return LogLevel::Debug;
    if (s == "info"  || s == "INFO")  return LogLevel::Info;
    if (s == "warn"  || s == "WARN")  return LogLevel::Warn;
    if (s == "error" || s == "ERROR") return LogLevel::Error;
    if (s == "off"   || s == "OFF")   return LogLevel::Off;
    return LogLevel::Info;
}

std::string dump_yaml_node(const YAML::Node& node) {
    YAML::Emitter em;
    em << node;
    return std::string(em.c_str());
}

}  // namespace

std::string StrategyConfig::get_str(const std::string& key, const std::string& def) const {
    auto it = params.find(key);
    return it != params.end() ? it->second : def;
}

int64_t StrategyConfig::get_i64(const std::string& key, int64_t def) const {
    auto it = params.find(key);
    if (it == params.end() || it->second.empty()) return def;
    try {
        return std::stoll(it->second);
    } catch (...) {
        return def;
    }
}

double StrategyConfig::get_double(const std::string& key, double def) const {
    auto it = params.find(key);
    if (it == params.end() || it->second.empty()) return def;
    try {
        return std::stod(it->second);
    } catch (...) {
        return def;
    }
}

bool StrategyConfig::get_bool(const std::string& key, bool def) const {
    auto it = params.find(key);
    if (it == params.end()) return def;
    const auto& v = it->second;
    if (v == "true" || v == "True" || v == "TRUE" || v == "1" || v == "yes") return true;
    if (v == "false" || v == "False" || v == "FALSE" || v == "0" || v == "no") return false;
    return def;
}

bool load_app_config(const std::string& yaml_path, AppConfig& out) {
    try {
        YAML::Node root = YAML::LoadFile(yaml_path);
        if (!root || !root.IsMap()) return false;

        if (const auto& base = root["basefiles"]; base && base.IsMap()) {
            out.commodities_file = base["commodity"].as<std::string>("");
            out.contracts_file = base["contract"].as<std::string>("");
            out.instruments_file = base["instruments"].as<std::string>("");
        }

        if (const auto& lg = root["log"]; lg && lg.IsMap()) {
            out.log.file_path = lg["file"].as<std::string>(out.log.file_path);
            out.log.level = parse_log_level(lg["level"].as<std::string>("info"));
            out.log.to_console = lg["console"].as<bool>(out.log.to_console);
            out.log.pin_core = lg["pin_core"].as<int>(out.log.pin_core);
        }

        if (const auto& eng = root["engine"]; eng && eng.IsMap()) {
            out.engine.core_id = eng["core_id"].as<int>(out.engine.core_id);
            out.engine.busy_spin = eng["busy_spin"].as<bool>(out.engine.busy_spin);
            out.engine.realtime_prio = eng["realtime_prio"].as<bool>(out.engine.realtime_prio);
            out.engine.lock_memory = eng["lock_memory"].as<bool>(out.engine.lock_memory);
            out.engine.enable_l2_book = eng["enable_l2_book"].as<bool>(out.engine.enable_l2_book);
            out.engine.telemetry_interval_sec = eng["telemetry_interval_sec"].as<int>(out.engine.telemetry_interval_sec);
        }

        if (const auto& rk = root["risk"]; rk && rk.IsMap()) {
            out.risk.enabled = rk["enabled"].as<bool>(out.risk.enabled);
            out.risk.enable_stp = rk["enable_stp"].as<bool>(out.risk.enable_stp);
            out.risk.enable_price_collar = rk["enable_price_collar"].as<bool>(out.risk.enable_price_collar);
            out.risk.price_collar_bps = rk["price_collar_bps"].as<int>(out.risk.price_collar_bps);
            out.risk.price_collar_min_ticks = rk["price_collar_min_ticks"].as<int>(out.risk.price_collar_min_ticks);
            out.risk.enforce_lot_size = rk["enforce_lot_size"].as<bool>(out.risk.enforce_lot_size);
            out.risk.enforce_trading_phase = rk["enforce_trading_phase"].as<bool>(out.risk.enforce_trading_phase);
            out.risk.max_order_qty = rk["max_order_qty"].as<Qty>(out.risk.max_order_qty);
            if (rk["max_order_notional"]) {
                out.risk.max_order_notional = money_from_double(rk["max_order_notional"].as<double>());
            }
            out.risk.max_net_position = rk["max_net_position"].as<Qty>(out.risk.max_net_position);
            out.risk.max_orders_per_sec = rk["max_orders_per_sec"].as<int>(out.risk.max_orders_per_sec);
            out.risk.max_cancels_per_sec = rk["max_cancels_per_sec"].as<int>(out.risk.max_cancels_per_sec);
            out.risk.max_cancels_per_day = rk["max_cancels_per_day"].as<int>(out.risk.max_cancels_per_day);
            out.risk.max_cancel_ratio_pct = rk["max_cancel_ratio_pct"].as<int>(out.risk.max_cancel_ratio_pct);
            out.risk.cancel_ratio_min_orders = rk["cancel_ratio_min_orders"].as<int>(out.risk.cancel_ratio_min_orders);
            if (rk["max_daily_loss"]) {
                out.risk.max_daily_loss = money_from_double(rk["max_daily_loss"].as<double>());
            }
        }

        if (const auto& mgs = root["market_gateways"]; mgs && mgs.IsSequence()) {
            for (const auto& item : mgs) {
                PluginGatewayConfig cfg;
                cfg.id = item["id"].as<std::string>("");
                cfg.plugin_path = item["plugin"].as<std::string>("");
                cfg.active = item["active"].as<bool>(true);
                cfg.raw_yaml = dump_yaml_node(item);
                out.market_gateways.push_back(std::move(cfg));
            }
        }

        if (const auto& tgs = root["trade_gateways"]; tgs && tgs.IsSequence()) {
            for (const auto& item : tgs) {
                PluginGatewayConfig cfg;
                cfg.id = item["id"].as<std::string>("");
                cfg.plugin_path = item["plugin"].as<std::string>("");
                cfg.active = item["active"].as<bool>(true);
                if (const auto& exs = item["exchanges"]; exs && exs.IsSequence()) {
                    for (const auto& e : exs) {
                        cfg.exchanges.push_back(e.as<std::string>());
                    }
                }
                cfg.raw_yaml = dump_yaml_node(item);
                out.trade_gateways.push_back(std::move(cfg));
            }
        }

        if (const auto& stras = root["strategies"]; stras && stras.IsSequence()) {
            for (const auto& item : stras) {
                StrategyConfig sc;
                sc.id = item["id"].as<std::string>("");
                sc.type = item["type"].as<std::string>("");
                sc.active = item["active"].as<bool>(true);
                if (const auto& pm = item["params"]; pm && pm.IsMap()) {
                    for (auto it = pm.begin(); it != pm.end(); ++it) {
                        sc.params[it->first.as<std::string>()] = it->second.as<std::string>();
                    }
                }
                out.strategies.push_back(std::move(sc));
            }
        }

        return true;
    } catch (const std::exception& ex) {
        QT_LOG_ERROR("CFG", "Failed to load config {}: {}", yaml_path, ex.what());
        return false;
    }
}

}  // namespace qt
