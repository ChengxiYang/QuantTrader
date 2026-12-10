#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

#include "Common/Macros.h"

namespace qt {

// Dense integer identifiers for O(1) flat-array hot-path indexing.
using InstrumentId = uint32_t;
using GatewayId    = uint16_t;
using StrategyId   = uint16_t;
using OrderId      = uint64_t;
using TradeId      = uint64_t;

inline constexpr InstrumentId kInvalidInstrumentId = std::numeric_limits<InstrumentId>::max();
inline constexpr GatewayId    kInvalidGatewayId    = std::numeric_limits<GatewayId>::max();
inline constexpr StrategyId   kInvalidStrategyId   = std::numeric_limits<StrategyId>::max();
inline constexpr OrderId      kInvalidOrderId      = 0;
inline constexpr uint32_t     kMaxInstruments      = 4096;
inline constexpr uint16_t     kMaxGateways         = 16;
inline constexpr uint16_t     kMaxStrategies       = 64;

// Fixed-point financial primitives (100% int64_t on hot path).
// Price: scaled by 10,000 (precision = 0.0001 CNY).
// Covers A-shares (0.01), ETFs/options (0.001/0.0001), CFFEX index (0.2), treasury (0.005), commodity futures.
using Price = int64_t;
using Qty   = int64_t;
using Money = int64_t;   // Scaled by 10,000 (precision = 0.0001 CNY)
using Rate  = int64_t;   // Scaled by 1,000,000 (1 = 1e-6 = 0.01 bps; e.g. 0.000023 -> 23, 0.0003 -> 300)

inline constexpr int64_t kPriceScale   = 10'000LL;
inline constexpr int64_t kMoneyScale   = 10'000LL;
inline constexpr int64_t kRateScale    = 1'000'000LL;
inline constexpr Price   kInvalidPrice = 0;

// Boundary conversion helpers (use ONLY at config, external gateway SDK, or display boundaries).
inline Price price_from_double(double px) noexcept {
    if (!std::isfinite(px)) return kInvalidPrice;
    return static_cast<Price>(std::llround(px * static_cast<double>(kPriceScale)));
}

inline constexpr double price_to_double(Price px) noexcept {
    return static_cast<double>(px) / static_cast<double>(kPriceScale);
}

inline Money money_from_double(double m) noexcept {
    if (!std::isfinite(m)) return 0;
    return static_cast<Money>(std::llround(m * static_cast<double>(kMoneyScale)));
}

inline constexpr double money_to_double(Money m) noexcept {
    return static_cast<double>(m) / static_cast<double>(kMoneyScale);
}

inline Rate rate_from_double(double r) noexcept {
    if (!std::isfinite(r)) return 0;
    return static_cast<Rate>(std::llround(r * static_cast<double>(kRateScale)));
}

// Exact overflow-safe notional = price * qty * vol_scale (in Money units, scale = kMoneyScale == kPriceScale).
inline Money calc_notional(Price price, Qty qty, int32_t vol_scale = 1) noexcept {
    const Int128 prod = static_cast<Int128>(price) * static_cast<Int128>(qty) * static_cast<Int128>(vol_scale);
    return static_cast<Money>(prod);
}

// Exact fee = notional * rate / kRateScale (rounded to nearest 0.0001 CNY).
inline Money calc_fee_by_rate(Money notional, Rate rate) noexcept {
    if (notional <= 0 || rate <= 0) return 0;
    const Int128 num = static_cast<Int128>(notional) * static_cast<Int128>(rate) + (kRateScale / 2);
    return static_cast<Money>(num / kRateScale);
}

// Round a Price to the nearest valid price_tick multiple.
inline Price round_to_tick(Price px, Price tick) noexcept {
    if (tick <= 0) return px;
    const Price half = (px >= 0) ? (tick / 2) : -(tick / 2);
    return ((px + half) / tick) * tick;
}

enum class Exchange : uint8_t {
    Unknown = 0,
    SSE     = 1,  // Shanghai Stock Exchange
    SZSE    = 2,  // Shenzhen Stock Exchange
    CFFEX   = 3,  // China Financial Futures Exchange
    SHFE    = 4,  // Shanghai Futures Exchange
    INE     = 5,  // Shanghai International Energy Exchange
    DCE     = 6,  // Dalian Commodity Exchange
    CZCE    = 7,  // Zhengzhou Commodity Exchange
};

enum class AssetClass : uint8_t {
    Unknown = 0,
    Stock   = 1,
    ETF     = 2,
    Future  = 3,
};

enum class TradingPhase : uint8_t {
    Unknown           = 0,
    PreOpen           = 1,
    OpenAuctionCancel = 2,  // 09:15 - 09:20 (cancelable)
    OpenAuctionNoCxl  = 3,  // 09:20 - 09:25 (non-cancelable)
    Continuous        = 4,  // Continuous trading
    Break             = 5,  // Midday break
    CloseAuction      = 6,  // 14:57 - 15:00 SZSE closing call auction (non-cancelable)
    Closed            = 7,
    Halted            = 8,
};

enum class Side : uint8_t {
    Buy  = 0,
    Sell = 1,
};

enum class Offset : uint8_t {
    None           = 0,  // Cash equities / ETFs (maps to XTP_POSITION_EFFECT_INIT)
    Open           = 1,  // Futures open
    Close          = 2,  // Futures generic close
    CloseToday     = 3,  // SHFE / INE / CFFEX close today
    CloseYesterday = 4,  // SHFE / INE / CFFEX close yesterday
};

enum class OrderType : uint8_t {
    Limit       = 0,
    Market      = 1,
    Best5Cancel = 2,  // A-share 最优五档即时成交剩余撤销
    Best5Limit  = 3,  // A-share 最优五档即时成交剩余转限价
    BestOwn     = 4,  // 本方最优
    BestOpp     = 5,  // 对手方最优
};

enum class TimeInForce : uint8_t {
    GFD = 0,  // Good For Day
    FAK = 1,  // Fill And Kill (IOC)
    FOK = 2,  // Fill Or Kill
};

enum class BusinessType : uint8_t {
    Cash            = 0,  // A-share / ETF secondary market
    Future          = 1,  // CFFEX / commodity futures
    EtfCreateRedeem = 2,  // ETF primary creation/redemption (reserved)
};

enum class OrderStatus : uint8_t {
    PendingNew      = 0,
    New             = 1,
    PartiallyFilled = 2,
    Filled          = 3,
    PendingCancel   = 4,
    Canceled        = 5,
    Rejected        = 6,
};

inline constexpr bool is_terminal_status(OrderStatus s) noexcept {
    return s == OrderStatus::Filled || s == OrderStatus::Canceled || s == OrderStatus::Rejected;
}

enum class RejectReason : uint8_t {
    None                 = 0,
    InvalidInstrument    = 1,
    InvalidPriceOrQty    = 2,
    InvalidTickSize      = 3,
    InvalidLotSize       = 4,
    PriceOutOfLimits     = 5,
    PriceCollarBreach    = 6,
    TradingPhaseBlocked  = 7,
    SelfTradePrevented   = 8,
    OrderSizeLimit       = 9,
    NotionalLimit        = 10,
    PositionLimit        = 11,
    InsufficientPosition = 12,
    InsufficientCash     = 13,
    OrderRateLimit       = 14,
    CancelRateLimit      = 15,
    DailyCancelLimit     = 16,
    CancelRatioLimit     = 17,
    KillSwitchActive     = 18,
    GatewayNotReady      = 19,
    GatewaySendFailed    = 20,
    OrderPoolExhausted   = 21,
    ExchangeRejected     = 22,
};

inline const char* to_string(Exchange e) noexcept {
    switch (e) {
        case Exchange::SSE:   return "SSE";
        case Exchange::SZSE:  return "SZSE";
        case Exchange::CFFEX: return "CFFEX";
        case Exchange::SHFE:  return "SHFE";
        case Exchange::INE:   return "INE";
        case Exchange::DCE:   return "DCE";
        case Exchange::CZCE:  return "CZCE";
        default:              return "UNKNOWN";
    }
}

inline Exchange exchange_from_string(std::string_view s) noexcept {
    if (s == "SSE" || s == "SH")   return Exchange::SSE;
    if (s == "SZSE" || s == "SZ")  return Exchange::SZSE;
    if (s == "CFFEX")              return Exchange::CFFEX;
    if (s == "SHFE")               return Exchange::SHFE;
    if (s == "INE")                return Exchange::INE;
    if (s == "DCE")                return Exchange::DCE;
    if (s == "CZCE")               return Exchange::CZCE;
    return Exchange::Unknown;
}

inline const char* to_string(AssetClass a) noexcept {
    switch (a) {
        case AssetClass::Stock:  return "Stock";
        case AssetClass::ETF:    return "ETF";
        case AssetClass::Future: return "Future";
        default:                 return "Unknown";
    }
}

inline AssetClass asset_class_from_string(std::string_view s) noexcept {
    if (s == "Stock" || s == "STK" || s == "stock") return AssetClass::Stock;
    if (s == "ETF" || s == "etf")                   return AssetClass::ETF;
    if (s == "Future" || s == "FUT" || s == "future") return AssetClass::Future;
    return AssetClass::Unknown;
}

inline const char* to_string(RejectReason r) noexcept {
    switch (r) {
        case RejectReason::None:                 return "None";
        case RejectReason::InvalidInstrument:    return "InvalidInstrument";
        case RejectReason::InvalidPriceOrQty:    return "InvalidPriceOrQty";
        case RejectReason::InvalidTickSize:      return "InvalidTickSize";
        case RejectReason::InvalidLotSize:       return "InvalidLotSize";
        case RejectReason::PriceOutOfLimits:     return "PriceOutOfLimits";
        case RejectReason::PriceCollarBreach:    return "PriceCollarBreach";
        case RejectReason::TradingPhaseBlocked:  return "TradingPhaseBlocked";
        case RejectReason::SelfTradePrevented:   return "SelfTradePrevented";
        case RejectReason::OrderSizeLimit:       return "OrderSizeLimit";
        case RejectReason::NotionalLimit:        return "NotionalLimit";
        case RejectReason::PositionLimit:        return "PositionLimit";
        case RejectReason::InsufficientPosition: return "InsufficientPosition";
        case RejectReason::InsufficientCash:     return "InsufficientCash";
        case RejectReason::OrderRateLimit:       return "OrderRateLimit";
        case RejectReason::CancelRateLimit:      return "CancelRateLimit";
        case RejectReason::DailyCancelLimit:     return "DailyCancelLimit";
        case RejectReason::CancelRatioLimit:     return "CancelRatioLimit";
        case RejectReason::KillSwitchActive:     return "KillSwitchActive";
        case RejectReason::GatewayNotReady:      return "GatewayNotReady";
        case RejectReason::GatewaySendFailed:    return "GatewaySendFailed";
        case RejectReason::OrderPoolExhausted:   return "OrderPoolExhausted";
        case RejectReason::ExchangeRejected:     return "ExchangeRejected";
        default:                                 return "Unknown";
    }
}

}  // namespace qt
