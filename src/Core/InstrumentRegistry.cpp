#include <fstream>
#include <sstream>

#include <yaml-cpp/yaml.h>

#include "Common/AsyncLogger.h"
#include "Core/Instrument.h"

#include <rapidjson/document.h>

namespace qt {

namespace {

std::string normalize_symbol(std::string_view raw) {
    // Accepts "SSE.510300", "CFFEX.IF2612", or legacy 3-part "SSE.ETF.510300" / "CFFEX.IF.IF2612"
    const std::size_t first = raw.find('.');
    if (first == std::string_view::npos) {
        return std::string(raw);
    }
    const std::size_t second = raw.find('.', first + 1);
    if (second == std::string_view::npos) {
        return std::string(raw);
    }
    std::string out;
    out.reserve(first + 1 + (raw.size() - second - 1));
    out.append(raw.substr(0, first));
    out.push_back('.');
    out.append(raw.substr(second + 1));
    return out;
}

}  // namespace

InstrumentId InstrumentRegistry::register_instrument(InstrumentMeta meta) {
    if (instruments_.size() >= kMaxInstruments) {
        QT_LOG_ERROR("CORE", "InstrumentRegistry capacity {} exceeded", kMaxInstruments);
        return kInvalidInstrumentId;
    }
    if (meta.symbol.empty() && meta.exch != Exchange::Unknown && !meta.code.empty()) {
        std::string sym = std::string(to_string(meta.exch)) + "." + meta.code.str();
        meta.symbol.assign(sym);
    }
    const std::string key = meta.symbol.str();
    // 已注册标的
    auto it = symbol_index_.find(key);
    if (it != symbol_index_.end()) {
        meta.id = it->second;
        instruments_[it->second] = meta;
        return it->second;
    }
    // 首次注册标的
    const InstrumentId id = static_cast<InstrumentId>(instruments_.size());
    meta.id = id;
    instruments_.push_back(meta);
    symbol_index_.emplace(key, id);
    return id;
}

InstrumentId InstrumentRegistry::find_by_symbol(std::string_view symbol) const noexcept {
    if (symbol.empty()) return kInvalidInstrumentId;
    const std::string norm = normalize_symbol(symbol);
    auto it = symbol_index_.find(norm);
    return it != symbol_index_.end() ? it->second : kInvalidInstrumentId;
}

InstrumentId InstrumentRegistry::find_by_exch_code(Exchange exch, std::string_view code) const noexcept {
    if (exch == Exchange::Unknown || code.empty()) return kInvalidInstrumentId;
    std::string key;
    key.reserve(8 + code.size());
    key.append(to_string(exch));
    key.push_back('.');
    key.append(code);
    auto it = symbol_index_.find(key);
    return it != symbol_index_.end() ? it->second : kInvalidInstrumentId;
}

bool InstrumentRegistry::load_from_yaml(const std::string& path) {
    try {
        YAML::Node root = YAML::LoadFile(path);
        const YAML::Node list = root["instruments"];
        if (!list || !list.IsSequence()) {
            QT_LOG_ERROR("CORE", "instruments.yaml missing 'instruments' sequence: {}", path);
            return false;
        }
        for (const auto& node : list) {
            InstrumentMeta m{};
            m.exch = exchange_from_string(node["exchg"].as<std::string>(""));
            m.asset_class = asset_class_from_string(node["asset_class"].as<std::string>(""));
            m.code.assign(node["code"].as<std::string>(""));
            m.product.assign(node["product"].as<std::string>(""));
            m.name.assign(node["name"].as<std::string>(""));
            m.price_tick = price_from_double(node["price_tick"].as<double>(0.01));
            m.pre_close = price_from_double(node["pre_close"].as<double>(0.0));
            m.pre_settle = price_from_double(node["pre_settle"].as<double>(0.0));
            m.upper_limit = price_from_double(node["upper_limit"].as<double>(0.0));
            m.lower_limit = price_from_double(node["lower_limit"].as<double>(0.0));
            m.lot_size = node["lot_size"].as<Qty>(m.is_future() ? 1 : 100);
            m.min_order_qty = node["min_order_qty"].as<Qty>(m.lot_size);
            m.max_limit_qty = node["max_limit_qty"].as<Qty>(m.is_future() ? 100 : 1000000);
            m.max_market_qty = node["max_market_qty"].as<Qty>(m.is_future() ? 50 : 100000);
            m.vol_scale = node["vol_scale"].as<int32_t>(1);
            m.is_t0 = node["is_t0"].as<bool>(m.is_future());
            m.distinguish_close_today = node["distinguish_close_today"].as<bool>(
                m.exch == Exchange::SHFE || m.exch == Exchange::INE || m.exch == Exchange::CFFEX);
            m.allow_short = node["allow_short"].as<bool>(m.is_future());
            m.open_fee_rate = rate_from_double(node["open_fee_rate"].as<double>(0.0));
            m.close_fee_rate = rate_from_double(node["close_fee_rate"].as<double>(0.0));
            m.close_today_fee_rate = rate_from_double(node["close_today_fee_rate"].as<double>(0.0));
            m.stamp_duty_rate = rate_from_double(node["stamp_duty_rate"].as<double>(0.0));
            m.margin_rate = rate_from_double(node["margin_rate"].as<double>(m.is_future() ? 0.12 : 1.0));
            register_instrument(m);
        }
        return true;
    } catch (const std::exception& ex) {
        QT_LOG_ERROR("CORE", "Failed loading instruments yaml {}: {}", path, ex.what());
        return false;
    }
}

bool InstrumentRegistry::load_from_json_pair(const std::string& commodities_path, const std::string& contracts_path) {
    auto load_json = [](const std::string& p, rapidjson::Document& doc) -> bool {
        std::ifstream ifs(p);
        if (!ifs.is_open()) return false;
        std::ostringstream oss;
        oss << ifs.rdbuf();
        doc.Parse(oss.str().c_str());
        return !doc.HasParseError() && doc.IsObject();
    };

    rapidjson::Document comm_doc, cont_doc;
    if (!load_json(commodities_path, comm_doc)) {
        QT_LOG_ERROR("CORE", "Failed to parse commodities json: {}", commodities_path);
        return false;
    }
    if (!load_json(contracts_path, cont_doc)) {
        QT_LOG_ERROR("CORE", "Failed to parse contracts json: {}", contracts_path);
        return false;
    }

    std::unordered_map<std::string, InstrumentMeta> prod_templates;
    for (auto eit = comm_doc.MemberBegin(); eit != comm_doc.MemberEnd(); ++eit) {
        const Exchange exch = exchange_from_string(eit->name.GetString());
        if (!eit->value.IsObject()) continue;
        for (auto pit = eit->value.MemberBegin(); pit != eit->value.MemberEnd(); ++pit) {
            if (!pit->value.IsObject()) continue;
            const auto& obj = pit->value;
            InstrumentMeta tmpl{};
            tmpl.exch = exch;
            tmpl.product.assign(pit->name.GetString());
            if (obj.HasMember("asset_class") && obj["asset_class"].IsString()) {
                tmpl.asset_class = asset_class_from_string(obj["asset_class"].GetString());
            } else {
                // Infer cleanly from exchange & product when legacy JSON omits asset_class
                if (exch == Exchange::CFFEX || exch == Exchange::SHFE || exch == Exchange::INE ||
                    exch == Exchange::DCE || exch == Exchange::CZCE) {
                    tmpl.asset_class = AssetClass::Future;
                } else if (tmpl.product == "ETF") {
                    tmpl.asset_class = AssetClass::ETF;
                } else {
                    tmpl.asset_class = AssetClass::Stock;
                }
            }
            tmpl.price_tick = price_from_double(obj.HasMember("pricetick") ? obj["pricetick"].GetDouble() : 0.01);
            tmpl.vol_scale = obj.HasMember("volscale") ? obj["volscale"].GetInt() : 1;
            tmpl.lot_size = obj.HasMember("lotstick") ? obj["lotstick"].GetInt64() : (tmpl.is_future() ? 1 : 100);
            tmpl.min_order_qty = obj.HasMember("minlots") ? obj["minlots"].GetInt64() : tmpl.lot_size;
            tmpl.is_t0 = obj.HasMember("is_t0") ? obj["is_t0"].GetBool() : tmpl.is_future();
            tmpl.allow_short = obj.HasMember("allow_short") ? obj["allow_short"].GetBool() : tmpl.is_future();
            tmpl.distinguish_close_today =
                obj.HasMember("distinguish_close_today")
                    ? obj["distinguish_close_today"].GetBool()
                    : (exch == Exchange::SHFE || exch == Exchange::INE || exch == Exchange::CFFEX);
            tmpl.open_fee_rate =
                rate_from_double(obj.HasMember("open_fee_rate") ? obj["open_fee_rate"].GetDouble()
                                                                : (tmpl.is_future() ? 0.000023 : 0.0001));
            tmpl.close_fee_rate = rate_from_double(obj.HasMember("close_fee_rate")
                                                       ? obj["close_fee_rate"].GetDouble()
                                                       : tmpl.open_fee_rate / static_cast<double>(kRateScale));
            tmpl.close_today_fee_rate = rate_from_double(
                obj.HasMember("close_today_fee_rate")
                    ? obj["close_today_fee_rate"].GetDouble()
                    : (exch == Exchange::CFFEX && tmpl.product != "T" && tmpl.product != "TF" ? 0.00023 : 0.0));
            tmpl.stamp_duty_rate =
                rate_from_double(obj.HasMember("stamp_duty_rate") ? obj["stamp_duty_rate"].GetDouble()
                                                                  : (tmpl.is_stock() ? 0.0005 : 0.0));
            tmpl.margin_rate = rate_from_double(obj.HasMember("margin_rate") ? obj["margin_rate"].GetDouble()
                                                                             : (tmpl.is_future() ? 0.12 : 1.0));

            prod_templates[std::string(to_string(exch)) + "." + tmpl.product.str()] = tmpl;
        }
    }

    for (auto eit = cont_doc.MemberBegin(); eit != cont_doc.MemberEnd(); ++eit) {
        const Exchange exch = exchange_from_string(eit->name.GetString());
        if (!eit->value.IsObject()) continue;
        for (auto cit = eit->value.MemberBegin(); cit != eit->value.MemberEnd(); ++cit) {
            if (!cit->value.IsObject()) continue;
            const auto& obj = cit->value;
            const std::string prod = obj.HasMember("product") ? obj["product"].GetString() : "";
            const std::string tkey = std::string(to_string(exch)) + "." + prod;
            auto tit = prod_templates.find(tkey);
            if (tit == prod_templates.end()) continue;

            InstrumentMeta m = tit->second;
            m.code.assign(obj.HasMember("code") ? obj["code"].GetString() : cit->name.GetString());
            if (obj.HasMember("name") && obj["name"].IsString()) {
                m.name.assign(obj["name"].GetString());
            }
            if (obj.HasMember("maxlimitqty")) m.max_limit_qty = obj["maxlimitqty"].GetInt64();
            if (obj.HasMember("maxmarketqty")) m.max_market_qty = obj["maxmarketqty"].GetInt64();
            if (obj.HasMember("minlimitqty")) m.min_order_qty = obj["minlimitqty"].GetInt64();
            if (obj.HasMember("is_t0")) m.is_t0 = obj["is_t0"].GetBool();
            if (obj.HasMember("upper_limit")) m.upper_limit = price_from_double(obj["upper_limit"].GetDouble());
            if (obj.HasMember("lower_limit")) m.lower_limit = price_from_double(obj["lower_limit"].GetDouble());
            register_instrument(m);
        }
    }
    return !instruments_.empty();
}

}  // namespace qt
