#pragma once

// Pure C++17 RootNet UAPI Spot Trading Protocol Helpers (RootNetTradeInterface_V2.0).
// Decoupled from libRNUAPI.so binary so every field mapping, status translation, and parser
// can be unit-tested deterministically without a live UGW server.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <string_view>

#include <fmt/format.h>

#include "Common/Clock.h"
#include "Common/Macros.h"
#include "Core/Instrument.h"
#include "Core/Order.h"
#include "Core/Types.h"

namespace qt {
namespace rootnet {

// RootNet Spot Business Function Codes (RootNetTradeInterface_V2.0.xlsx)
inline constexpr const char* kFuncOptLogin       = "00000000";  // 柜员登录
inline constexpr const char* kFuncCustLoginRegs  = "00100211";  // 客户身份验证，返回全部股东
inline constexpr const char* kFuncAcctLogin      = "00100214";  // 客户身份验证，返回资金帐号
inline constexpr const char* kFuncNormalOrder    = "00100030";  // 普通买卖委托 / ETF申赎
inline constexpr const char* kFuncCancelOrder    = "00100070";  // 撤单委托（外围使用，含批量撤单）
inline constexpr const char* kFuncQueryPosition  = "00300021";  // 股份查询（高效交易查询）
inline constexpr const char* kFuncQueryOrder     = "00800010";  // 当日委托查询
inline constexpr const char* kFuncQueryTrade     = "00800030";  // 当日成交查询
inline constexpr const char* kFuncQueryAccount   = "00800140";  // 资金查询
inline constexpr const char* kFuncSubTradePush   = "Q0800030";  // 成交/委托回报推送

// RootNet configuration (parsed from YAML trade_gateways item)
struct RootNetConfig {
    std::string host;                              // e.g. "172.20.1.74:9900|172.20.1.73:9900"
    std::string opt_id;                            // 柜员代码
    std::string opt_pwd;                           // 柜员密码（明文，UAPI自动加密）
    std::string opt_mode{"A0"};                    // 委托方式（如 W5 / A0）
    std::string branch_id;                         // 营业部代码（可选）
    std::string acct_id;                           // 资金账号
    std::string trade_pwd;                         // 资金账户交易密码（明文）
    std::string sh_reg_id;                         // 沪A股东代码（可留空，登录后通过00100211自动获取）
    std::string sz_reg_id;                         // 深A股东代码（可留空，登录后通过00100211自动获取）
    std::string currency_id{"00"};                 // 00 = 人民币
    std::string terminal_info;                     // 符合证保发[2020]9号的终端留痕信息
    std::string permit_mac;                        // 登录MAC地址（可选）
    std::string client_id_prefix{"QT"};            // 策略/客户端标识前缀，用于ClientId关联local_id
    std::string sender_sub_id{"QT_UAPI"};          // 成交订阅唯一标识
    std::string router_id{"UAPI"};                 // 来源ID
    std::string client_number;                     // UGW管控number（可选）
    std::string log_path{"./logs/rootnet/"};       // UAPI日志路径（英文路径）
    std::string dll_path{"./plugins/rootnet/"};    // libTerminalInfoAPI.so所在目录（英文路径）
    std::string sz_market_price_strategy{"ZT"};    // 深圳市价买冻结价格策略: S1..S5 / ZT
    bool        ignore_stk_pool{false};            // 是否送 ignorestkpool="Y"
    bool        async_order{true};                 // true: ExchangeMessage(pkg,false); false: sync on worker
    bool        async_cancel_action{true};         // 撤单是否带 actionType="asynchronous"
    bool        perf_log{false};                   // UAPI性能日志开关
    bool        auto_reconnect{true};              // 断线自动重连开关
    int         log_level{3};                      // 1-Debug, 2-Info, 3-Warn, 4-Error
    int         log_language{1};                   // 1-中文, 2-英文, 3-中英文
    int         query_timeout_ms{5000};            // QUERYTIMEOUT (ms)
    int         reconnect_interval_ms{3000};       // 断线重连间隔 (ms)
    int         worker_core{-1};                   // 网关独立工作线程绑核 (-1 不绑)
};

// Case-insensitive lookup in RootNet RspMessage row (avoids UAPIGeneralMethods::getStringValue deep map copy).
inline std::string find_field_ci(const std::map<std::string, std::string>& row, std::string_view key) {
    auto it = row.find(std::string(key));
    if (it != row.end()) return it->second;

    for (const auto& kv : row) {
        if (kv.first.size() != key.size()) continue;
        bool eq = true;
        for (std::size_t i = 0; i < key.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(kv.first[i])) !=
                std::tolower(static_cast<unsigned char>(key[i]))) {
                eq = false;
                break;
            }
        }
        if (eq) return kv.second;
    }
    return "";
}

inline int64_t parse_i64(const std::string& s, int64_t def = 0) noexcept {
    if (s.empty()) return def;
    char* end = nullptr;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    return (end && end != s.c_str()) ? static_cast<int64_t>(v) : def;
}

inline double parse_double(const std::string& s, double def = 0.0) noexcept {
    if (s.empty()) return def;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    return (end && end != s.c_str()) ? v : def;
}

// Convert QuantTrader Exchange <-> RootNet exchId string ("0"=沪A, "1"=深A)
inline const char* exchange_to_rn_exchid(Exchange ex) noexcept {
    switch (ex) {
        case Exchange::SSE:  return "0";
        case Exchange::SZSE: return "1";
        default:             return "";
    }
}

inline Exchange rn_exchid_to_exchange(std::string_view exch_id) noexcept {
    if (exch_id == "0") return Exchange::SSE;
    if (exch_id == "1") return Exchange::SZSE;
    return Exchange::Unknown;
}

// Map QuantTrader OrderRequest -> RootNet 00100030 orderType & price policy.
struct SpotOrderMapping {
    const char* rn_order_type{""};
    bool        is_market{false};
    bool        need_sz_price_strategy{false};
    bool        force_zero_price{false};
};

inline SpotOrderMapping map_spot_order_type(Exchange exch,
                                            Side side,
                                            OrderType ot,
                                            TimeInForce tif,
                                            BusinessType biz) noexcept {
    SpotOrderMapping m{};
    const bool buy = (side == Side::Buy);

    if (biz == BusinessType::EtfCreateRedeem) {
        m.rn_order_type = buy ? "KB" : "KS";
        return m;
    }

    if (ot == OrderType::Limit) {
        if (tif == TimeInForce::GFD) {
            m.rn_order_type = buy ? "B" : "S";
            return m;
        }
        // Limit + FAK/FOK fallback to exchange-supported immediate market types
        if (exch == Exchange::SZSE) {
            m.rn_order_type = (tif == TimeInForce::FOK) ? (buy ? "WB" : "WS") : (buy ? "2B" : "2S");
            m.is_market = true;
            m.need_sz_price_strategy = buy;
            m.force_zero_price = !buy;
            return m;
        }
        // SSE: VB/VS (最优五档剩撤)
        m.rn_order_type = buy ? "VB" : "VS";
        m.is_market = true;
        return m;
    }

    m.is_market = true;
    if (exch == Exchange::SZSE) {
        m.need_sz_price_strategy = buy;
        m.force_zero_price = !buy;
        switch (ot) {
            case OrderType::Best5Cancel: m.rn_order_type = buy ? "VB" : "VS"; break;
            case OrderType::Best5Limit:  m.rn_order_type = buy ? "WB" : "WS"; break;
            case OrderType::BestOwn:     m.rn_order_type = buy ? "XB" : "XS"; break;
            case OrderType::BestOpp:     m.rn_order_type = buy ? "YB" : "YS"; break;
            case OrderType::Market:
            default:
                m.rn_order_type = (tif == TimeInForce::FOK) ? (buy ? "WB" : "WS") : (buy ? "2B" : "2S");
                break;
        }
    } else {
        // SSE: registration regime requires protection limit price in orderPrice
        switch (ot) {
            case OrderType::Best5Limit:  m.rn_order_type = buy ? "WB" : "WS"; break;
            case OrderType::BestOwn:     m.rn_order_type = buy ? "XB" : "XS"; break;
            case OrderType::BestOpp:     m.rn_order_type = buy ? "YB" : "YS"; break;
            case OrderType::Best5Cancel:
            case OrderType::Market:
            default:                     m.rn_order_type = buy ? "VB" : "VS"; break;
        }
    }
    return m;
}

// Convert RootNet string contractNum / knockCode to stable non-zero uint64_t ID.
inline uint64_t string_id_to_u64(std::string_view s) noexcept {
    if (s.empty()) return 0;
    bool all_digits = true;
    uint64_t num = 0;
    for (char c : s) {
        if (c < '0' || c > '9') {
            all_digits = false;
            break;
        }
        num = num * 10ULL + static_cast<uint64_t>(c - '0');
    }
    if (all_digits && num != 0) return num;

    // FNV-1a 64-bit hash fallback for alphanumeric IDs
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h != 0 ? h : 1ULL;
}

// Encode/decode local_id into RootNet ClientId field: "<prefix>_<local_id>"
inline std::string make_client_order_tag(std::string_view prefix, OrderId local_id) {
    return fmt::format("{}_{}", prefix.empty() ? std::string_view("QT") : prefix, local_id);
}

inline OrderId parse_local_id_from_tag(std::string_view prefix, std::string_view tag) noexcept {
    const std::string_view p = prefix.empty() ? std::string_view("QT") : prefix;
    if (tag.size() <= p.size() + 1) return kInvalidOrderId;
    if (tag.substr(0, p.size()) != p || tag[p.size()] != '_') return kInvalidOrderId;
    const std::string_view num_sv = tag.substr(p.size() + 1);
    uint64_t val = 0;
    for (char c : num_sv) {
        if (c < '0' || c > '9') return kInvalidOrderId;
        val = val * 10ULL + static_cast<uint64_t>(c - '0');
    }
    return static_cast<OrderId>(val);
}

// Map RootNet 00800010 statusId ("00".."10") to QuantTrader OrderStatus.
inline OrderStatus map_rn_status_id(std::string_view status_id) noexcept {
    if (status_id == "00") return OrderStatus::PendingNew;       // 待报
    if (status_id == "01") return OrderStatus::New;              // 已报
    if (status_id == "02") return OrderStatus::Filled;           // 成交
    if (status_id == "03") return OrderStatus::Rejected;         // 废单
    if (status_id == "04") return OrderStatus::PendingCancel;    // 待撤
    if (status_id == "05") return OrderStatus::Canceled;         // 已撤
    if (status_id == "06") return OrderStatus::PartiallyFilled;  // 部分成交
    if (status_id == "07") return OrderStatus::Canceled;         // 部分撤单
    if (status_id == "08") return OrderStatus::PendingCancel;    // 部分待撤
    return OrderStatus::New;
}

// Format Price (kPriceScale = 10000) to decimal string cleanly (e.g. 41530 -> "4.1530" / "4.153").
inline std::string format_price_str(Price px, Exchange exch, AssetClass asset) {
    if (px <= 0) return "0";
    const int decimals = (asset == AssetClass::ETF) ? 3 : 2;
    (void)exch;
    return fmt::format("{:.{}f}", price_to_double(px), decimals);
}

// Build RootNet 00100030 request fields map (mark = 1).
inline std::map<std::string, std::string> build_new_order_fields(const RootNetConfig& cfg,
                                                                 const OrderRequest& req,
                                                                 const InstrumentMeta& meta,
                                                                 const std::string& reg_id) {
    std::map<std::string, std::string> f;
    f["optId"] = cfg.opt_id;
    f["optPwd"] = cfg.opt_pwd;
    f["optMode"] = cfg.opt_mode;
    if (!cfg.branch_id.empty()) f["branchId"] = cfg.branch_id;
    f["acctId"] = cfg.acct_id;
    if (!reg_id.empty()) f["regId"] = reg_id;
    f["tradePwd"] = cfg.trade_pwd;
    f["exchId"] = exchange_to_rn_exchid(meta.exch);
    f["stkId"] = meta.code.str();
    f["orderQty"] = std::to_string(req.qty);
    f["ClientId"] = make_client_order_tag(cfg.client_id_prefix, req.local_id);
    f["isSolicited"] = "N";
    if (cfg.ignore_stk_pool) f["ignorestkpool"] = "Y";
    if (!cfg.terminal_info.empty()) f["terminalInfo"] = cfg.terminal_info;
    if (!cfg.permit_mac.empty()) f["permitMac"] = cfg.permit_mac;

    const SpotOrderMapping m = map_spot_order_type(meta.exch, req.side, req.order_type, req.tif, req.biz_type);
    f["orderType"] = m.rn_order_type;
    if (m.force_zero_price) {
        f["orderPrice"] = "0";
    } else {
        f["orderPrice"] = format_price_str(req.price, meta.exch, meta.asset_class);
    }
    if (m.need_sz_price_strategy && !cfg.sz_market_price_strategy.empty()) {
        f["pricestrategy"] = cfg.sz_market_price_strategy;
    }
    return f;
}

// Build RootNet 00100070 single-order cancel fields map (mark = 1).
inline std::map<std::string, std::string> build_cancel_order_fields(const RootNetConfig& cfg,
                                                                    Exchange exch,
                                                                    const std::string& contract_num) {
    std::map<std::string, std::string> f;
    f["optId"] = cfg.opt_id;
    f["optPwd"] = cfg.opt_pwd;
    f["optMode"] = cfg.opt_mode;
    f["acctId"] = cfg.acct_id;
    f["exchId"] = exchange_to_rn_exchid(exch);
    f["tradePwd"] = cfg.trade_pwd;
    f["contractNum"] = contract_num;
    if (cfg.async_cancel_action) f["actionType"] = "asynchronous";
    if (!cfg.terminal_info.empty()) f["terminalInfo"] = cfg.terminal_info;
    if (!cfg.permit_mac.empty()) f["permitMac"] = cfg.permit_mac;
    return f;
}

// Build RootNet 00100070 batch cancel-all fields map (stkWithdrawFlag = "1").
inline std::map<std::string, std::string> build_cancel_all_fields(const RootNetConfig& cfg,
                                                                  const InstrumentMeta* meta) {
    std::map<std::string, std::string> f;
    f["optId"] = cfg.opt_id;
    f["optPwd"] = cfg.opt_pwd;
    f["optMode"] = cfg.opt_mode;
    f["acctId"] = cfg.acct_id;
    f["tradePwd"] = cfg.trade_pwd;
    f["stkWithdrawFlag"] = "1";
    if (meta) {
        f["exchId"] = exchange_to_rn_exchid(meta->exch);
        f["stkId"] = meta->code.str();
    }
    if (cfg.async_cancel_action) f["actionType"] = "asynchronous";
    if (!cfg.terminal_info.empty()) f["terminalInfo"] = cfg.terminal_info;
    if (!cfg.permit_mac.empty()) f["permitMac"] = cfg.permit_mac;
    return f;
}

// Parse one Q0800030 push record into an ExecEvent (returns false if unrecognized/irrelevant).
inline bool parse_trade_push_row(const std::map<std::string, std::string>& row,
                                 GatewayId gateway_id,
                                 OrderId local_id,
                                 const InstrumentRegistry* registry,
                                 uint64_t recv_tsc,
                                 ExecEvent& out_ev,
                                 std::string* out_contract_num = nullptr,
                                 std::string* out_knock_code = nullptr) noexcept {
    const std::string contract_num = find_field_ci(row, "contractNum");
    if (out_contract_num) *out_contract_num = contract_num;
    const uint64_t gw_oid = string_id_to_u64(contract_num);

    const std::string exch_str = find_field_ci(row, "exchId");
    const std::string stk_id = find_field_ci(row, "stkId");
    const Exchange exch = rn_exchid_to_exchange(exch_str);
    const InstrumentId inst_id = (registry && exch != Exchange::Unknown && !stk_id.empty())
                                     ? registry->find_by_exch_code(exch, stk_id)
                                     : kInvalidInstrumentId;

    // returnflag: 0=委托确认成功, 1=委托确认非法, 2=成交, 3=交易所撤单成功, 4=内部撤单成功, 5=交易所撤单非法
    std::string rf_str = find_field_ci(row, "returnflag");
    if (rf_str.empty()) rf_str = find_field_ci(row, "returnType");
    if (rf_str.empty()) return false;
    const int rf = static_cast<int>(parse_i64(rf_str, -1));

    out_ev = ExecEvent{};
    out_ev.gateway_id = gateway_id;
    out_ev.recv_tsc = recv_tsc;

    if (rf == 0) {
        out_ev.type = ExecEventType::OrderAck;
        out_ev.order.local_id = local_id;
        out_ev.order.gateway_order_id = gw_oid;
        out_ev.order.inst_id = inst_id;
        out_ev.order.status = OrderStatus::New;
        return true;
    }
    if (rf == 1) {
        out_ev.type = ExecEventType::OrderReject;
        out_ev.order.local_id = local_id;
        out_ev.order.gateway_order_id = gw_oid;
        out_ev.order.inst_id = inst_id;
        out_ev.order.status = OrderStatus::Rejected;
        out_ev.order.reason = RejectReason::ExchangeRejected;
        const std::string err = find_field_ci(row, "exchErrorCode") + ":" + find_field_ci(row, "memo");
        copy_cstr(out_ev.order.msg, err);
        return true;
    }
    if (rf == 2) {
        const Qty knock_qty = parse_i64(find_field_ci(row, "knockQty"), 0);
        if (knock_qty <= 0) return false;
        const std::string knock_code = find_field_ci(row, "knockCode");
        if (out_knock_code) *out_knock_code = knock_code;

        out_ev.type = ExecEventType::Trade;
        out_ev.trade.trade_id = knock_code.empty() ? string_id_to_u64(find_field_ci(row, "serialnum"))
                                                   : string_id_to_u64(knock_code);
        out_ev.trade.local_id = local_id;
        out_ev.trade.gateway_order_id = gw_oid;
        out_ev.trade.inst_id = inst_id;
        out_ev.trade.gateway_id = gateway_id;
        const std::string ot = find_field_ci(row, "orderType");
        out_ev.trade.side = (!ot.empty() && (ot.back() == 'S' || ot.back() == 's')) ? Side::Sell : Side::Buy;
        out_ev.trade.offset = Offset::None;
        out_ev.trade.price = price_from_double(parse_double(find_field_ci(row, "knockPrice"), 0.0));
        out_ev.trade.qty = knock_qty;
        out_ev.trade.fee = money_from_double(parse_double(find_field_ci(row, "commision"), 0.0));
        out_ev.trade.stamp_duty = 0;  // TradingEngine calculates if 0
        out_ev.trade.exch_time_ns = wall_now_ns();
        out_ev.trade.recv_tsc = recv_tsc;
        return true;
    }
    if (rf == 3 || rf == 4) {
        out_ev.type = ExecEventType::OrderStatus;
        out_ev.order.local_id = local_id;
        out_ev.order.gateway_order_id = gw_oid;
        out_ev.order.inst_id = inst_id;
        out_ev.order.status = OrderStatus::Canceled;
        out_ev.order.canceled_qty = parse_i64(find_field_ci(row, "totalwithdrawqty"), 0);
        return true;
    }
    if (rf == 5) {
        out_ev.type = ExecEventType::CancelReject;
        out_ev.order.local_id = local_id;
        out_ev.order.gateway_order_id = gw_oid;
        out_ev.order.inst_id = inst_id;
        out_ev.order.reason = RejectReason::ExchangeRejected;
        const std::string err = find_field_ci(row, "exchErrorCode") + ":" + find_field_ci(row, "memo");
        copy_cstr(out_ev.order.msg, err);
        return true;
    }
    return false;
}

// Parse one 00800140 account query row into ExecEventType::AccountSync.
inline bool parse_account_row(const std::map<std::string, std::string>& row,
                              GatewayId gateway_id,
                              uint64_t recv_tsc,
                              ExecEvent& out_ev) noexcept {
    const std::string usable_s = find_field_ci(row, "usableAmt");
    if (usable_s.empty()) return false;
    const double usable = parse_double(usable_s, 0.0);
    const double total_amt = parse_double(find_field_ci(row, "accttotalamt"), 0.0);
    const double cur_amt = parse_double(find_field_ci(row, "currentAmt"), 0.0);
    const double stk_val = parse_double(find_field_ci(row, "stkvalue"), 0.0);
    const double frozen = parse_double(find_field_ci(row, "tradeFrozenAmt"), 0.0);

    out_ev = ExecEvent{};
    out_ev.type = ExecEventType::AccountSync;
    out_ev.gateway_id = gateway_id;
    out_ev.recv_tsc = recv_tsc;
    out_ev.account.available_cash = money_from_double(usable);
    out_ev.account.total_equity = money_from_double(total_amt > 0.0 ? total_amt : (cur_amt + stk_val));
    out_ev.account.margin_used = money_from_double(frozen);
    return true;
}

// Parse one 00300021 position query row into ExecEventType::PositionSync.
inline bool parse_position_row(const std::map<std::string, std::string>& row,
                               GatewayId gateway_id,
                               const InstrumentRegistry* registry,
                               uint64_t recv_tsc,
                               ExecEvent& out_ev) noexcept {
    if (!registry) return false;
    const Exchange exch = rn_exchid_to_exchange(find_field_ci(row, "exchId"));
    const std::string stk_id = find_field_ci(row, "stkId");
    const InstrumentId inst_id = registry->find_by_exch_code(exch, stk_id);
    if (inst_id == kInvalidInstrumentId) return false;
    const InstrumentMeta* meta = registry->get(inst_id);
    if (!meta) return false;

    const Qty prev_qty = parse_i64(find_field_ci(row, "previousQty"), 0);
    const Qty cur_qty = parse_i64(find_field_ci(row, "currentQty"), prev_qty);
    const Qty usable_qty = parse_i64(find_field_ci(row, "usableQty"), prev_qty);
    const double prev_cost = parse_double(find_field_ci(row, "previousCost"), 0.0);

    // For T+1 stocks/ETFs, broker usableQty reflects exact sellable yesterday qty;
    // remaining (cur_qty - usable_qty) is today's bought qty.
    Qty long_pre = prev_qty;
    Qty long_today = 0;
    if (!meta->is_t0) {
        long_pre = std::min(cur_qty, std::max<Qty>(0, usable_qty));
        long_today = std::max<Qty>(0, cur_qty - long_pre);
    } else {
        long_pre = std::min(cur_qty, std::max<Qty>(0, prev_qty));
        long_today = std::max<Qty>(0, cur_qty - long_pre);
    }

    Price avg_px = 0;
    if (cur_qty > 0 && prev_cost > 0.0 && meta->vol_scale > 0) {
        avg_px = price_from_double(prev_cost / (static_cast<double>(cur_qty) * meta->vol_scale));
    }

    out_ev = ExecEvent{};
    out_ev.type = ExecEventType::PositionSync;
    out_ev.gateway_id = gateway_id;
    out_ev.recv_tsc = recv_tsc;
    out_ev.position.inst_id = inst_id;
    out_ev.position.long_pre = long_pre;
    out_ev.position.long_today = long_today;
    out_ev.position.short_pre = 0;
    out_ev.position.short_today = 0;
    out_ev.position.long_avg_px = avg_px;
    out_ev.position.short_avg_px = 0;
    return true;
}

}  // namespace rootnet
}  // namespace qt
