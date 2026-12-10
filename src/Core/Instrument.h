#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Common/FixedString.h"
#include "Core/Types.h"

namespace qt {

// Read-only instrument metadata populated at startup and indexed O(1) by InstrumentId.
struct InstrumentMeta {
    InstrumentId id{kInvalidInstrumentId};
    Exchange     exch{Exchange::Unknown};
    AssetClass   asset_class{AssetClass::Unknown};
    GatewayId    default_gateway_id{kInvalidGatewayId};

    FixedString<16> code;     // Raw exchange code, e.g. "510300", "IF2612"
    FixedString<16> product;  // Product class, e.g. "ETF", "STK", "IF", "T"
    FixedString<32> symbol;   // Canonical symbol: "<EXCHG>.<CODE>", e.g. "SSE.510300", "CFFEX.IF2612"
    FixedString<48> name;

    Price   price_tick{100};         // 0.01 CNY default
    Price   pre_close{0};
    Price   pre_settle{0};
    Price   upper_limit{0};          // 0 = disabled
    Price   lower_limit{0};          // 0 = disabled

    Qty     lot_size{100};           // Order lot increment (100 for A-share/ETF, 1 for futures)
    Qty     min_order_qty{100};
    Qty     max_limit_qty{1000000};
    Qty     max_market_qty{100000};

    int32_t vol_scale{1};            // Contract multiplier (1 for stock/ETF, 300 for IF/IH, 200 for IC/IM, 10000 for T/TF)
    bool    is_t0{false};            // true for futures & T+0 ETFs; false for T+1 A-shares/ETFs
    bool    distinguish_close_today{false};  // true for SHFE/INE/CFFEX
    bool    allow_short{false};      // true for futures

    // Rates scaled by kRateScale (1,000,000)
    Rate    open_fee_rate{0};        // e.g. 23 -> 0.000023
    Rate    close_fee_rate{0};
    Rate    close_today_fee_rate{0}; // e.g. 230 -> 0.00023 (CFFEX 10x close-today)
    Rate    stamp_duty_rate{0};      // A-share sell-only stamp duty (e.g. 500 -> 0.0005, 0 for ETF/futures)
    Rate    margin_rate{kRateScale}; // 1,000,000 = 100% cash; 120,000 = 12% futures margin

    inline bool is_stock() const noexcept  { return asset_class == AssetClass::Stock; }
    inline bool is_etf() const noexcept    { return asset_class == AssetClass::ETF; }
    inline bool is_future() const noexcept { return asset_class == AssetClass::Future; }
};

class InstrumentRegistry {
   public:
    InstrumentRegistry() { instruments_.reserve(256); }

    InstrumentId register_instrument(InstrumentMeta meta);

    // Load from clean instruments.yaml or commodities.json + contracts.json.
    bool load_from_yaml(const std::string& path);
    bool load_from_json_pair(const std::string& commodities_path, const std::string& contracts_path);

    // Hot-path O(1) lookup (zero hashing, zero string allocation).
    inline const InstrumentMeta* get(InstrumentId id) const noexcept {
        return id < instruments_.size() ? &instruments_[id] : nullptr;
    }

    inline InstrumentMeta* get_mut(InstrumentId id) noexcept {
        return id < instruments_.size() ? &instruments_[id] : nullptr;
    }

    // Cold-path lookup by canonical symbol ("SSE.510300", "CFFEX.IF2612", or legacy "SSE.ETF.510300").
    InstrumentId find_by_symbol(std::string_view symbol) const noexcept;
    InstrumentId find_by_exch_code(Exchange exch, std::string_view code) const noexcept;

    std::size_t size() const noexcept { return instruments_.size(); }
    const std::vector<InstrumentMeta>& all() const noexcept { return instruments_; }

   private:
    std::vector<InstrumentMeta> instruments_;
    std::unordered_map<std::string, InstrumentId> symbol_index_;
};

}  // namespace qt
