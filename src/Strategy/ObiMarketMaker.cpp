#include "Strategy/ObiMarketMaker.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "Common/AsyncLogger.h"

namespace qt {

namespace {
constexpr int64_t kObiScale = 10'000LL;
constexpr int64_t kMilliTick = 1'000LL;
}  // namespace

bool ObiMarketMaker::on_init(IStrategyContext& ctx, const StrategyConfig& cfg) {
    const std::string sym = cfg.get_str("code", cfg.get_str("symbol", ""));
    inst_id_ = ctx.lookup_instrument(sym);
    const InstrumentMeta* meta = ctx.instrument(inst_id_);
    if (!meta) {
        QT_LOG_ERROR("MM", "Instrument not found: {}", sym);
        return false;
    }

    price_tick_ = meta->price_tick > 0 ? meta->price_tick : 100;
    lot_size_ = meta->lot_size > 0 ? meta->lot_size : 1;
    is_future_ = meta->is_future();
    is_t0_ = meta->is_t0;
    distinguish_close_today_ = meta->distinguish_close_today;

    depth_levels_ = static_cast<int>(std::clamp<int64_t>(cfg.get_i64("depth_levels", 5), 1, kBookDepth));
    order_lots_ = std::max<Qty>(lot_size_, cfg.get_i64("order_lots", lot_size_));
    max_inventory_ = std::max<Qty>(order_lots_, cfg.get_i64("max_inventory", order_lots_ * 3));
    base_half_spread_milli_ticks_ = static_cast<int64_t>(std::llround(cfg.get_double("base_half_spread_ticks", 1.0) * kMilliTick));
    obi_alpha_milli_ticks_ = static_cast<int64_t>(std::llround(cfg.get_double("obi_alpha_ticks", 0.8) * kMilliTick));
    inv_skew_milli_ticks_ = static_cast<int64_t>(std::llround(cfg.get_double("inv_skew_ticks", 0.6) * kMilliTick));
    toxic_obi_bps_ = static_cast<int64_t>(std::llround(cfg.get_double("toxic_obi_threshold", 0.70) * kObiScale));
    min_bbo_qty_ = std::max<Qty>(1, cfg.get_i64("min_bbo_qty", 1));
    requote_ticks_ = std::max<int64_t>(1, cfg.get_i64("requote_ticks", 1));
    min_quote_life_ns_ = cfg.get_i64("min_quote_life_ms", 300) * 1'000'000LL;
    cancel_timeout_ns_ = cfg.get_i64("cancel_timeout_ms", 1500) * 1'000'000LL;
    max_cancels_per_day_ = static_cast<int>(cfg.get_i64("max_cancels_per_day", 450));
    max_daily_loss_ = money_from_double(cfg.get_double("max_daily_loss", 20'000.0));
    use_lock_position_ = cfg.get_bool("use_lock_position", false);

    ctx.subscribe(inst_id_);
    QT_LOG_INFO("MM", "Initialized ObiMarketMaker on {} (id={}, tick={}, lots={}, max_inv={})",
                meta->symbol.c_str(), inst_id_, price_tick_, order_lots_, max_inventory_);
    return true;
}

int64_t ObiMarketMaker::compute_obi_bps(const MarketTick& tick) const noexcept {
    // Exponentially decaying level weights: 100, 60, 36, 22, 13, ...
    static constexpr int64_t kWeights[kBookDepth] = {100, 60, 36, 22, 13, 8, 5, 3, 2, 1};
    int64_t w_bid = 0;
    int64_t w_ask = 0;
    for (int i = 0; i < depth_levels_; ++i) {
        if (tick.bid_prices[i] > 0 && tick.bid_qtys[i] > 0) {
            w_bid += tick.bid_qtys[i] * kWeights[i];
        }
        if (tick.ask_prices[i] > 0 && tick.ask_qtys[i] > 0) {
            w_ask += tick.ask_qtys[i] * kWeights[i];
        }
    }
    const int64_t denom = w_bid + w_ask;
    if (denom <= 0) return 0;
    return ((w_bid - w_ask) * kObiScale) / denom;
}

void ObiMarketMaker::on_tick(IStrategyContext& ctx, const MarketTick& tick) {
    if (tick.inst_id != inst_id_) return;
    if (!ctx.is_gateway_ready(inst_id_)) return;

    const TimestampNs now_ns = ctx.now_ns();

    // 1. Daily loss circuit breaker -> cancel all quotes & flatten inventory
    if (max_daily_loss_ > 0 && ctx.daily_pnl() <= -max_daily_loss_) {
        if (!halted_) {
            halted_ = true;
            QT_LOG_ERROR("MM", "Circuit breaker triggered: daily_pnl={:.2f}", money_to_double(ctx.daily_pnl()));
            cancel_all_quotes(ctx, now_ns);
            flatten_inventory(ctx, tick);
        }
        return;
    }
    if (halted_) return;

    // 2. Limit-lock or thin BBO -> actively pull resting quotes (never leave naked quotes exposed!)
    if (tick.bid_price0 <= 0 || tick.ask_price0 <= 0 || tick.bid_price0 >= tick.ask_price0 ||
        tick.bid_qty0 < min_bbo_qty_ || tick.ask_qty0 < min_bbo_qty_) {
        cancel_all_quotes(ctx, now_ns);
        return;
    }

    const PositionState* pos = ctx.position(inst_id_);
    const Qty net_inv = pos ? pos->net_qty() : 0;

    // 3. Fair value + OBI alpha + linear inventory skew (pure integer arithmetic)
    const int64_t obi_bps = compute_obi_bps(tick);
    const Price mid_px = (tick.bid_price0 + tick.ask_price0) / 2;

    // alpha_offset = (obi_bps * obi_alpha_milli_ticks * price_tick) / (kObiScale * kMilliTick)
    const Price alpha_offset = static_cast<Price>(
        (static_cast<Int128>(obi_bps) * obi_alpha_milli_ticks_ * price_tick_) / (kObiScale * kMilliTick));
    const Qty inv_units = net_inv / order_lots_;
    const Price inv_skew = static_cast<Price>(
        (static_cast<Int128>(inv_units) * inv_skew_milli_ticks_ * price_tick_) / kMilliTick);
    const Price half_spread = static_cast<Price>(
        (static_cast<Int128>(base_half_spread_milli_ticks_) * price_tick_) / kMilliTick);

    const Price fair_px = mid_px + alpha_offset - inv_skew;
    Price target_bid = round_to_tick(fair_px - half_spread, price_tick_);
    Price target_ask = round_to_tick(fair_px + half_spread, price_tick_);

    // Keep quotes passive relative to market BBO
    if (target_bid >= tick.ask_price0) target_bid = tick.ask_price0 - price_tick_;
    if (target_ask <= tick.bid_price0) target_ask = tick.bid_price0 + price_tick_;
    if (target_bid >= target_ask) {
        target_bid = tick.bid_price0;
        target_ask = tick.ask_price0;
    }

    // Enforce anti-self-trade against currently active opposite quote!
    if (ask_quote_.active && target_bid >= ask_quote_.price) {
        target_bid = ask_quote_.price - price_tick_;
    }
    if (bid_quote_.active && target_ask <= bid_quote_.price) {
        target_ask = bid_quote_.price + price_tick_;
    }

    // Toxic flow detection
    const bool toxic_sell_flow = (obi_bps <= -toxic_obi_bps_);
    const bool toxic_buy_flow  = (obi_bps >= toxic_obi_bps_);

    // Inventory & A-share sellable bounds
    const Qty bid_room = max_inventory_ - net_inv;
    const Qty bid_qty = (bid_room >= order_lots_) ? order_lots_ : 0;

    Qty ask_qty = 0;
    if (is_future_) {
        const Qty ask_room = max_inventory_ + net_inv;
        ask_qty = (ask_room >= order_lots_) ? order_lots_ : 0;
    } else if (pos) {
        const Qty sellable = pos->long_avail_total(is_t0_);
        const Qty cap = std::min(sellable, max_inventory_ + net_inv);
        ask_qty = (cap >= order_lots_) ? order_lots_ : 0;
    }

    manage_side_quote(ctx, true, target_bid, bid_qty, toxic_sell_flow, now_ns);
    manage_side_quote(ctx, false, target_ask, ask_qty, toxic_buy_flow, now_ns);
}

void ObiMarketMaker::manage_side_quote(IStrategyContext& ctx,
                                       bool is_bid,
                                       Price target_px,
                                       Qty target_qty,
                                       bool toxic_pull,
                                       TimestampNs now_ns) noexcept {
    SideQuote& sq = is_bid ? bid_quote_ : ask_quote_;

    if (sq.cancel_pending) {
        return;  // Wait for terminal cancel confirmation before requoting
    }

    if (toxic_pull || target_qty <= 0 || target_px <= 0) {
        if (sq.active) {
            cancel_side(ctx, sq, now_ns);
        }
        return;
    }

    if (sq.active) {
        const Price diff = std::llabs(sq.price - target_px);
        const bool need_requote = diff >= requote_ticks_ * price_tick_;
        const bool aged_enough = (now_ns - sq.send_ns) >= min_quote_life_ns_;
        if (need_requote && aged_enough && cancels_today_ < max_cancels_per_day_) {
            cancel_side(ctx, sq, now_ns);
        }
        return;
    }

    // Submit fresh quote
    const OrderId oid = submit_side_order(ctx, is_bid, target_px, target_qty, TimeInForce::GFD);
    if (oid != kInvalidOrderId) {
        sq.local_id = oid;
        sq.price = target_px;
        sq.qty = target_qty;
        sq.send_ns = now_ns;
        sq.active = true;
        sq.cancel_pending = false;
    }
}

OrderId ObiMarketMaker::submit_side_order(IStrategyContext& ctx,
                                          bool is_bid,
                                          Price px,
                                          Qty qty,
                                          TimeInForce tif) noexcept {
    OrderRequest req{};
    req.inst_id = inst_id_;
    req.side = is_bid ? Side::Buy : Side::Sell;
    req.order_type = OrderType::Limit;
    req.tif = tif;
    req.price = px;
    req.qty = qty;

    if (!is_future_) {
        req.offset = Offset::None;
        req.biz_type = BusinessType::Cash;
    } else {
        req.biz_type = BusinessType::Future;
        const PositionState* pos = ctx.position(inst_id_);
        if (use_lock_position_ || !pos) {
            // If yesterday opposite position exists, release it first before opening lock
            if (pos && is_bid && pos->short_avail_pre() >= qty) {
                req.offset = distinguish_close_today_ ? Offset::CloseYesterday : Offset::Close;
            } else if (pos && !is_bid && pos->long_avail_pre() >= qty) {
                req.offset = distinguish_close_today_ ? Offset::CloseYesterday : Offset::Close;
            } else {
                req.offset = Offset::Open;
            }
        } else {
            if (is_bid) {
                if (pos->short_avail_pre() >= qty) {
                    req.offset = distinguish_close_today_ ? Offset::CloseYesterday : Offset::Close;
                } else if (pos->short_avail_today() >= qty) {
                    req.offset = distinguish_close_today_ ? Offset::CloseToday : Offset::Close;
                } else {
                    req.offset = Offset::Open;
                }
            } else {
                if (pos->long_avail_pre() >= qty) {
                    req.offset = distinguish_close_today_ ? Offset::CloseYesterday : Offset::Close;
                } else if (pos->long_avail_today(true) >= qty) {
                    req.offset = distinguish_close_today_ ? Offset::CloseToday : Offset::Close;
                } else {
                    req.offset = Offset::Open;
                }
            }
        }
    }

    RejectReason rr = RejectReason::None;
    return ctx.send_order(req, &rr);
}

void ObiMarketMaker::cancel_side(IStrategyContext& ctx, SideQuote& sq, TimestampNs now_ns) noexcept {
    if (!sq.active || sq.cancel_pending || sq.local_id == kInvalidOrderId) return;
    if (ctx.cancel_order(sq.local_id)) {
        sq.cancel_pending = true;
        sq.cancel_ns = now_ns;
        ++cancels_today_;
    }
}

void ObiMarketMaker::cancel_all_quotes(IStrategyContext& ctx, TimestampNs now_ns) noexcept {
    cancel_side(ctx, bid_quote_, now_ns);
    cancel_side(ctx, ask_quote_, now_ns);
}

void ObiMarketMaker::flatten_inventory(IStrategyContext& ctx, const MarketTick& tick) noexcept {
    const PositionState* pos = ctx.position(inst_id_);
    if (!pos) return;
    const Qty net = pos->net_qty();
    if (net > 0 && tick.bid_price0 > 0) {
        const Qty close_qty = is_future_ ? net : std::min(net, pos->long_avail_total(is_t0_));
        if (close_qty > 0) {
            submit_side_order(ctx, false, tick.bid_price0, close_qty, TimeInForce::FAK);
        }
    } else if (net < 0 && is_future_ && tick.ask_price0 > 0) {
        submit_side_order(ctx, true, tick.ask_price0, -net, TimeInForce::FAK);
    }
}

void ObiMarketMaker::on_order(IStrategyContext& /*ctx*/, const OrderRecord& ord) {
    if (ord.local_id == bid_quote_.local_id) {
        if (is_terminal_status(ord.status)) bid_quote_.reset();
    } else if (ord.local_id == ask_quote_.local_id) {
        if (is_terminal_status(ord.status)) ask_quote_.reset();
    }
}

void ObiMarketMaker::on_trade(IStrategyContext& /*ctx*/, const TradeRecord& /*trd*/) {
    // PositionManager is already updated before on_trade; zero logging on hot fill path.
}

void ObiMarketMaker::on_cancel_reject(IStrategyContext& /*ctx*/, OrderId local_id, RejectReason /*reason*/) {
    if (local_id == bid_quote_.local_id) bid_quote_.cancel_pending = false;
    if (local_id == ask_quote_.local_id) ask_quote_.cancel_pending = false;
}

void ObiMarketMaker::on_gateway_state(IStrategyContext& /*ctx*/, GatewayId /*gw_id*/, GatewayState state) {
    if (state == GatewayState::Disconnected) {
        bid_quote_.cancel_pending = false;
        ask_quote_.cancel_pending = false;
    }
}

void ObiMarketMaker::on_timer(IStrategyContext& ctx, TimestampNs now_ns) {
    // Recover from lost cancel acks after timeout
    auto check_timeout = [&](SideQuote& sq) {
        if (sq.active && sq.cancel_pending && (now_ns - sq.cancel_ns) >= cancel_timeout_ns_) {
            const OrderRecord* ord = ctx.order(sq.local_id);
            if (!ord || !ord->is_active()) {
                sq.reset();
            } else {
                sq.cancel_pending = false;
                cancel_side(ctx, sq, now_ns);
            }
        }
    };
    check_timeout(bid_quote_);
    check_timeout(ask_quote_);
}

}  // namespace qt
