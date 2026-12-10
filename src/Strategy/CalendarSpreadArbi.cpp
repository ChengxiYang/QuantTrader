#include "Strategy/CalendarSpreadArbi.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "Common/AsyncLogger.h"

namespace qt {

namespace {
constexpr int64_t kAlphaScale = 10'000LL;
}

bool CalendarSpreadArbi::on_init(IStrategyContext& ctx, const StrategyConfig& cfg) {
    const std::string near_sym = cfg.get_str("near_code", "");
    const std::string far_sym = cfg.get_str("far_code", "");
    near_id_ = ctx.lookup_instrument(near_sym);
    far_id_ = ctx.lookup_instrument(far_sym);
    const InstrumentMeta* nm = ctx.instrument(near_id_);
    const InstrumentMeta* fm = ctx.instrument(far_id_);
    if (!nm || !fm) {
        QT_LOG_ERROR("CARBI", "Invalid instruments near={} far={}", near_sym, far_sym);
        return false;
    }

    price_tick_ = fm->price_tick > 0 ? fm->price_tick : 2000;
    distinguish_close_today_ = fm->distinguish_close_today;

    use_dynamic_ema_ = cfg.get_bool("use_dynamic_ema", true);
    fair_spread_ = price_from_double(cfg.get_double("fair_spread_pts", 5.0));
    ema_alpha_bps_ = std::clamp<int64_t>(static_cast<int64_t>(std::llround(cfg.get_double("ema_alpha", 0.02) * kAlphaScale)), 1, kAlphaScale);
    warmup_ticks_ = static_cast<int>(std::max<int64_t>(1, cfg.get_i64("warmup_ticks", 30)));
    open_spread_ = price_from_double(cfg.get_double("open_spread_pts", 1.6));
    close_spread_ = price_from_double(cfg.get_double("close_spread_pts", 0.4));
    lots_ = std::max<Qty>(1, cfg.get_i64("lots", 1));
    min_bbo_qty_ = std::max<Qty>(1, cfg.get_i64("min_bbo_qty", 1));
    hedge_offset_ticks_ = cfg.get_i64("hedge_offset_ticks", 2);
    chase_offset_ticks_ = cfg.get_i64("chase_offset_ticks", 4);
    requote_ticks_ = std::max<int64_t>(1, cfg.get_i64("requote_ticks", 1));
    const int64_t tif_i = cfg.get_i64("hedge_order_flag", 1);
    hedge_tif_ = (tif_i == 1) ? TimeInForce::FAK : (tif_i == 2 ? TimeInForce::FOK : TimeInForce::GFD);
    min_quote_life_ns_ = cfg.get_i64("min_quote_life_ms", 500) * 1'000'000LL;
    max_quote_lag_ns_ = cfg.get_i64("max_quote_lag_ms", 1000) * 1'000'000LL;
    order_timeout_ns_ = cfg.get_i64("order_timeout_ms", 2000) * 1'000'000LL;
    max_chase_retries_ = static_cast<int>(cfg.get_i64("max_chase_retries", 3));
    max_cancels_per_day_ = static_cast<int>(cfg.get_i64("max_cancels_per_day", 400));
    use_lock_position_ = cfg.get_bool("use_lock_position", true);

    ctx.subscribe(near_id_);
    ctx.subscribe(far_id_);
    QT_LOG_INFO("CARBI", "Initialized CalendarSpreadArbi near={} far={} open={:.2f} close={:.2f}",
                nm->symbol.c_str(), fm->symbol.c_str(),
                price_to_double(open_spread_), price_to_double(close_spread_));
    return true;
}

void CalendarSpreadArbi::update_ema(Price spread_mid) noexcept {
    if (ema_samples_ == 0) {
        ema_spread_ = spread_mid;
    } else {
        ema_spread_ = ema_spread_ + ((spread_mid - ema_spread_) * ema_alpha_bps_) / kAlphaScale;
    }
    ++ema_samples_;
}

Price CalendarSpreadArbi::anchor_spread() const noexcept {
    return (use_dynamic_ema_ && ema_samples_ >= warmup_ticks_) ? ema_spread_ : fair_spread_;
}

Offset CalendarSpreadArbi::pick_offset(IStrategyContext& ctx,
                                       InstrumentId id,
                                       Side side,
                                       Qty qty,
                                       bool is_close) const noexcept {
    const PositionState* pos = ctx.position(id);
    if (!is_close || !pos) return Offset::Open;

    const Qty avail_pre = (side == Side::Buy) ? pos->short_avail_pre() : pos->long_avail_pre();
    const Qty avail_today = (side == Side::Buy) ? pos->short_avail_today() : pos->long_avail_today(true);
    if (avail_pre >= qty) {
        return distinguish_close_today_ ? Offset::CloseYesterday : Offset::Close;
    }
    if (use_lock_position_) {
        return Offset::Open;
    }
    if (avail_today >= qty) {
        return distinguish_close_today_ ? Offset::CloseToday : Offset::Close;
    }
    return Offset::Open;
}

void CalendarSpreadArbi::on_tick(IStrategyContext& ctx, const MarketTick& tick) {
    const TimestampNs now_ns = ctx.now_ns();
    if (tick.inst_id == near_id_) {
        near_ts_ns_ = now_ns;
    } else if (tick.inst_id == far_id_) {
        far_ts_ns_ = now_ns;
    } else {
        return;
    }

    if (!ctx.is_gateway_ready(near_id_) || !ctx.is_gateway_ready(far_id_)) return;

    const MarketTick* nt = ctx.last_tick(near_id_);
    const MarketTick* ft = ctx.last_tick(far_id_);
    if (!nt || !ft) return;
    if (nt->bid_price0 <= 0 || nt->ask_price0 <= 0 || ft->bid_price0 <= 0 || ft->ask_price0 <= 0) return;
    if (nt->bid_qty0 < min_bbo_qty_ || nt->ask_qty0 < min_bbo_qty_) return;
    if (std::llabs(near_ts_ns_ - far_ts_ns_) > max_quote_lag_ns_) return;

    // Sample EMA only on far-leg updates (or both once warmed) to avoid near-leg sampling skew
    if (tick.inst_id == far_id_ || ema_samples_ == 0) {
        const Price spread_mid = ((ft->bid_price0 + ft->ask_price0) - (nt->bid_price0 + nt->ask_price0)) / 2;
        update_ema(spread_mid);
    }
    if (use_dynamic_ema_ && ema_samples_ < warmup_ticks_) return;

    if (state_ == State::HedgingLongSpread || state_ == State::HedgingShortSpread) {
        hedge_incremental(ctx, now_ns);
        return;
    }

    const Price anchor = anchor_spread();

    if (state_ == State::Idle || state_ == State::QuotingLongSpread || state_ == State::QuotingShortSpread) {
        // Target passive far prices to achieve desired spread entry against near BBO
        const Price target_far_buy  = round_to_tick(nt->bid_price0 + anchor - open_spread_, price_tick_);
        const Price target_far_sell = round_to_tick(nt->ask_price0 + anchor + open_spread_, price_tick_);

        const bool want_long  = (ft->bid_price0 <= target_far_buy + price_tick_);
        const bool want_short = (ft->ask_price0 >= target_far_sell - price_tick_);

        if (state_ == State::QuotingLongSpread) {
            manage_maker_quote(ctx, true, false, std::min(target_far_buy, ft->ask_price0 - price_tick_), now_ns);
        } else if (state_ == State::QuotingShortSpread) {
            manage_maker_quote(ctx, false, false, std::max(target_far_sell, ft->bid_price0 + price_tick_), now_ns);
        } else if (want_long) {
            state_ = State::QuotingLongSpread;
            manage_maker_quote(ctx, true, false, std::min(target_far_buy, ft->ask_price0 - price_tick_), now_ns);
        } else if (want_short) {
            state_ = State::QuotingShortSpread;
            manage_maker_quote(ctx, false, false, std::max(target_far_sell, ft->bid_price0 + price_tick_), now_ns);
        }
        return;
    }

    if (state_ == State::HoldingLongSpread || state_ == State::ClosingLongSpread) {
        const Price target_far_sell = round_to_tick(nt->ask_price0 + anchor - close_spread_, price_tick_);
        state_ = State::ClosingLongSpread;
        manage_maker_quote(ctx, false, true, std::max(target_far_sell, ft->bid_price0 + price_tick_), now_ns);
        return;
    }

    if (state_ == State::HoldingShortSpread || state_ == State::ClosingShortSpread) {
        const Price target_far_buy = round_to_tick(nt->bid_price0 + anchor + close_spread_, price_tick_);
        state_ = State::ClosingShortSpread;
        manage_maker_quote(ctx, true, true, std::min(target_far_buy, ft->ask_price0 - price_tick_), now_ns);
    }
}

void CalendarSpreadArbi::manage_maker_quote(IStrategyContext& ctx,
                                            bool long_spread,
                                            bool is_close,
                                            Price target_far_px,
                                            TimestampNs now_ns) noexcept {
    if (target_far_px <= 0 || far_ord_.canceling) return;

    if (far_ord_.active) {
        const bool need_requote = std::llabs(far_ord_.price - target_far_px) >= requote_ticks_ * price_tick_;
        const bool aged = (now_ns - far_ord_.send_ns) >= min_quote_life_ns_;
        if (need_requote && aged && cancels_today_ < max_cancels_per_day_) {
            if (ctx.cancel_order(far_ord_.local_id)) {
                far_ord_.canceling = true;
                ++cancels_today_;
            }
        }
        return;
    }

    const Side fside = long_spread ? Side::Buy : Side::Sell;
    const Qty qty = is_close ? holding_lots_ : lots_;
    if (qty <= 0) return;

    OrderRequest req{};
    req.inst_id = far_id_;
    req.side = fside;
    req.offset = pick_offset(ctx, far_id_, fside, qty, is_close);
    req.order_type = OrderType::Limit;
    req.tif = TimeInForce::GFD;
    req.biz_type = BusinessType::Future;
    req.price = target_far_px;
    req.qty = qty;

    const OrderId oid = ctx.send_order(req);
    if (oid != kInvalidOrderId) {
        far_ord_.local_id = oid;
        far_ord_.side = fside;
        far_ord_.offset = req.offset;
        far_ord_.price = target_far_px;
        far_ord_.qty = qty;
        far_ord_.filled = 0;
        far_ord_.send_ns = now_ns;
        far_ord_.active = true;
        far_ord_.canceling = false;
        leg_far_filled_ = 0;
        leg_near_filled_ = 0;
    }
}

void CalendarSpreadArbi::hedge_incremental(IStrategyContext& ctx, TimestampNs now_ns) noexcept {
    // Exact cumulative hedging: guarantees partial fills on far leg never leave unhedged exposure!
    const Qty unhedged = leg_far_filled_ - leg_near_filled_ - near_ord_.working_rem();
    if (unhedged <= 0 || near_ord_.active) return;

    const MarketTick* nt = ctx.last_tick(near_id_);
    if (!nt || nt->bid_price0 <= 0 || nt->ask_price0 <= 0) return;

    // Hedge side is opposite of far leg
    const Side nside = (far_ord_.side == Side::Buy) ? Side::Sell : Side::Buy;
    const bool is_close = (state_ == State::ClosingLongSpread || state_ == State::ClosingShortSpread);
    const int64_t off_ticks = (near_ord_.chase_count > 0) ? chase_offset_ticks_ : hedge_offset_ticks_;
    const Price px = (nside == Side::Buy) ? (nt->ask_price0 + off_ticks * price_tick_)
                                          : std::max(price_tick_, nt->bid_price0 - off_ticks * price_tick_);

    OrderRequest req{};
    req.inst_id = near_id_;
    req.side = nside;
    req.offset = pick_offset(ctx, near_id_, nside, unhedged, is_close);
    req.order_type = OrderType::Limit;
    req.tif = hedge_tif_;
    req.biz_type = BusinessType::Future;
    req.price = px;
    req.qty = unhedged;

    const OrderId oid = ctx.send_order(req);
    if (oid != kInvalidOrderId) {
        near_ord_.local_id = oid;
        near_ord_.side = nside;
        near_ord_.offset = req.offset;
        near_ord_.price = px;
        near_ord_.qty = unhedged;
        near_ord_.filled = 0;
        near_ord_.send_ns = now_ns;
        near_ord_.active = true;
        near_ord_.canceling = false;
    }
}

void CalendarSpreadArbi::on_trade(IStrategyContext& ctx, const TradeRecord& trd) {
    if (trd.local_id == far_ord_.local_id) {
        far_ord_.filled += trd.qty;
        leg_far_filled_ += trd.qty;
        if (state_ == State::QuotingLongSpread) {
            state_ = State::HedgingLongSpread;
        } else if (state_ == State::QuotingShortSpread) {
            state_ = State::HedgingShortSpread;
        }
        // Immediately hedge every incremental fill on the far leg
        hedge_incremental(ctx, ctx.now_ns());
    } else if (trd.local_id == near_ord_.local_id) {
        near_ord_.filled += trd.qty;
        leg_near_filled_ += trd.qty;
    }
}

void CalendarSpreadArbi::on_order(IStrategyContext& ctx, const OrderRecord& ord) {
    if (!is_terminal_status(ord.status)) return;

    if (ord.local_id == far_ord_.local_id) {
        far_ord_.active = false;
        far_ord_.canceling = false;
        if (leg_far_filled_ == 0) {
            if (state_ == State::QuotingLongSpread || state_ == State::QuotingShortSpread) {
                state_ = State::Idle;
            }
            far_ord_.reset();
            return;
        }
        finalize_if_balanced();
    } else if (ord.local_id == near_ord_.local_id) {
        near_ord_.active = false;
        near_ord_.canceling = false;
        // Immediate chase if FAK/FOK auto-canceled with remaining unhedged quantity!
        const Qty unhedged = leg_far_filled_ - leg_near_filled_;
        if (unhedged > 0 && near_ord_.chase_count < max_chase_retries_) {
            ++near_ord_.chase_count;
            hedge_incremental(ctx, ctx.now_ns());
            return;
        }
        finalize_if_balanced();
    }
}

void CalendarSpreadArbi::finalize_if_balanced() noexcept {
    if (far_ord_.active || near_ord_.active) return;
    if (leg_far_filled_ != leg_near_filled_) return;

    if (state_ == State::HedgingLongSpread) {
        holding_lots_ += leg_far_filled_;
        state_ = State::HoldingLongSpread;
    } else if (state_ == State::HedgingShortSpread) {
        holding_lots_ += leg_far_filled_;
        state_ = State::HoldingShortSpread;
    } else if (state_ == State::ClosingLongSpread || state_ == State::ClosingShortSpread) {
        holding_lots_ = std::max<Qty>(0, holding_lots_ - leg_far_filled_);
        state_ = (holding_lots_ == 0) ? State::Idle
                 : (state_ == State::ClosingLongSpread ? State::HoldingLongSpread : State::HoldingShortSpread);
    }
    leg_far_filled_ = 0;
    leg_near_filled_ = 0;
    far_ord_.reset();
    near_ord_.reset();
}

void CalendarSpreadArbi::on_cancel_reject(IStrategyContext& /*ctx*/, OrderId local_id, RejectReason /*reason*/) {
    if (local_id == far_ord_.local_id) far_ord_.canceling = false;
    if (local_id == near_ord_.local_id) near_ord_.canceling = false;
}

void CalendarSpreadArbi::on_timer(IStrategyContext& ctx, TimestampNs now_ns) {
    if (near_ord_.active && !near_ord_.canceling && (now_ns - near_ord_.send_ns) >= order_timeout_ns_) {
        if (ctx.cancel_order(near_ord_.local_id)) {
            near_ord_.canceling = true;
            ++cancels_today_;
        }
    }
    // Cancel remaining unfilled far quote if hedging has timed out
    if (far_ord_.active && !far_ord_.canceling && leg_far_filled_ > 0 &&
        (now_ns - far_ord_.send_ns) >= order_timeout_ns_) {
        if (ctx.cancel_order(far_ord_.local_id)) {
            far_ord_.canceling = true;
            ++cancels_today_;
        }
    }
}

}  // namespace qt
