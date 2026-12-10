#include "Engine/PreTradeRiskEngine.h"

#include <algorithm>
#include <cstdlib>

namespace qt {

namespace {
constexpr TimestampNs kOneSecondNs = 1'000'000'000LL;
}

void PreTradeRiskEngine::init(const RiskConfig& cfg, std::size_t num_instruments) {
    cfg_ = cfg;
    kill_switch_ = false;
    total_orders_today_ = 0;
    total_cancels_today_ = 0;
    inst_states_.assign(num_instruments, InstRiskState{});
}

RejectReason PreTradeRiskEngine::check_new_order(const OrderRequest& req,
                                                 const InstrumentMeta& meta,
                                                 const MarketTick* latest_tick,
                                                 const OrderManager& oms,
                                                 const PositionManager& pos,
                                                 Money current_daily_pnl,
                                                 TimestampNs now_ns,
                                                 Money* out_required_cash) noexcept {
    if (out_required_cash) *out_required_cash = 0;

    // 1. Kill switch & daily drawdown guard
    if (kill_switch_) {
        return RejectReason::KillSwitchActive;
    }
    if (cfg_.enabled && cfg_.max_daily_loss > 0 && current_daily_pnl <= -cfg_.max_daily_loss) {
        kill_switch_ = true;
        return RejectReason::KillSwitchActive;
    }

    // 2. Basic price/qty sanity
    if (req.qty <= 0) {
        return RejectReason::InvalidPriceOrQty;
    }
    if (req.order_type == OrderType::Limit && req.price <= 0) {
        return RejectReason::InvalidPriceOrQty;
    }
    if (req.inst_id >= inst_states_.size()) {
        return RejectReason::InvalidInstrument;
    }

    // Reference price for market orders & notional checks
    Price ref_px = req.price;
    if (ref_px <= 0 && latest_tick) {
        ref_px = (req.side == Side::Buy && latest_tick->ask_price0 > 0) ? latest_tick->ask_price0
                 : (req.side == Side::Sell && latest_tick->bid_price0 > 0) ? latest_tick->bid_price0
                 : latest_tick->last_price;
    }

    // Always verify position / cash availability (even when optional risk switches are off)
    const RejectReason avail_res = pos.check_availability(req, meta, ref_px, out_required_cash);
    if (avail_res != RejectReason::None) {
        return avail_res;
    }

    if (!cfg_.enabled) {
        return RejectReason::None;
    }

    // 3. Trading phase gate
    if (cfg_.enforce_trading_phase && latest_tick) {
        const TradingPhase ph = latest_tick->phase;
        if (ph == TradingPhase::Closed || ph == TradingPhase::Halted || ph == TradingPhase::Break ||
            ph == TradingPhase::PreOpen) {
            return RejectReason::TradingPhaseBlocked;
        }
    }

    // 4. Price tick divisibility
    if (req.order_type == OrderType::Limit && meta.price_tick > 0 && (req.price % meta.price_tick) != 0) {
        return RejectReason::InvalidTickSize;
    }

    // 5. Lot-size & min/max qty compliance (A-share odd-lot sell allowed only if selling full available position)
    if (cfg_.enforce_lot_size) {
        const Qty max_q = (req.order_type == OrderType::Limit) ? meta.max_limit_qty : meta.max_market_qty;
        if (req.qty > max_q) {
            return RejectReason::OrderSizeLimit;
        }
        if (meta.lot_size > 1) {
            const bool is_cash_sell = !meta.is_future() && req.side == Side::Sell;
            const PositionState* ps = pos.get(req.inst_id);
            const bool full_odd_lot_sell =
                is_cash_sell && ps != nullptr && (req.qty == ps->long_avail_total(meta.is_t0));
            if (!full_odd_lot_sell) {
                if (req.qty < meta.min_order_qty || (req.qty % meta.lot_size) != 0) {
                    return RejectReason::InvalidLotSize;
                }
            }
        } else if (req.qty < meta.min_order_qty) {
            return RejectReason::InvalidLotSize;
        }
    }

    // 6. Fat-finger single-order qty & notional limits
    if (cfg_.max_order_qty > 0 && req.qty > cfg_.max_order_qty) {
        return RejectReason::OrderSizeLimit;
    }
    if (cfg_.max_order_notional > 0 && ref_px > 0) {
        const Money notional = calc_notional(ref_px, req.qty, meta.vol_scale);
        if (notional > cfg_.max_order_notional) {
            return RejectReason::NotionalLimit;
        }
    }

    // 7. Daily price limit bounds
    if (req.order_type == OrderType::Limit) {
        if (meta.upper_limit > 0 && req.price > meta.upper_limit) {
            return RejectReason::PriceOutOfLimits;
        }
        if (meta.lower_limit > 0 && req.price < meta.lower_limit) {
            return RejectReason::PriceOutOfLimits;
        }
    }

    // 8. China A-share / ETF 2% Price Collar (价格笼子) during continuous trading
    if (cfg_.enable_price_collar && !meta.is_future() && req.order_type == OrderType::Limit &&
        latest_tick != nullptr && latest_tick->phase == TradingPhase::Continuous) {
        Price benchmark = 0;
        if (req.side == Side::Buy) {
            benchmark = latest_tick->ask_price0 > 0 ? latest_tick->ask_price0
                        : (latest_tick->bid_price0 > 0 ? latest_tick->bid_price0 : latest_tick->last_price);
            if (benchmark > 0) {
                const Price pct_cap = benchmark + (benchmark * cfg_.price_collar_bps) / 10'000LL;
                const Price tick_cap = benchmark + meta.price_tick * cfg_.price_collar_min_ticks;
                const Price max_allowed = std::max(pct_cap, tick_cap);
                if (req.price > max_allowed) {
                    return RejectReason::PriceCollarBreach;
                }
            }
        } else {
            benchmark = latest_tick->bid_price0 > 0 ? latest_tick->bid_price0
                        : (latest_tick->ask_price0 > 0 ? latest_tick->ask_price0 : latest_tick->last_price);
            if (benchmark > 0) {
                const Price pct_floor = benchmark - (benchmark * cfg_.price_collar_bps) / 10'000LL;
                const Price tick_floor = benchmark - meta.price_tick * cfg_.price_collar_min_ticks;
                const Price min_allowed = std::min(pct_floor, tick_floor);
                if (req.price < min_allowed) {
                    return RejectReason::PriceCollarBreach;
                }
            }
        }
    }

    // 9. Net position cap
    if (cfg_.max_net_position > 0) {
        const PositionState* ps = pos.get(req.inst_id);
        if (ps) {
            const Qty delta = (req.side == Side::Buy) ? req.qty : -req.qty;
            const Qty projected = ps->net_qty() + delta;
            if (std::llabs(projected) > cfg_.max_net_position) {
                return RejectReason::PositionLimit;
            }
        }
    }

    // 10. Pre-trade Self-Trade Prevention (STP)
    if (cfg_.enable_stp && oms.would_self_trade(req.inst_id, req.side, req.price, req.order_type)) {
        return RejectReason::SelfTradePrevented;
    }

    // 11. Monotonic sliding-window order rate limit
    if (cfg_.max_orders_per_sec > 0) {
        auto& st = inst_states_[req.inst_id];
        const std::size_t recent = st.order_window.count_in_window(now_ns, kOneSecondNs);
        if (recent >= static_cast<std::size_t>(cfg_.max_orders_per_sec)) {
            return RejectReason::OrderRateLimit;
        }
    }

    return RejectReason::None;
}

RejectReason PreTradeRiskEngine::check_cancel(const OrderRecord& ord,
                                              const MarketTick* latest_tick,
                                              TimestampNs now_ns) noexcept {
    if (!cfg_.enabled) return RejectReason::None;
    if (ord.inst_id >= inst_states_.size()) return RejectReason::InvalidInstrument;

    // Non-cancelable call auction windows (09:20-09:25 and SZSE 14:57-15:00)
    if (cfg_.enforce_trading_phase && latest_tick) {
        if (latest_tick->phase == TradingPhase::OpenAuctionNoCxl ||
            latest_tick->phase == TradingPhase::CloseAuction) {
            return RejectReason::TradingPhaseBlocked;
        }
    }

    auto& st = inst_states_[ord.inst_id];
    if (cfg_.max_cancels_per_sec > 0) {
        if (st.cancel_window.count_in_window(now_ns, kOneSecondNs) >=
            static_cast<std::size_t>(cfg_.max_cancels_per_sec)) {
            return RejectReason::CancelRateLimit;
        }
    }
    if (cfg_.max_cancels_per_day > 0 && st.cancels_today >= static_cast<uint64_t>(cfg_.max_cancels_per_day)) {
        return RejectReason::DailyCancelLimit;
    }
    if (cfg_.max_cancel_ratio_pct > 0 &&
        st.orders_today >= static_cast<uint64_t>(cfg_.cancel_ratio_min_orders)) {
        const uint64_t next_ratio = ((st.cancels_today + 1) * 100ULL) / st.orders_today;
        if (next_ratio > static_cast<uint64_t>(cfg_.max_cancel_ratio_pct)) {
            return RejectReason::CancelRatioLimit;
        }
    }

    return RejectReason::None;
}

void PreTradeRiskEngine::record_order_sent(InstrumentId inst_id, TimestampNs now_ns) noexcept {
    if (inst_id >= inst_states_.size()) return;
    inst_states_[inst_id].order_window.record(now_ns);
    ++inst_states_[inst_id].orders_today;
    ++total_orders_today_;
}

void PreTradeRiskEngine::record_cancel_sent(InstrumentId inst_id, TimestampNs now_ns) noexcept {
    if (inst_id >= inst_states_.size()) return;
    inst_states_[inst_id].cancel_window.record(now_ns);
    ++inst_states_[inst_id].cancels_today;
    ++total_cancels_today_;
}

}  // namespace qt
