#include "Strategy/IndexCashCarryArbi.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "Common/AsyncLogger.h"

namespace qt {

bool IndexCashCarryArbi::on_init(IStrategyContext& ctx, const StrategyConfig& cfg) {
    const std::string fut_sym = cfg.get_str("fut_code", "");
    const std::string spot_sym = cfg.get_str("spot_code", "");
    fut_id_ = ctx.lookup_instrument(fut_sym);
    spot_id_ = ctx.lookup_instrument(spot_sym);
    const InstrumentMeta* fm = ctx.instrument(fut_id_);
    const InstrumentMeta* sm = ctx.instrument(spot_id_);
    if (!fm || !sm) {
        QT_LOG_ERROR("IARBI", "Invalid instruments fut={} spot={}", fut_sym, spot_sym);
        return false;
    }

    fut_tick_ = fm->price_tick > 0 ? fm->price_tick : 2000;
    spot_tick_ = sm->price_tick > 0 ? sm->price_tick : 10;
    fut_vol_scale_ = fm->vol_scale > 0 ? fm->vol_scale : 300;
    spot_lot_step_ = std::max<Qty>(sm->lot_size, cfg.get_i64("spot_lot_step", 100));
    spot_is_t0_ = sm->is_t0;
    fut_distinguish_close_today_ = fm->distinguish_close_today;

    spot_scale_int_ = std::max<int64_t>(1, static_cast<int64_t>(std::llround(cfg.get_double("spot_scale", 1000.0))));
    fair_basis_ = price_from_double(cfg.get_double("fair_basis_pts", 0.0));
    open_basis_ = price_from_double(cfg.get_double("open_basis_pts", 15.0));
    close_basis_ = price_from_double(cfg.get_double("close_basis_pts", 3.0));
    allow_reverse_ = cfg.get_bool("allow_reverse", true);
    rev_open_basis_ = price_from_double(cfg.get_double("rev_open_basis_pts", -25.0));
    rev_close_basis_ = price_from_double(cfg.get_double("rev_close_basis_pts", -5.0));

    fut_lots_ = std::max<Qty>(1, cfg.get_i64("fut_lots", 1));
    fixed_spot_qty_ = cfg.get_i64("spot_qty", 0);
    min_bbo_qty_ = std::max<Qty>(1, cfg.get_i64("min_bbo_qty", 1));
    max_groups_ = static_cast<int>(std::max<int64_t>(1, cfg.get_i64("max_groups", 1)));
    price_offset_ticks_ = cfg.get_i64("price_offset_ticks", 1);
    chase_offset_ticks_ = cfg.get_i64("chase_offset_ticks", 3);
    const int64_t tif_i = cfg.get_i64("order_flag", 0);
    order_tif_ = (tif_i == 1) ? TimeInForce::FAK : (tif_i == 2 ? TimeInForce::FOK : TimeInForce::GFD);
    max_quote_lag_ns_ = cfg.get_i64("max_quote_lag_ms", 1000) * 1'000'000LL;
    order_timeout_ns_ = cfg.get_i64("order_timeout_ms", 3000) * 1'000'000LL;
    max_chase_retries_ = static_cast<int>(cfg.get_i64("max_chase_retries", 3));

    ctx.subscribe(fut_id_);
    ctx.subscribe(spot_id_);
    QT_LOG_INFO("IARBI", "Initialized IndexCashCarryArbi fut={} spot={} open={:.2f} close={:.2f}", fm->symbol.c_str(),
                sm->symbol.c_str(), price_to_double(open_basis_), price_to_double(close_basis_));
    return true;
}

Qty IndexCashCarryArbi::calc_spot_qty(Price fut_px, Price spot_px) const noexcept {
    if (fixed_spot_qty_ > 0) {
        return (fixed_spot_qty_ / spot_lot_step_) * spot_lot_step_;
    }
    if (fut_px <= 0 || spot_px <= 0) return 0;
    // Match notional: fut_lots * fut_vol_scale * fut_px / spot_px, rounded to spot_lot_step
    Int128 raw = (static_cast<Int128>(fut_lots_) * fut_vol_scale_ * fut_px) / spot_px;
    // 按整手（100 股）四舍五入
    Qty q = static_cast<Qty>((raw + spot_lot_step_ / 2) / spot_lot_step_) * spot_lot_step_;
    return std::max(spot_lot_step_, q);
}

/**
 * @brief 期现套利策略的行情驱动入口
 *
 * @param ctx
 * @param tick
 */
void IndexCashCarryArbi::on_tick(IStrategyContext& ctx, const MarketTick& tick) {
    // 1. 更新期货和现货行情数据到达时间戳
    const TimestampNs now_ns = ctx.now_ns();
    if (tick.inst_id == fut_id_) {
        fut_ts_ns_ = now_ns;
    } else if (tick.inst_id == spot_id_) {
        spot_ts_ns_ = now_ns;
    } else {
        return;
    }

    // 2. 检查期货与现货对应的交易柜台是否全部就绪
    if (!ctx.is_gateway_ready(fut_id_) || !ctx.is_gateway_ready(spot_id_)) return;

    // 3. 基差信号评估
    evaluate_signals(ctx, now_ns);
}

void IndexCashCarryArbi::evaluate_signals(IStrategyContext& ctx, TimestampNs now_ns) noexcept {
    // 1. 如果当前状态为开仓或平仓过渡态，即双腿委托仍在途，则不再评估新的交易信号
    if (state_ == State::OpeningPos || state_ == State::ClosingPos || state_ == State::OpeningRev ||
        state_ == State::ClosingRev) {
        return;
    }

    const MarketTick* ft = ctx.last_tick(fut_id_);
    const MarketTick* st = ctx.last_tick(spot_id_);
    if (!ft || !st) return;

    // Require live two-sided quotes (never fabricate BBO at limit-up/limit-down)
    if (ft->bid_price0 <= 0 || ft->ask_price0 <= 0 || st->bid_price0 <= 0 || st->ask_price0 <= 0) return;
    if (ft->bid_qty0 < min_bbo_qty_ || ft->ask_qty0 < min_bbo_qty_) return;
    if (std::llabs(fut_ts_ns_ - spot_ts_ns_) > max_quote_lag_ns_) return;

    // Actionable basis in fixed-point Price units
    const Price pos_open_basis = ft->bid_price0 - st->ask_price0 * spot_scale_int_ - fair_basis_;
    const Price pos_close_basis = ft->ask_price0 - st->bid_price0 * spot_scale_int_ - fair_basis_;
    const Price rev_open_basis = ft->ask_price0 - st->bid_price0 * spot_scale_int_ - fair_basis_;
    const Price rev_close_basis = ft->bid_price0 - st->ask_price0 * spot_scale_int_ - fair_basis_;

    if (state_ == State::Idle || (state_ == State::HoldingPos && holding_groups_ < max_groups_)) {
        if (pos_open_basis >= open_basis_) {
            const Qty sqty = calc_spot_qty(ft->bid_price0, st->ask_price0);
            if (sqty > 0 && st->ask_qty0 >= sqty) {
                dispatch_pair(ctx, State::OpeningPos, sqty, now_ns);
                return;
            }
        }
    }

    if (state_ == State::Idle || (state_ == State::HoldingRev && holding_groups_ < max_groups_)) {
        if (allow_reverse_ && rev_open_basis <= rev_open_basis_) {
            const Qty sqty = calc_spot_qty(ft->ask_price0, st->bid_price0);
            const PositionState* spos = ctx.position(spot_id_);
            const Qty sellable = spos ? spos->long_avail_total(spot_is_t0_) : 0;
            if (sqty > 0 && sellable >= sqty && st->bid_qty0 >= sqty) {
                dispatch_pair(ctx, State::OpeningRev, sqty, now_ns);
                return;
            }
        }
    }

    if (state_ == State::HoldingPos && pos_close_basis <= close_basis_) {
        const PositionState* spos = ctx.position(spot_id_);
        const Qty sellable = spos ? spos->long_avail_total(spot_is_t0_) : 0;
        if (holding_spot_qty_ > 0 && sellable >= holding_spot_qty_ && st->bid_qty0 >= holding_spot_qty_) {
            dispatch_pair(ctx, State::ClosingPos, holding_spot_qty_, now_ns);
            return;
        }
    }

    if (state_ == State::HoldingRev && rev_close_basis >= rev_close_basis_) {
        if (holding_spot_qty_ > 0 && st->ask_qty0 >= holding_spot_qty_) {
            dispatch_pair(ctx, State::ClosingRev, holding_spot_qty_, now_ns);
            return;
        }
    }
}

void IndexCashCarryArbi::dispatch_pair(IStrategyContext& ctx, State target_state, Qty spot_qty,
                                       TimestampNs now_ns) noexcept {
    state_ = target_state;
    fut_leg_.reset();
    spot_leg_.reset();

    const PositionState* fpos = ctx.position(fut_id_);
    const Qty fqty =
        (target_state == State::ClosingPos || target_state == State::ClosingRev) ? holding_fut_lots_ : fut_lots_;
    fut_leg_.target_qty = fqty;
    spot_leg_.target_qty = spot_qty;

    if (target_state == State::OpeningPos) {
        fut_leg_.side = Side::Sell;
        fut_leg_.offset = Offset::Open;
        spot_leg_.side = Side::Buy;
        spot_leg_.offset = Offset::None;
    } else if (target_state == State::ClosingPos) {
        fut_leg_.side = Side::Buy;
        fut_leg_.offset = (fut_distinguish_close_today_ && fpos && fpos->short_avail_pre() < fqty) ? Offset::CloseToday
                                                                                                   : Offset::Close;
        spot_leg_.side = Side::Sell;
        spot_leg_.offset = Offset::None;
    } else if (target_state == State::OpeningRev) {
        fut_leg_.side = Side::Buy;
        fut_leg_.offset = Offset::Open;
        spot_leg_.side = Side::Sell;
        spot_leg_.offset = Offset::None;
    } else {
        fut_leg_.side = Side::Sell;
        fut_leg_.offset = (fut_distinguish_close_today_ && fpos && fpos->long_avail_pre() < fqty) ? Offset::CloseToday
                                                                                                  : Offset::Close;
        spot_leg_.side = Side::Buy;
        spot_leg_.offset = Offset::None;
    }

    submit_leg(ctx, true, fut_leg_, price_offset_ticks_, now_ns);
    submit_leg(ctx, false, spot_leg_, price_offset_ticks_, now_ns);

    // Immediate single-leg rejection protection: cancel surviving working leg right away
    if (!fut_leg_.active && spot_leg_.active) {
        if (ctx.cancel_order(spot_leg_.local_id)) {
            spot_leg_.canceling = true;
            spot_leg_.chase_after_cancel = false;
        }
    } else if (fut_leg_.active && !spot_leg_.active) {
        if (ctx.cancel_order(fut_leg_.local_id)) {
            fut_leg_.canceling = true;
            fut_leg_.chase_after_cancel = false;
        }
    } else if (!fut_leg_.active && !spot_leg_.active) {
        check_completion(ctx);
    }
}

void IndexCashCarryArbi::submit_leg(IStrategyContext& ctx, bool is_fut, LegState& leg, int64_t offset_ticks,
                                    TimestampNs now_ns) noexcept {
    Qty rem = leg.remain();
    if (!is_fut) {
        // Round spot chase remainder to lot step
        rem = (rem / spot_lot_step_) * spot_lot_step_;
    }
    if (rem <= 0) return;

    const InstrumentId id = is_fut ? fut_id_ : spot_id_;
    const Price tick_sz = is_fut ? fut_tick_ : spot_tick_;
    const MarketTick* tk = ctx.last_tick(id);
    if (!tk || tk->bid_price0 <= 0 || tk->ask_price0 <= 0) return;

    const Price px = (leg.side == Side::Buy) ? (tk->ask_price0 + offset_ticks * tick_sz)
                                             : std::max(tick_sz, tk->bid_price0 - offset_ticks * tick_sz);

    OrderRequest req{};
    req.inst_id = id;
    req.side = leg.side;
    req.offset = leg.offset;
    req.order_type = OrderType::Limit;
    req.tif = order_tif_;
    req.biz_type = is_fut ? BusinessType::Future : BusinessType::Cash;
    req.price = px;
    req.qty = rem;

    const OrderId oid = ctx.send_order(req);
    if (oid != kInvalidOrderId) {
        leg.local_id = oid;
        leg.active = true;
        leg.canceling = false;
        leg.chase_after_cancel = false;
        leg.send_ns = now_ns;
    }
}

void IndexCashCarryArbi::on_trade(IStrategyContext& /*ctx*/, const TradeRecord& trd) {
    if (trd.local_id == fut_leg_.local_id) {
        fut_leg_.filled_qty += trd.qty;
    } else if (trd.local_id == spot_leg_.local_id) {
        spot_leg_.filled_qty += trd.qty;
    }
}

void IndexCashCarryArbi::on_order(IStrategyContext& ctx, const OrderRecord& ord) {
    if (!is_terminal_status(ord.status)) return;

    if (ord.local_id == fut_leg_.local_id) {
        handle_leg_terminal(ctx, true, ord);
    } else if (ord.local_id == spot_leg_.local_id) {
        handle_leg_terminal(ctx, false, ord);
    }
}

void IndexCashCarryArbi::handle_leg_terminal(IStrategyContext& ctx, bool is_fut, const OrderRecord& ord) noexcept {
    LegState& leg = is_fut ? fut_leg_ : spot_leg_;
    LegState& other = is_fut ? spot_leg_ : fut_leg_;
    leg.active = false;
    leg.canceling = false;

    const bool need_chase =
        leg.remain() > 0 && (leg.chase_after_cancel || other.filled_qty > 0) && leg.chase_count < max_chase_retries_;
    if (need_chase) {
        ++leg.chase_count;
        submit_leg(ctx, is_fut, leg, chase_offset_ticks_, ctx.now_ns());
        if (leg.active) return;
    }

    // If this leg died unfilled while the other leg is still working unfilled, cancel the other leg immediately
    if (leg.filled_qty == 0 && other.active && !other.canceling && other.filled_qty == 0) {
        if (ctx.cancel_order(other.local_id)) {
            other.canceling = true;
            other.chase_after_cancel = false;
        }
    }

    check_completion(ctx);
}

void IndexCashCarryArbi::check_completion(IStrategyContext& /*ctx*/) noexcept {
    if (fut_leg_.active || spot_leg_.active) return;

    const bool both_filled = (fut_leg_.filled_qty > 0 && spot_leg_.filled_qty > 0);
    if (state_ == State::OpeningPos) {
        if (both_filled) {
            ++holding_groups_;
            holding_fut_lots_ += fut_leg_.filled_qty;
            holding_spot_qty_ += spot_leg_.filled_qty;
            state_ = State::HoldingPos;
        } else {
            state_ = (holding_groups_ > 0) ? State::HoldingPos : State::Idle;
        }
    } else if (state_ == State::ClosingPos) {
        holding_fut_lots_ = std::max<Qty>(0, holding_fut_lots_ - fut_leg_.filled_qty);
        holding_spot_qty_ = std::max<Qty>(0, holding_spot_qty_ - spot_leg_.filled_qty);
        if (holding_fut_lots_ == 0 && holding_spot_qty_ == 0) {
            holding_groups_ = 0;
            state_ = State::Idle;
        } else {
            state_ = State::HoldingPos;
        }
    } else if (state_ == State::OpeningRev) {
        if (both_filled) {
            ++holding_groups_;
            holding_fut_lots_ += fut_leg_.filled_qty;
            holding_spot_qty_ += spot_leg_.filled_qty;
            state_ = State::HoldingRev;
        } else {
            state_ = (holding_groups_ > 0) ? State::HoldingRev : State::Idle;
        }
    } else if (state_ == State::ClosingRev) {
        holding_fut_lots_ = std::max<Qty>(0, holding_fut_lots_ - fut_leg_.filled_qty);
        holding_spot_qty_ = std::max<Qty>(0, holding_spot_qty_ - spot_leg_.filled_qty);
        if (holding_fut_lots_ == 0 && holding_spot_qty_ == 0) {
            holding_groups_ = 0;
            state_ = State::Idle;
        } else {
            state_ = State::HoldingRev;
        }
    }
    fut_leg_.reset();
    spot_leg_.reset();
}

void IndexCashCarryArbi::on_cancel_reject(IStrategyContext& /*ctx*/, OrderId local_id, RejectReason /*reason*/) {
    if (local_id == fut_leg_.local_id) fut_leg_.canceling = false;
    if (local_id == spot_leg_.local_id) spot_leg_.canceling = false;
}

void IndexCashCarryArbi::on_timer(IStrategyContext& ctx, TimestampNs now_ns) {
    if (state_ == State::Idle || state_ == State::HoldingPos || state_ == State::HoldingRev) return;

    auto check_leg = [&](LegState& leg, const LegState& other) {
        if (!leg.active || leg.canceling) return;
        if (now_ns - leg.send_ns < order_timeout_ns_) return;
        if (ctx.cancel_order(leg.local_id)) {
            leg.canceling = true;
            // Only chase after cancel if the opposite leg already filled (legging recovery)
            leg.chase_after_cancel = (other.filled_qty > 0);
        }
    };
    check_leg(fut_leg_, spot_leg_);
    check_leg(spot_leg_, fut_leg_);
}

}  // namespace qt
