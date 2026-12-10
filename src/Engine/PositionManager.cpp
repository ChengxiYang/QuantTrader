#include "Engine/PositionManager.h"

#include <algorithm>

namespace qt {

void PositionManager::init(std::size_t num_instruments, Money initial_cash) {
    positions_.assign(num_instruments, PositionState{});
    initial_cash_ = initial_cash;
    available_cash_ = initial_cash;
    frozen_cash_ = 0;
}

void PositionManager::sync_position(InstrumentId id,
                                    Qty long_pre,
                                    Qty long_today,
                                    Qty short_pre,
                                    Qty short_today,
                                    Price long_avg_px,
                                    Price short_avg_px,
                                    int32_t vol_scale) noexcept {
    if (id >= positions_.size()) return;
    auto& p = positions_[id];
    p.long_pre_qty = long_pre;
    p.long_today_qty = long_today;
    p.short_pre_qty = short_pre;
    p.short_today_qty = short_today;
    p.long_cost_notional = calc_notional(long_avg_px, long_pre + long_today, vol_scale);
    p.short_cost_notional = calc_notional(short_avg_px, short_pre + short_today, vol_scale);
}

Money PositionManager::calc_required_margin(Price px, Qty qty, const InstrumentMeta& meta) noexcept {
    if (px <= 0 || qty <= 0) return 0;
    const Money notional = calc_notional(px, qty, meta.vol_scale);
    if (meta.margin_rate >= kRateScale) {
        return notional;
    }
    Int128 num = static_cast<Int128>(notional) * static_cast<Int128>(meta.margin_rate) + (kRateScale / 2);
    return static_cast<Money>(num / kRateScale);
}

RejectReason PositionManager::check_availability(const OrderRequest& req,
                                                 const InstrumentMeta& meta,
                                                 Price ref_price,
                                                 Money* out_required_cash) const noexcept {
    if (out_required_cash) *out_required_cash = 0;
    if (req.inst_id >= positions_.size()) return RejectReason::InvalidInstrument;
    const auto& p = positions_[req.inst_id];
    const Price px = (req.price > 0) ? req.price : ref_price;

    if (!meta.is_future()) {
        // Cash equity / ETF
        if (req.side == Side::Buy) {
            const Money need = calc_required_margin(px, req.qty, meta);
            if (initial_cash_ > 0 && need > available_cash_) {
                return RejectReason::InsufficientCash;
            }
            if (out_required_cash) *out_required_cash = need;
            return RejectReason::None;
        }
        // Sell cash equity/ETF: verify T+1 or T+0 sellable qty
        const Qty avail = p.long_avail_total(meta.is_t0);
        if (req.qty > avail) {
            return RejectReason::InsufficientPosition;
        }
        return RejectReason::None;
    }

    // Futures
    if (req.offset == Offset::Open || req.offset == Offset::None) {
        const Money need = calc_required_margin(px, req.qty, meta);
        if (initial_cash_ > 0 && need > available_cash_) {
            return RejectReason::InsufficientCash;
        }
        if (out_required_cash) *out_required_cash = need;
        return RejectReason::None;
    }

    // Futures close: Buy closes Short; Sell closes Long
    if (req.side == Side::Buy) {
        if (req.offset == Offset::CloseToday) {
            return req.qty <= p.short_avail_today() ? RejectReason::None : RejectReason::InsufficientPosition;
        }
        if (req.offset == Offset::CloseYesterday) {
            return req.qty <= p.short_avail_pre() ? RejectReason::None : RejectReason::InsufficientPosition;
        }
        return req.qty <= p.short_avail_total() ? RejectReason::None : RejectReason::InsufficientPosition;
    } else {
        if (req.offset == Offset::CloseToday) {
            return req.qty <= p.long_avail_today(true) ? RejectReason::None : RejectReason::InsufficientPosition;
        }
        if (req.offset == Offset::CloseYesterday) {
            return req.qty <= p.long_avail_pre() ? RejectReason::None : RejectReason::InsufficientPosition;
        }
        return req.qty <= p.long_avail_total(true) ? RejectReason::None : RejectReason::InsufficientPosition;
    }
}

void PositionManager::on_order_submit(const OrderRequest& req,
                                      const InstrumentMeta& meta,
                                      Money frozen_money) noexcept {
    if (req.inst_id >= positions_.size()) return;
    auto& p = positions_[req.inst_id];

    if (frozen_money > 0) {
        available_cash_ -= frozen_money;
        frozen_cash_ += frozen_money;
    }

    if (!meta.is_future()) {
        if (req.side == Side::Sell) {
            // Freeze pre_qty first, then today_qty (if T+0)
            const Qty from_pre = std::min(req.qty, p.long_avail_pre());
            p.long_pending_close_pre += from_pre;
            const Qty rem = req.qty - from_pre;
            if (rem > 0 && meta.is_t0) {
                p.long_pending_close_today += rem;
            }
        }
        return;
    }

    if (req.offset == Offset::Open || req.offset == Offset::None) return;

    if (req.side == Side::Buy) {
        // Closing short
        if (req.offset == Offset::CloseToday) {
            p.short_pending_close_today += req.qty;
        } else if (req.offset == Offset::CloseYesterday) {
            p.short_pending_close_pre += req.qty;
        } else {
            const Qty from_pre = std::min(req.qty, p.short_avail_pre());
            p.short_pending_close_pre += from_pre;
            p.short_pending_close_today += (req.qty - from_pre);
        }
    } else {
        // Closing long
        if (req.offset == Offset::CloseToday) {
            p.long_pending_close_today += req.qty;
        } else if (req.offset == Offset::CloseYesterday) {
            p.long_pending_close_pre += req.qty;
        } else {
            const Qty from_pre = std::min(req.qty, p.long_avail_pre());
            p.long_pending_close_pre += from_pre;
            p.long_pending_close_today += (req.qty - from_pre);
        }
    }
}

void PositionManager::on_order_release(const OrderRecord& ord,
                                       Qty release_qty,
                                       const InstrumentMeta& meta) noexcept {
    if (ord.inst_id >= positions_.size() || release_qty <= 0) return;
    auto& p = positions_[ord.inst_id];

    // Release proportional frozen cash
    if (ord.frozen_money > 0 && ord.qty > 0) {
        Int128 num = static_cast<Int128>(ord.frozen_money) * static_cast<Int128>(release_qty);
        const Money rel = std::min<Money>(frozen_cash_, static_cast<Money>(num / ord.qty));
        frozen_cash_ -= rel;
        available_cash_ += rel;
    }

    const bool is_close = (!meta.is_future() && ord.side == Side::Sell) ||
                          (meta.is_future() && ord.offset != Offset::Open && ord.offset != Offset::None);
    if (!is_close) return;

    if (ord.side == Side::Sell) {
        // Release long pending close
        if (ord.offset == Offset::CloseToday) {
            p.long_pending_close_today = std::max<Qty>(0, p.long_pending_close_today - release_qty);
        } else if (ord.offset == Offset::CloseYesterday) {
            p.long_pending_close_pre = std::max<Qty>(0, p.long_pending_close_pre - release_qty);
        } else {
            const Qty rel_today = std::min(release_qty, p.long_pending_close_today);
            p.long_pending_close_today -= rel_today;
            const Qty rem = release_qty - rel_today;
            p.long_pending_close_pre = std::max<Qty>(0, p.long_pending_close_pre - rem);
        }
    } else {
        // Release short pending close
        if (ord.offset == Offset::CloseToday) {
            p.short_pending_close_today = std::max<Qty>(0, p.short_pending_close_today - release_qty);
        } else if (ord.offset == Offset::CloseYesterday) {
            p.short_pending_close_pre = std::max<Qty>(0, p.short_pending_close_pre - release_qty);
        } else {
            const Qty rel_today = std::min(release_qty, p.short_pending_close_today);
            p.short_pending_close_today -= rel_today;
            const Qty rem = release_qty - rel_today;
            p.short_pending_close_pre = std::max<Qty>(0, p.short_pending_close_pre - rem);
        }
    }
}

void PositionManager::on_trade(const OrderRecord& ord,
                               const TradeRecord& trd,
                               const InstrumentMeta& meta) noexcept {
    if (trd.inst_id >= positions_.size() || trd.qty <= 0) return;
    auto& p = positions_[trd.inst_id];

    const Money trade_notional = calc_notional(trd.price, trd.qty, meta.vol_scale);
    const Money total_cost = trd.fee + trd.stamp_duty;
    p.total_fees += total_cost;
    p.realized_pnl -= total_cost;
    available_cash_ -= total_cost;

    // Release proportional frozen cash from order reservation
    if (ord.frozen_money > 0 && ord.qty > 0) {
        Int128 num = static_cast<Int128>(ord.frozen_money) * static_cast<Int128>(trd.qty);
        const Money rel = std::min<Money>(frozen_cash_, static_cast<Money>(num / ord.qty));
        frozen_cash_ -= rel;
        available_cash_ += rel;
    }

    const bool is_cash_buy = !meta.is_future() && trd.side == Side::Buy;
    const bool is_cash_sell = !meta.is_future() && trd.side == Side::Sell;
    const bool is_fut_open = meta.is_future() && (trd.offset == Offset::Open || trd.offset == Offset::None);

    if (is_cash_buy || (is_fut_open && trd.side == Side::Buy)) {
        // Open Long
        p.long_today_qty += trd.qty;
        p.long_cost_notional += trade_notional;
        available_cash_ -= calc_required_margin(trd.price, trd.qty, meta);
        return;
    }

    if (is_fut_open && trd.side == Side::Sell) {
        // Open Short
        p.short_today_qty += trd.qty;
        p.short_cost_notional += trade_notional;
        available_cash_ -= calc_required_margin(trd.price, trd.qty, meta);
        return;
    }

    if (is_cash_sell || (meta.is_future() && trd.side == Side::Sell)) {
        // Close Long
        const Qty prev_tot = p.long_total();
        const Money avg_cost_notional =
            (prev_tot > 0) ? static_cast<Money>((static_cast<Int128>(p.long_cost_notional) * trd.qty) / prev_tot)
                           : 0;
        const Money gross_pnl = trade_notional - avg_cost_notional;
        p.realized_pnl += gross_pnl;
        p.long_cost_notional = std::max<Money>(0, p.long_cost_notional - avg_cost_notional);

        if (trd.offset == Offset::CloseToday) {
            const Qty d = std::min(trd.qty, p.long_today_qty);
            p.long_today_qty -= d;
            p.long_pending_close_today = std::max<Qty>(0, p.long_pending_close_today - d);
        } else if (trd.offset == Offset::CloseYesterday) {
            const Qty d = std::min(trd.qty, p.long_pre_qty);
            p.long_pre_qty -= d;
            p.long_pending_close_pre = std::max<Qty>(0, p.long_pending_close_pre - d);
        } else {
            const Qty from_pre = std::min(trd.qty, p.long_pre_qty);
            p.long_pre_qty -= from_pre;
            p.long_pending_close_pre = std::max<Qty>(0, p.long_pending_close_pre - from_pre);
            const Qty rem = trd.qty - from_pre;
            if (rem > 0) {
                const Qty from_today = std::min(rem, p.long_today_qty);
                p.long_today_qty -= from_today;
                p.long_pending_close_today = std::max<Qty>(0, p.long_pending_close_today - from_today);
            }
        }

        if (is_cash_sell) {
            available_cash_ += trade_notional;
        } else {
            // Release futures margin + add realized PnL
            const Price avg_entry = (prev_tot > 0 && meta.vol_scale > 0)
                                        ? static_cast<Price>(avg_cost_notional / (trd.qty * meta.vol_scale))
                                        : trd.price;
            available_cash_ += calc_required_margin(avg_entry, trd.qty, meta) + gross_pnl;
        }
        return;
    }

    // Close Short (Futures Buy Close)
    const Qty prev_tot = p.short_total();
    const Money avg_cost_notional =
        (prev_tot > 0) ? static_cast<Money>((static_cast<Int128>(p.short_cost_notional) * trd.qty) / prev_tot)
                       : 0;
    const Money gross_pnl = avg_cost_notional - trade_notional;
    p.realized_pnl += gross_pnl;
    p.short_cost_notional = std::max<Money>(0, p.short_cost_notional - avg_cost_notional);

    if (trd.offset == Offset::CloseToday) {
        const Qty d = std::min(trd.qty, p.short_today_qty);
        p.short_today_qty -= d;
        p.short_pending_close_today = std::max<Qty>(0, p.short_pending_close_today - d);
    } else if (trd.offset == Offset::CloseYesterday) {
        const Qty d = std::min(trd.qty, p.short_pre_qty);
        p.short_pre_qty -= d;
        p.short_pending_close_pre = std::max<Qty>(0, p.short_pending_close_pre - d);
    } else {
        const Qty from_pre = std::min(trd.qty, p.short_pre_qty);
        p.short_pre_qty -= from_pre;
        p.short_pending_close_pre = std::max<Qty>(0, p.short_pending_close_pre - from_pre);
        const Qty rem = trd.qty - from_pre;
        if (rem > 0) {
            const Qty from_today = std::min(rem, p.short_today_qty);
            p.short_today_qty -= from_today;
            p.short_pending_close_today = std::max<Qty>(0, p.short_pending_close_today - from_today);
        }
    }

    const Price avg_entry = (prev_tot > 0 && meta.vol_scale > 0)
                                ? static_cast<Price>(avg_cost_notional / (trd.qty * meta.vol_scale))
                                : trd.price;
    available_cash_ += calc_required_margin(avg_entry, trd.qty, meta) + gross_pnl;
}

Money PositionManager::total_realized_pnl() const noexcept {
    Money sum = 0;
    for (const auto& p : positions_) sum += p.realized_pnl;
    return sum;
}

Money PositionManager::total_fees() const noexcept {
    Money sum = 0;
    for (const auto& p : positions_) sum += p.total_fees;
    return sum;
}

Money PositionManager::total_unrealized_pnl(const std::vector<MarketTick>& latest_ticks,
                                            const InstrumentRegistry& registry) const noexcept {
    Money sum = 0;
    const std::size_t n = std::min(positions_.size(), latest_ticks.size());
    for (std::size_t i = 0; i < n; ++i) {
        const auto& p = positions_[i];
        if (p.long_total() == 0 && p.short_total() == 0) continue;
        const InstrumentMeta* meta = registry.get(static_cast<InstrumentId>(i));
        if (!meta) continue;
        const Price mark = latest_ticks[i].mid_price();
        sum += p.unrealized_pnl(mark, meta->vol_scale);
    }
    return sum;
}

Money PositionManager::total_daily_pnl(const std::vector<MarketTick>& latest_ticks,
                                       const InstrumentRegistry& registry) const noexcept {
    return total_realized_pnl() + total_unrealized_pnl(latest_ticks, registry);
}

}  // namespace qt
