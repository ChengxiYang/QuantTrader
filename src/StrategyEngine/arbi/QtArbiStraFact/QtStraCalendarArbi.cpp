#include "QtStraCalendarArbi.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "Includes/IHftStraCtx.h"
#include "Includes/QtContractInfo.hpp"
#include "Includes/QtDataDef.hpp"
#include "Includes/QtConfig.hpp"

extern const char* FACT_NAME;

namespace {
constexpr double kQtyEps = 1e-6;

inline const char* spreadStateStr(uint8_t s) noexcept {
    switch (s) {
        case 0:
            return "IDLE";
        case 1:
            return "QUOTING_SHORT_SPREAD";
        case 2:
            return "QUOTING_LONG_SPREAD";
        case 3:
            return "HEDGING_SHORT_SPREAD";
        case 4:
            return "HEDGING_LONG_SPREAD";
        case 5:
            return "HOLDING_SHORT_SPREAD";
        case 6:
            return "HOLDING_LONG_SPREAD";
        case 7:
            return "CLOSING_SHORT_SPREAD";
        case 8:
            return "CLOSING_LONG_SPREAD";
        default:
            return "UNKNOWN";
    }
}
}  // namespace

QtStraCalendarArbi::QtStraCalendarArbi(const char* id)
    : HftStrategy(id),
      _maker_taker_mode(true),
      _use_dynamic_ema(true),
      _fair_spread_pts(0.0),
      _ema_alpha(0.02),
      _warmup_ticks(30),
      _open_spread_pts(1.6),
      _close_spread_pts(0.4),
      _lots(1.0),
      _price_tick(0.2),
      _min_bbo_qty(1.0),
      _hedge_offset_ticks(2),
      _chase_offset_ticks(4),
      _requote_ticks(1),
      _hedge_order_flag(HFT_OrderFlag_Nor),
      _min_quote_life_ms(500),
      _max_quote_lag_ms(1000),
      _order_timeout_ms(2000),
      _max_chase_retries(3),
      _max_cancels_per_day(400),
      _use_lock_position(true),
      _ctx(nullptr),
      _state(SpreadState::IDLE),
      _channel_ready(false),
      _ema_spread(0.0),
      _ema_samples(0),
      _holding_lots(0.0),
      _last_tick_ms(0),
      _hedge_start_ms(0),
      _cancel_count(0) {}

QtStraCalendarArbi::~QtStraCalendarArbi() {}

const char* QtStraCalendarArbi::getName() { return "CalendarSpreadArbi"; }

const char* QtStraCalendarArbi::getFactName() { return FACT_NAME; }

bool QtStraCalendarArbi::init(const HftStrategyConfig& cfg) {
    _near_code = cfg.getString("near_code");
    _far_code = cfg.getString("far_code");
    if (_near_code.empty() || _far_code.empty()) return false;

    if (cfg.has("maker_taker_mode")) _maker_taker_mode = cfg.getBool("maker_taker_mode", _maker_taker_mode);
    if (cfg.has("use_dynamic_ema")) _use_dynamic_ema = cfg.getBool("use_dynamic_ema", _use_dynamic_ema);
    if (cfg.has("fair_spread_pts")) _fair_spread_pts = cfg.getDouble("fair_spread_pts", _fair_spread_pts);
    if (cfg.has("ema_alpha")) _ema_alpha = cfg.getDouble("ema_alpha", _ema_alpha);
    if (cfg.has("warmup_ticks")) _warmup_ticks = cfg.getUInt32("warmup_ticks", _warmup_ticks);
    if (cfg.has("open_spread_pts")) _open_spread_pts = cfg.getDouble("open_spread_pts", _open_spread_pts);
    if (cfg.has("close_spread_pts")) _close_spread_pts = cfg.getDouble("close_spread_pts", _close_spread_pts);
    if (cfg.has("lots")) _lots = cfg.getDouble("lots", _lots);
    if (cfg.has("min_bbo_qty")) _min_bbo_qty = cfg.getDouble("min_bbo_qty", _min_bbo_qty);
    if (cfg.has("hedge_offset_ticks")) _hedge_offset_ticks = cfg.getInt32("hedge_offset_ticks", _hedge_offset_ticks);
    if (cfg.has("chase_offset_ticks")) _chase_offset_ticks = cfg.getInt32("chase_offset_ticks", _chase_offset_ticks);
    if (cfg.has("requote_ticks")) _requote_ticks = cfg.getInt32("requote_ticks", _requote_ticks);
    if (cfg.has("hedge_order_flag")) _hedge_order_flag = cfg.getInt32("hedge_order_flag", _hedge_order_flag);
    if (cfg.has("min_quote_life_ms")) _min_quote_life_ms = cfg.getUInt32("min_quote_life_ms", _min_quote_life_ms);
    if (cfg.has("max_quote_lag_ms")) _max_quote_lag_ms = cfg.getUInt32("max_quote_lag_ms", _max_quote_lag_ms);
    if (cfg.has("order_timeout_ms")) _order_timeout_ms = cfg.getUInt32("order_timeout_ms", _order_timeout_ms);
    if (cfg.has("max_chase_retries")) _max_chase_retries = cfg.getUInt32("max_chase_retries", _max_chase_retries);
    if (cfg.has("max_cancels_per_day")) _max_cancels_per_day = cfg.getUInt32("max_cancels_per_day", _max_cancels_per_day);
    if (cfg.has("use_lock_position")) _use_lock_position = cfg.getBool("use_lock_position", _use_lock_position);

    if (_lots <= 0.0) _lots = 1.0;
    if (_ema_alpha <= 0.0 || _ema_alpha > 1.0) _ema_alpha = 0.02;
    if (_requote_ticks < 1) _requote_ticks = 1;

    return true;
}

void QtStraCalendarArbi::on_init(IHftStraCtx* ctx) {
    _ctx = ctx;
    if (ctx == nullptr) return;

    WTSCommodityInfo* comm = ctx->stra_get_comminfo(_near_code.c_str());
    if (comm != nullptr && comm->getPriceTick() > 0.0) {
        _price_tick = comm->getPriceTick();
    }

    ctx->stra_sub_ticks(_near_code.c_str());
    ctx->stra_sub_ticks(_far_code.c_str());

    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "[CalendarSpreadArbi:%s] initialized near=%s far=%s mode=%s tick=%.3f open=%.2f close=%.2f lock=%s",
                  id(), _near_code.c_str(), _far_code.c_str(), _maker_taker_mode ? "maker-taker" : "active-active",
                  _price_tick, _open_spread_pts, _close_spread_pts, _use_lock_position ? "on" : "off");
    ctx->stra_log_info(buf);
}

void QtStraCalendarArbi::on_session_begin(IHftStraCtx* ctx, uint32_t uTDate) {
    _near_quote.valid = false;
    _far_quote.valid = false;
    _cancel_count = 0;
    if (ctx != nullptr) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "[CalendarSpreadArbi:%s] session begin date=%u state=%s", id(), uTDate,
                      spreadStateStr(static_cast<uint8_t>(_state)));
        ctx->stra_log_info(buf);
    }
}

void QtStraCalendarArbi::on_session_end(IHftStraCtx* ctx, uint32_t uTDate) {
    cancelWorkingOrders(ctx);
    if (ctx != nullptr) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "[CalendarSpreadArbi:%s] session end date=%u cancels=%u", id(), uTDate,
                      _cancel_count);
        ctx->stra_log_info(buf);
    }
}

void QtStraCalendarArbi::on_channel_ready(IHftStraCtx* ctx) {
    _channel_ready = true;
    if (ctx != nullptr) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "[CalendarSpreadArbi:%s] trade channel ready", id());
        ctx->stra_log_info(buf);
    }
}

void QtStraCalendarArbi::on_channel_lost(IHftStraCtx* ctx) {
    _channel_ready = false;
    if (ctx != nullptr) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "[CalendarSpreadArbi:%s] trade channel lost, quoting paused", id());
        ctx->stra_log_warn(buf);
    }
}

uint64_t QtStraCalendarArbi::encodeTimeMs(uint32_t actionDate, uint32_t actionTime) noexcept {
    const uint64_t ms = actionTime % 1000U;
    const uint64_t sec = (actionTime / 1000U) % 100U;
    const uint64_t min = (actionTime / 100000U) % 100U;
    const uint64_t hour = actionTime / 10000000U;
    const uint64_t dayMs = ((hour * 60ULL + min) * 60ULL + sec) * 1000ULL + ms;
    return static_cast<uint64_t>(actionDate) * 86400000ULL + dayMs;
}

double QtStraCalendarArbi::roundToTick(double price, double tick, bool roundUp) noexcept {
    if (tick <= 0.0 || price <= 0.0) return price;
    const double steps = price / tick;
    const double rounded = roundUp ? std::ceil(steps - 1e-9) : std::floor(steps + 1e-9);
    return rounded * tick;
}

bool QtStraCalendarArbi::isQuoteFresh() const noexcept {
    if (!_near_quote.valid || !_far_quote.valid) return false;
    const uint64_t lag = (_near_quote.time_ms >= _far_quote.time_ms) ? (_near_quote.time_ms - _far_quote.time_ms)
                                                                     : (_far_quote.time_ms - _near_quote.time_ms);
    return lag <= static_cast<uint64_t>(_max_quote_lag_ms);
}

double QtStraCalendarArbi::getSpreadAnchor() const noexcept {
    return _use_dynamic_ema ? _ema_spread : _fair_spread_pts;
}

void QtStraCalendarArbi::updateSpreadEma() noexcept {
    if (!isQuoteFresh()) return;
    const double nearMid = 0.5 * (_near_quote.bid1 + _near_quote.ask1);
    const double farMid = 0.5 * (_far_quote.bid1 + _far_quote.ask1);
    const double midSpread = farMid - nearMid;
    if (_ema_samples == 0) {
        _ema_spread = midSpread;
    } else {
        _ema_spread = _ema_alpha * midSpread + (1.0 - _ema_alpha) * _ema_spread;
    }
    _ema_samples++;
}

uint32_t QtStraCalendarArbi::submitFutureOrder(IHftStraCtx* ctx, const std::string& code, bool isBuy, bool isOpen,
                                               double price, double qty, const char* tag, int flag) {
    if (ctx == nullptr || qty <= kQtyEps || price <= 0.0) return 0U;
    // 锁仓模式下，平仓改为开立反向新仓，避免触发中金所 10 倍平今手续费
    const bool effectiveOpen = isOpen || _use_lock_position;
    if (isBuy) {
        return effectiveOpen ? ctx->stra_enter_long(code.c_str(), price, qty, tag, flag)
                             : ctx->stra_exit_short(code.c_str(), price, qty, tag, false, flag);
    }
    return effectiveOpen ? ctx->stra_enter_short(code.c_str(), price, qty, tag, flag)
                         : ctx->stra_exit_long(code.c_str(), price, qty, tag, false, flag);
}

void QtStraCalendarArbi::on_tick(IHftStraCtx* ctx, const char* code, QTTickData* newTick) {
    if (ctx == nullptr || code == nullptr || newTick == nullptr) return;

    QuoteSnap* snap = nullptr;
    if (std::strcmp(code, _near_code.c_str()) == 0) {
        snap = &_near_quote;
    } else if (std::strcmp(code, _far_code.c_str()) == 0) {
        snap = &_far_quote;
    } else {
        return;
    }

    snap->last_price = newTick->price();
    snap->bid1 = newTick->bidprice(0) > 0.0 ? newTick->bidprice(0) : newTick->price();
    snap->ask1 = newTick->askprice(0) > 0.0 ? newTick->askprice(0) : newTick->price();
    snap->bid1_qty = newTick->bidqty(0);
    snap->ask1_qty = newTick->askqty(0);
    snap->action_date = newTick->actiondate();
    snap->action_time = newTick->actiontime();
    snap->time_ms = encodeTimeMs(snap->action_date, snap->action_time);
    snap->valid = (snap->bid1 > 0.0 && snap->ask1 > 0.0);

    if (snap->time_ms > _last_tick_ms) _last_tick_ms = snap->time_ms;

    updateSpreadEma();
    if (!_channel_ready || !isQuoteFresh()) return;
    if (_use_dynamic_ema && _ema_samples < _warmup_ticks) return;

    // 处于对冲或平仓在途态时，检查瘸腿超时追单
    if (_state == SpreadState::HEDGING_SHORT_SPREAD || _state == SpreadState::HEDGING_LONG_SPREAD ||
        _state == SpreadState::CLOSING_SHORT_SPREAD || _state == SpreadState::CLOSING_LONG_SPREAD) {
        checkHedgeTimeout(ctx, _last_tick_ms);
        return;
    }

    if (_maker_taker_mode) {
        onTickMakerTaker(ctx);
    } else {
        onTickActiveActive(ctx);
    }
}

void QtStraCalendarArbi::onTickMakerTaker(IHftStraCtx* ctx) {
    const double anchor = getSpreadAnchor();
    const double shortExecSpread = (_far_quote.bid1 - _near_quote.ask1) - anchor;
    const double longExecSpread = (_far_quote.ask1 - _near_quote.bid1) - anchor;

    if (_state == SpreadState::IDLE || _state == SpreadState::QUOTING_SHORT_SPREAD ||
        _state == SpreadState::QUOTING_LONG_SPREAD) {
        // 1. 远月买一已直接击穿空价差阈值 -> 直接双腿主动锁定
        if (shortExecSpread >= _open_spread_pts && _near_quote.ask1_qty >= _min_bbo_qty) {
            if (_state != SpreadState::IDLE) cancelWorkingOrders(ctx);
            dispatchActivePair(ctx, SpreadState::HEDGING_SHORT_SPREAD, false, true, _lots);
            return;
        }
        // 2. 远月卖一已直接击穿多价差阈值 -> 直接双腿主动锁定
        if (longExecSpread <= -_open_spread_pts && _near_quote.bid1_qty >= _min_bbo_qty) {
            if (_state != SpreadState::IDLE) cancelWorkingOrders(ctx);
            dispatchActivePair(ctx, SpreadState::HEDGING_LONG_SPREAD, true, true, _lots);
            return;
        }

        // 3. 否则在远月较优方向被动挂单（谁更接近触发阈值挂哪边）
        const double distToShort = _open_spread_pts - shortExecSpread;
        const double distToLong = _open_spread_pts + longExecSpread;
        if (distToShort <= distToLong) {
            // 远月挂卖单：至少满足 near_ask1 + anchor + open_spread_pts，且不低于 far_bid1 + tick（确保被动挂单）
            double rawPx = _near_quote.ask1 + anchor + _open_spread_pts;
            const double minPassiveAsk = _far_quote.bid1 + _price_tick;
            if (rawPx < minPassiveAsk) rawPx = minPassiveAsk;
            const double targetPx = roundToTick(rawPx, _price_tick, true);
            manageMakerQuote(ctx, SpreadState::QUOTING_SHORT_SPREAD, false, targetPx);
        } else {
            double rawPx = _near_quote.bid1 + anchor - _open_spread_pts;
            const double maxPassiveBid = _far_quote.ask1 - _price_tick;
            if (rawPx > maxPassiveBid) rawPx = maxPassiveBid;
            const double targetPx = roundToTick(rawPx, _price_tick, false);
            manageMakerQuote(ctx, SpreadState::QUOTING_LONG_SPREAD, true, targetPx);
        }
    } else if (_state == SpreadState::HOLDING_SHORT_SPREAD) {
        // 平空价差（买远月 + 卖近月）：当可成交价差回归至 close_spread_pts 以下
        if (longExecSpread <= _close_spread_pts && _near_quote.bid1_qty >= _min_bbo_qty) {
            dispatchActivePair(ctx, SpreadState::CLOSING_SHORT_SPREAD, true, false, _holding_lots);
        }
    } else if (_state == SpreadState::HOLDING_LONG_SPREAD) {
        // 平多价差（卖远月 + 买近月）：当可成交价差回归至 -close_spread_pts 以上
        if (shortExecSpread >= -_close_spread_pts && _near_quote.ask1_qty >= _min_bbo_qty) {
            dispatchActivePair(ctx, SpreadState::CLOSING_LONG_SPREAD, false, false, _holding_lots);
        }
    }
}

void QtStraCalendarArbi::onTickActiveActive(IHftStraCtx* ctx) {
    const double anchor = getSpreadAnchor();
    const double shortExecSpread = (_far_quote.bid1 - _near_quote.ask1) - anchor;
    const double longExecSpread = (_far_quote.ask1 - _near_quote.bid1) - anchor;

    if (_state == SpreadState::IDLE) {
        if (shortExecSpread >= _open_spread_pts && _near_quote.ask1_qty >= _min_bbo_qty) {
            dispatchActivePair(ctx, SpreadState::HEDGING_SHORT_SPREAD, false, true, _lots);
        } else if (longExecSpread <= -_open_spread_pts && _near_quote.bid1_qty >= _min_bbo_qty) {
            dispatchActivePair(ctx, SpreadState::HEDGING_LONG_SPREAD, true, true, _lots);
        }
    } else if (_state == SpreadState::HOLDING_SHORT_SPREAD) {
        if (longExecSpread <= _close_spread_pts && _near_quote.bid1_qty >= _min_bbo_qty) {
            dispatchActivePair(ctx, SpreadState::CLOSING_SHORT_SPREAD, true, false, _holding_lots);
        }
    } else if (_state == SpreadState::HOLDING_LONG_SPREAD) {
        if (shortExecSpread >= -_close_spread_pts && _near_quote.ask1_qty >= _min_bbo_qty) {
            dispatchActivePair(ctx, SpreadState::CLOSING_LONG_SPREAD, false, false, _holding_lots);
        }
    }
}

void QtStraCalendarArbi::manageMakerQuote(IHftStraCtx* ctx, SpreadState quoteState, bool farIsBuy, double targetFarPx) {
    if (targetFarPx <= 0.0) return;

    if (_far_order.active) {
        const bool sameSide = (_state == quoteState);
        const double diff = std::fabs(targetFarPx - _far_order.price);
        const bool lifeExpired = (_last_tick_ms >= _far_order.send_ms) &&
                                 (_last_tick_ms - _far_order.send_ms >= static_cast<uint64_t>(_min_quote_life_ms));
        if (sameSide && diff < static_cast<double>(_requote_ticks) * _price_tick - 1e-9) {
            return;
        }
        if (!lifeExpired || _cancel_count >= _max_cancels_per_day) {
            return;
        }
        if (ctx->stra_cancel(_far_order.localid)) {
            _cancel_count++;
            _far_order.active = false;
        }
        return;
    }

    resetOrders();
    const uint32_t oid = submitFutureOrder(ctx, _far_code, farIsBuy, true, targetFarPx, _lots,
                                           farIsBuy ? "cal_maker_far_buy" : "cal_maker_far_sell", HFT_OrderFlag_Nor);
    if (oid != 0U) {
        const SpreadState prev = _state;
        _state = quoteState;
        _far_order.localid = oid;
        _far_order.price = targetFarPx;
        _far_order.target_qty = _lots;
        _far_order.is_buy = farIsBuy;
        _far_order.active = true;
        _far_order.send_ms = _last_tick_ms;
        if (prev != _state) logTransition(ctx, prev, _state, "maker_far_quoted");
    }
}

void QtStraCalendarArbi::triggerNearHedge(IHftStraCtx* ctx, bool nearIsBuy, bool isOpen, double qty) {
    const double offset = static_cast<double>(_hedge_offset_ticks) * _price_tick;
    const double nearPx = nearIsBuy ? roundToTick(_near_quote.ask1 + offset, _price_tick, true)
                                    : roundToTick(_near_quote.bid1 - offset, _price_tick, false);
    const uint32_t oid =
        submitFutureOrder(ctx, _near_code, nearIsBuy, isOpen, nearPx, qty, "cal_taker_near_hedge", _hedge_order_flag);
    _near_order.localid = oid;
    _near_order.price = nearPx;
    _near_order.target_qty = qty;
    _near_order.is_buy = nearIsBuy;
    _near_order.active = (oid != 0U);
    _near_order.send_ms = _last_tick_ms;
    _hedge_start_ms = _last_tick_ms;
}

void QtStraCalendarArbi::dispatchActivePair(IHftStraCtx* ctx, SpreadState targetState, bool farIsBuy, bool isOpen,
                                            double qty) {
    resetOrders();
    const SpreadState prev = _state;
    _state = targetState;
    _hedge_start_ms = _last_tick_ms;

    const double offset = static_cast<double>(_hedge_offset_ticks) * _price_tick;
    const double farPx = farIsBuy ? roundToTick(_far_quote.ask1 + offset, _price_tick, true)
                                  : roundToTick(_far_quote.bid1 - offset, _price_tick, false);
    const bool nearIsBuy = !farIsBuy;
    const double nearPx = nearIsBuy ? roundToTick(_near_quote.ask1 + offset, _price_tick, true)
                                    : roundToTick(_near_quote.bid1 - offset, _price_tick, false);

    const uint32_t farOid = submitFutureOrder(ctx, _far_code, farIsBuy, isOpen, farPx, qty, "cal_pair_far", _hedge_order_flag);
    const uint32_t nearOid =
        submitFutureOrder(ctx, _near_code, nearIsBuy, isOpen, nearPx, qty, "cal_pair_near", _hedge_order_flag);

    _far_order.localid = farOid;
    _far_order.price = farPx;
    _far_order.target_qty = qty;
    _far_order.is_buy = farIsBuy;
    _far_order.active = (farOid != 0U);
    _far_order.send_ms = _last_tick_ms;

    _near_order.localid = nearOid;
    _near_order.price = nearPx;
    _near_order.target_qty = qty;
    _near_order.is_buy = nearIsBuy;
    _near_order.active = (nearOid != 0U);
    _near_order.send_ms = _last_tick_ms;

    if (farOid == 0U && nearOid == 0U) {
        _state = prev;
        return;
    }
    logTransition(ctx, prev, _state, "active_pair_dispatched");
}

void QtStraCalendarArbi::on_trade(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double vol,
                                  double price, const char* userTag) {
    (void)stdCode;
    (void)isBuy;
    (void)price;
    (void)userTag;

    if (localid != 0U && localid == _far_order.localid) {
        _far_order.filled_qty += vol;
        if (_far_order.filled_qty + kQtyEps >= _far_order.target_qty) {
            _far_order.active = false;
        }
        // Maker-Taker 路径：远月被动单成交瞬间，立即在近月对冲！
        if (_state == SpreadState::QUOTING_SHORT_SPREAD) {
            const SpreadState prev = _state;
            _state = SpreadState::HEDGING_SHORT_SPREAD;
            logTransition(ctx, prev, _state, "maker_far_filled_hedging_near");
            triggerNearHedge(ctx, true, true, vol);
            return;
        }
        if (_state == SpreadState::QUOTING_LONG_SPREAD) {
            const SpreadState prev = _state;
            _state = SpreadState::HEDGING_LONG_SPREAD;
            logTransition(ctx, prev, _state, "maker_far_filled_hedging_near");
            triggerNearHedge(ctx, false, true, vol);
            return;
        }
        finalizeIfCompleted(ctx);
    } else if (localid != 0U && localid == _near_order.localid) {
        _near_order.filled_qty += vol;
        if (_near_order.filled_qty + kQtyEps >= _near_order.target_qty) {
            _near_order.active = false;
        }
        finalizeIfCompleted(ctx);
    }
}

void QtStraCalendarArbi::on_order(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double totalQty,
                                  double leftQty, double price, bool isCanceled, const char* userTag) {
    (void)stdCode;
    (void)isBuy;
    (void)totalQty;
    (void)price;
    (void)userTag;

    if (localid != 0U && localid == _far_order.localid) {
        if (leftQty <= kQtyEps || isCanceled) _far_order.active = false;
        if (isCanceled && (_state == SpreadState::QUOTING_SHORT_SPREAD || _state == SpreadState::QUOTING_LONG_SPREAD) &&
            _far_order.filled_qty <= kQtyEps) {
            _state = SpreadState::IDLE;
            resetOrders();
            return;
        }
        finalizeIfCompleted(ctx);
    } else if (localid != 0U && localid == _near_order.localid) {
        if (leftQty <= kQtyEps || isCanceled) _near_order.active = false;
        finalizeIfCompleted(ctx);
    }
}

void QtStraCalendarArbi::on_entrust(uint32_t localid, bool bSuccess, const char* message, const char* userTag) {
    (void)userTag;
    if (bSuccess) return;

    if (localid != 0U && localid == _far_order.localid) _far_order.active = false;
    if (localid != 0U && localid == _near_order.localid) _near_order.active = false;

    if (_ctx != nullptr) {
        char buf[200];
        std::snprintf(buf, sizeof(buf), "[CalendarSpreadArbi:%s] order %u rejected: %s", id(), localid,
                      message ? message : "");
        _ctx->stra_log_error(buf);
        finalizeIfCompleted(_ctx);
    }
}

void QtStraCalendarArbi::checkHedgeTimeout(IHftStraCtx* ctx, uint64_t nowMs) {
    if (_hedge_start_ms == 0 || nowMs <= _hedge_start_ms) return;
    if (nowMs - _hedge_start_ms < static_cast<uint64_t>(_order_timeout_ms)) return;

    const bool farDone = (_far_order.filled_qty + kQtyEps >= _far_order.target_qty);
    const bool nearDone = (_near_order.filled_qty + kQtyEps >= _near_order.target_qty);

    if (farDone && !nearDone) {
        if (_near_order.active && _near_order.localid != 0U && ctx->stra_cancel(_near_order.localid)) {
            _cancel_count++;
            _near_order.active = false;
        }
        chaseLeg(ctx, true, nowMs);
    } else if (nearDone && !farDone) {
        if (_far_order.active && _far_order.localid != 0U && ctx->stra_cancel(_far_order.localid)) {
            _cancel_count++;
            _far_order.active = false;
        }
        chaseLeg(ctx, false, nowMs);
    } else if (!farDone && !nearDone) {
        cancelWorkingOrders(ctx);
        if (_far_order.filled_qty > kQtyEps || _near_order.filled_qty > kQtyEps) {
            if (!nearDone) chaseLeg(ctx, true, nowMs);
            if (!farDone) chaseLeg(ctx, false, nowMs);
        } else {
            finalizeIfCompleted(ctx);
        }
    }
}

void QtStraCalendarArbi::chaseLeg(IHftStraCtx* ctx, bool isNearLeg, uint64_t nowMs) {
    LegOrder& leg = isNearLeg ? _near_order : _far_order;
    const double remain = leg.target_qty - leg.filled_qty;
    if (remain <= kQtyEps) return;

    if (leg.chase_count >= _max_chase_retries) {
        char err[200];
        std::snprintf(err, sizeof(err), "[CalendarSpreadArbi:%s] LEGGING ALERT %s leg retries exhausted remain=%.0f",
                      id(), isNearLeg ? "NEAR" : "FAR", remain);
        ctx->stra_log_error(err);
        _hedge_start_ms = nowMs;
        return;
    }

    leg.chase_count++;
    _hedge_start_ms = nowMs;

    const QuoteSnap& q = isNearLeg ? _near_quote : _far_quote;
    const double offset = static_cast<double>(_chase_offset_ticks) * _price_tick;
    const double px = leg.is_buy ? roundToTick(q.ask1 + offset, _price_tick, true)
                                 : roundToTick(q.bid1 - offset, _price_tick, false);
    const bool isOpen = (_state == SpreadState::HEDGING_SHORT_SPREAD || _state == SpreadState::HEDGING_LONG_SPREAD);
    const uint32_t oid = submitFutureOrder(ctx, isNearLeg ? _near_code : _far_code, leg.is_buy, isOpen, px, remain,
                                           "cal_chase", _hedge_order_flag);
    leg.localid = oid;
    leg.price = px;
    leg.active = (oid != 0U);
    leg.send_ms = nowMs;

    char msg[180];
    std::snprintf(msg, sizeof(msg), "[CalendarSpreadArbi:%s] chase %s leg attempt=%u/%u px=%.2f remain=%.0f oid=%u", id(),
                  isNearLeg ? "NEAR" : "FAR", leg.chase_count, _max_chase_retries, px, remain, oid);
    ctx->stra_log_warn(msg);
}

void QtStraCalendarArbi::finalizeIfCompleted(IHftStraCtx* ctx) {
    const bool farDone = (_far_order.target_qty > kQtyEps && _far_order.filled_qty + kQtyEps >= _far_order.target_qty);
    const bool nearDone =
        (_near_order.target_qty > kQtyEps && _near_order.filled_qty + kQtyEps >= _near_order.target_qty);

    if (farDone && nearDone) {
        const SpreadState prev = _state;
        if (_state == SpreadState::HEDGING_SHORT_SPREAD) {
            _holding_lots = _far_order.filled_qty;
            _state = SpreadState::HOLDING_SHORT_SPREAD;
        } else if (_state == SpreadState::HEDGING_LONG_SPREAD) {
            _holding_lots = _far_order.filled_qty;
            _state = SpreadState::HOLDING_LONG_SPREAD;
        } else if (_state == SpreadState::CLOSING_SHORT_SPREAD || _state == SpreadState::CLOSING_LONG_SPREAD) {
            _holding_lots = 0.0;
            _state = SpreadState::IDLE;
        }
        resetOrders();
        logTransition(ctx, prev, _state, "both_legs_completed");
        return;
    }

    if (!_far_order.active && !_near_order.active && _far_order.filled_qty <= kQtyEps &&
        _near_order.filled_qty <= kQtyEps) {
        const SpreadState prev = _state;
        if (_state == SpreadState::HEDGING_SHORT_SPREAD || _state == SpreadState::HEDGING_LONG_SPREAD ||
            _state == SpreadState::QUOTING_SHORT_SPREAD || _state == SpreadState::QUOTING_LONG_SPREAD) {
            _state = SpreadState::IDLE;
        } else if (_state == SpreadState::CLOSING_SHORT_SPREAD) {
            _state = SpreadState::HOLDING_SHORT_SPREAD;
        } else if (_state == SpreadState::CLOSING_LONG_SPREAD) {
            _state = SpreadState::HOLDING_LONG_SPREAD;
        }
        resetOrders();
        if (prev != _state) logTransition(ctx, prev, _state, "unfilled_reverted");
    }
}

void QtStraCalendarArbi::cancelWorkingOrders(IHftStraCtx* ctx) {
    if (ctx == nullptr) return;
    if (_far_order.active && _far_order.localid != 0U) {
        if (ctx->stra_cancel(_far_order.localid)) _cancel_count++;
        _far_order.active = false;
    }
    if (_near_order.active && _near_order.localid != 0U) {
        if (ctx->stra_cancel(_near_order.localid)) _cancel_count++;
        _near_order.active = false;
    }
}

void QtStraCalendarArbi::resetOrders() noexcept {
    _near_order = LegOrder{};
    _far_order = LegOrder{};
    _hedge_start_ms = 0;
}

void QtStraCalendarArbi::logTransition(IHftStraCtx* ctx, SpreadState from, SpreadState to, const char* reason) {
    if (ctx == nullptr) return;
    char buf[200];
    std::snprintf(buf, sizeof(buf), "[CalendarSpreadArbi:%s] state %s -> %s (%s) hold=%.0f", id(),
                  spreadStateStr(static_cast<uint8_t>(from)), spreadStateStr(static_cast<uint8_t>(to)),
                  reason ? reason : "", _holding_lots);
    ctx->stra_log_info(buf);
}
