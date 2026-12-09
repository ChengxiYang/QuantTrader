#include "QtStraIndexArbi.h"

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

inline const char* stateToStr(uint8_t s) noexcept {
    switch (s) {
        case 0:
            return "IDLE";
        case 1:
            return "OPENING_POS";
        case 2:
            return "HOLDING_POS";
        case 3:
            return "CLOSING_POS";
        case 4:
            return "OPENING_REV";
        case 5:
            return "HOLDING_REV";
        case 6:
            return "CLOSING_REV";
        default:
            return "UNKNOWN";
    }
}
}  // namespace

QtStraIndexArbi::QtStraIndexArbi(const char* id)
    : HftStrategy(id),
      _spot_scale(1000.0),
      _fair_basis_pts(0.0),
      _open_basis_pts(15.0),
      _close_basis_pts(3.0),
      _allow_reverse(false),
      _rev_open_basis_pts(-25.0),
      _rev_close_basis_pts(-5.0),
      _fut_lots(1.0),
      _spot_qty_fixed(0.0),
      _spot_lot_step(100.0),
      _fut_vol_scale(300.0),
      _fut_price_tick(0.2),
      _spot_price_tick(0.001),
      _min_bbo_qty(1.0),
      _price_offset_ticks(1),
      _chase_offset_ticks(3),
      _order_flag(HFT_OrderFlag_Nor),
      _max_groups(1),
      _max_quote_lag_ms(1000),
      _order_timeout_ms(3000),
      _max_chase_retries(3),
      _t_plus_1_spot(true),
      _ctx(nullptr),
      _state(ArbiState::IDLE),
      _channel_ready(false),
      _holding_groups(0),
      _holding_fut_lots(0.0),
      _holding_spot_qty(0.0),
      _leg_start_ms(0),
      _last_tick_ms(0) {}

QtStraIndexArbi::~QtStraIndexArbi() {}

const char* QtStraIndexArbi::getName() { return "IndexCashCarryArbi"; }

const char* QtStraIndexArbi::getFactName() { return FACT_NAME; }

bool QtStraIndexArbi::init(const HftStrategyConfig& cfg) {
    _fut_code = cfg.getString("fut_code");
    _spot_code = cfg.getString("spot_code");
    if (_fut_code.empty() || _spot_code.empty()) return false;

    if (cfg.has("spot_scale")) _spot_scale = cfg.getDouble("spot_scale", _spot_scale);
    if (cfg.has("fair_basis_pts")) _fair_basis_pts = cfg.getDouble("fair_basis_pts", _fair_basis_pts);
    if (cfg.has("open_basis_pts")) _open_basis_pts = cfg.getDouble("open_basis_pts", _open_basis_pts);
    if (cfg.has("close_basis_pts")) _close_basis_pts = cfg.getDouble("close_basis_pts", _close_basis_pts);
    if (cfg.has("allow_reverse")) _allow_reverse = cfg.getBool("allow_reverse", _allow_reverse);
    if (cfg.has("rev_open_basis_pts")) _rev_open_basis_pts = cfg.getDouble("rev_open_basis_pts", _rev_open_basis_pts);
    if (cfg.has("rev_close_basis_pts")) _rev_close_basis_pts = cfg.getDouble("rev_close_basis_pts", _rev_close_basis_pts);

    if (cfg.has("fut_lots")) _fut_lots = cfg.getDouble("fut_lots", _fut_lots);
    if (cfg.has("spot_qty")) _spot_qty_fixed = cfg.getDouble("spot_qty", _spot_qty_fixed);
    if (cfg.has("spot_lot_step")) _spot_lot_step = cfg.getDouble("spot_lot_step", _spot_lot_step);
    if (cfg.has("fut_vol_scale")) _fut_vol_scale = cfg.getDouble("fut_vol_scale", _fut_vol_scale);
    if (cfg.has("min_bbo_qty")) _min_bbo_qty = cfg.getDouble("min_bbo_qty", _min_bbo_qty);

    if (cfg.has("price_offset_ticks")) _price_offset_ticks = cfg.getInt32("price_offset_ticks", _price_offset_ticks);
    if (cfg.has("chase_offset_ticks")) _chase_offset_ticks = cfg.getInt32("chase_offset_ticks", _chase_offset_ticks);
    if (cfg.has("order_flag")) _order_flag = cfg.getInt32("order_flag", _order_flag);
    if (cfg.has("max_groups")) _max_groups = cfg.getUInt32("max_groups", _max_groups);
    if (cfg.has("max_quote_lag_ms")) _max_quote_lag_ms = cfg.getUInt32("max_quote_lag_ms", _max_quote_lag_ms);
    if (cfg.has("order_timeout_ms")) _order_timeout_ms = cfg.getUInt32("order_timeout_ms", _order_timeout_ms);
    if (cfg.has("max_chase_retries")) _max_chase_retries = cfg.getUInt32("max_chase_retries", _max_chase_retries);
    if (cfg.has("t_plus_1_spot")) _t_plus_1_spot = cfg.getBool("t_plus_1_spot", _t_plus_1_spot);

    if (_spot_scale <= 0.0) _spot_scale = 1000.0;
    if (_fut_lots <= 0.0) _fut_lots = 1.0;
    if (_spot_lot_step <= 0.0) _spot_lot_step = 100.0;
    if (_max_groups == 0) _max_groups = 1;

    return true;
}

void QtStraIndexArbi::on_init(IHftStraCtx* ctx) {
    _ctx = ctx;
    if (ctx == nullptr) return;

    WTSCommodityInfo* futComm = ctx->stra_get_comminfo(_fut_code.c_str());
    if (futComm != nullptr) {
        if (futComm->getPriceTick() > 0.0) _fut_price_tick = futComm->getPriceTick();
        if (futComm->getVolScale() > 0) _fut_vol_scale = static_cast<double>(futComm->getVolScale());
    }

    WTSCommodityInfo* spotComm = ctx->stra_get_comminfo(_spot_code.c_str());
    if (spotComm != nullptr) {
        if (spotComm->getPriceTick() > 0.0) _spot_price_tick = spotComm->getPriceTick();
        if (spotComm->getLotsTick() > 0.0) _spot_lot_step = spotComm->getLotsTick();
    }

    ctx->stra_sub_ticks(_fut_code.c_str());
    ctx->stra_sub_ticks(_spot_code.c_str());

    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "[IndexCashCarryArbi:%s] initialized fut=%s(tick=%.3f,scale=%.0f) spot=%s(tick=%.4f,step=%.0f) "
                  "open=%.2f close=%.2f rev=%s",
                  id(), _fut_code.c_str(), _fut_price_tick, _fut_vol_scale, _spot_code.c_str(), _spot_price_tick,
                  _spot_lot_step, _open_basis_pts, _close_basis_pts, _allow_reverse ? "on" : "off");
    ctx->stra_log_info(buf);
}

void QtStraIndexArbi::on_session_begin(IHftStraCtx* ctx, uint32_t uTDate) {
    _fut_quote.valid = false;
    _spot_quote.valid = false;
    char buf[160];
    std::snprintf(buf, sizeof(buf), "[IndexCashCarryArbi:%s] session begin date=%u state=%s groups=%u", id(), uTDate,
                  stateToStr(static_cast<uint8_t>(_state)), _holding_groups);
    if (ctx != nullptr) ctx->stra_log_info(buf);
}

void QtStraIndexArbi::on_session_end(IHftStraCtx* ctx, uint32_t uTDate) {
    cancelWorkingOrders(ctx);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "[IndexCashCarryArbi:%s] session end date=%u state=%s groups=%u", id(), uTDate,
                  stateToStr(static_cast<uint8_t>(_state)), _holding_groups);
    if (ctx != nullptr) ctx->stra_log_info(buf);
}

void QtStraIndexArbi::on_channel_ready(IHftStraCtx* ctx) {
    _channel_ready = true;
    if (ctx != nullptr) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "[IndexCashCarryArbi:%s] trade channel ready", id());
        ctx->stra_log_info(buf);
    }
}

void QtStraIndexArbi::on_channel_lost(IHftStraCtx* ctx) {
    _channel_ready = false;
    if (ctx != nullptr) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "[IndexCashCarryArbi:%s] trade channel lost, entries paused", id());
        ctx->stra_log_warn(buf);
    }
}

uint64_t QtStraIndexArbi::encodeTimeMs(uint32_t actionDate, uint32_t actionTime) noexcept {
    // actionTime 格式为 HHMMSSmmm
    const uint64_t ms = actionTime % 1000U;
    const uint64_t sec = (actionTime / 1000U) % 100U;
    const uint64_t min = (actionTime / 100000U) % 100U;
    const uint64_t hour = actionTime / 10000000U;
    const uint64_t dayMs = ((hour * 60ULL + min) * 60ULL + sec) * 1000ULL + ms;
    return static_cast<uint64_t>(actionDate) * 86400000ULL + dayMs;
}

double QtStraIndexArbi::roundToTick(double price, double tick, bool roundUp) noexcept {
    if (tick <= 0.0 || price <= 0.0) return price;
    const double steps = price / tick;
    const double rounded = roundUp ? std::ceil(steps - 1e-9) : std::floor(steps + 1e-9);
    return rounded * tick;
}

double QtStraIndexArbi::calcSpotOrderQty(double futPrice, double spotPrice) const noexcept {
    if (_spot_qty_fixed > 0.0) return _spot_qty_fixed;
    if (futPrice <= 0.0 || spotPrice <= 0.0) return 0.0;
    const double futNotional = _fut_lots * _fut_vol_scale * futPrice;
    const double rawShares = futNotional / spotPrice;
    const double lots = std::floor(rawShares / _spot_lot_step);
    return lots > 0.0 ? (lots * _spot_lot_step) : _spot_lot_step;
}

bool QtStraIndexArbi::isQuoteFresh() const noexcept {
    if (!_fut_quote.valid || !_spot_quote.valid) return false;
    if (_fut_quote.bid1 <= 0.0 || _fut_quote.ask1 <= 0.0) return false;
    if (_spot_quote.bid1 <= 0.0 || _spot_quote.ask1 <= 0.0) return false;

    const uint64_t lag = (_fut_quote.time_ms >= _spot_quote.time_ms) ? (_fut_quote.time_ms - _spot_quote.time_ms)
                                                                     : (_spot_quote.time_ms - _fut_quote.time_ms);
    return lag <= static_cast<uint64_t>(_max_quote_lag_ms);
}

bool QtStraIndexArbi::hasSufficientSpotSellable(IHftStraCtx* ctx, double needQty) const {
    if (!_t_plus_1_spot || ctx == nullptr) return true;
    // flag=1: 多头持仓, bOnlyValid=true: 仅可用仓位（A股 T+1 下即昨仓可卖部分）
    const double validLong = ctx->stra_get_position(_spot_code.c_str(), true, 1);
    return validLong + kQtyEps >= needQty;
}

void QtStraIndexArbi::on_tick(IHftStraCtx* ctx, const char* code, QTTickData* newTick) {
    if (ctx == nullptr || code == nullptr || newTick == nullptr) return;

    QuoteSnap* targetSnap = nullptr;
    if (std::strcmp(code, _fut_code.c_str()) == 0) {
        targetSnap = &_fut_quote;
    } else if (std::strcmp(code, _spot_code.c_str()) == 0) {
        targetSnap = &_spot_quote;
    } else {
        return;
    }

    targetSnap->last_price = newTick->price();
    targetSnap->bid1 = newTick->bidprice(0) > 0.0 ? newTick->bidprice(0) : newTick->price();
    targetSnap->ask1 = newTick->askprice(0) > 0.0 ? newTick->askprice(0) : newTick->price();
    targetSnap->bid1_qty = newTick->bidqty(0);
    targetSnap->ask1_qty = newTick->askqty(0);
    targetSnap->action_date = newTick->actiondate();
    targetSnap->action_time = newTick->actiontime();
    targetSnap->time_ms = encodeTimeMs(targetSnap->action_date, targetSnap->action_time);
    targetSnap->valid = (targetSnap->bid1 > 0.0 && targetSnap->ask1 > 0.0);

    if (targetSnap->time_ms > _last_tick_ms) _last_tick_ms = targetSnap->time_ms;

    if (!_channel_ready) return;

    // 处于在途状态时，先检查单腿超时与瘸腿追单
    if (_state == ArbiState::OPENING_POS || _state == ArbiState::CLOSING_POS || _state == ArbiState::OPENING_REV ||
        _state == ArbiState::CLOSING_REV) {
        checkOrderTimeout(ctx, _last_tick_ms);
        return;
    }

    evaluateSignals(ctx);
}

void QtStraIndexArbi::evaluateSignals(IHftStraCtx* ctx) {
    if (!isQuoteFresh()) return;

    // 1. 可成交基差（点位）
    // 正向开仓（卖期货@bid1 + 买现货@ask1）
    const double openPosBasis = (_fut_quote.bid1 - _spot_quote.ask1 * _spot_scale) - _fair_basis_pts;
    // 正向平仓（买平期货@ask1 + 卖现货@bid1）
    const double closePosBasis = (_fut_quote.ask1 - _spot_quote.bid1 * _spot_scale) - _fair_basis_pts;

    if (_state == ArbiState::IDLE) {
        // 正向套利开仓
        if (_holding_groups < _max_groups && openPosBasis >= _open_basis_pts &&
            _fut_quote.bid1_qty >= _min_bbo_qty) {
            const double spotQty = calcSpotOrderQty(_fut_quote.bid1, _spot_quote.ask1);
            if (spotQty > 0.0) {
                char msg[200];
                std::snprintf(msg, sizeof(msg),
                              "[IndexCashCarryArbi:%s] OPEN_POS signal basis=%.2f(>=%.2f) futBid=%.2f spotAsk=%.4f "
                              "lots=%.0f spotQty=%.0f",
                              id(), openPosBasis, _open_basis_pts, _fut_quote.bid1, _spot_quote.ask1, _fut_lots,
                              spotQty);
                ctx->stra_log_info(msg);
                dispatchPairOrders(ctx, ArbiState::OPENING_POS, _fut_lots, spotQty);
            }
            return;
        }

        // 反向套利开仓（期货深度贴水：买期货@ask1 + 卖现货@bid1）
        if (_allow_reverse && _holding_groups < _max_groups && closePosBasis <= _rev_open_basis_pts &&
            _fut_quote.ask1_qty >= _min_bbo_qty) {
            const double spotQty = calcSpotOrderQty(_fut_quote.ask1, _spot_quote.bid1);
            if (spotQty > 0.0 && hasSufficientSpotSellable(ctx, spotQty)) {
                char msg[200];
                std::snprintf(msg, sizeof(msg),
                              "[IndexCashCarryArbi:%s] OPEN_REV signal basis=%.2f(<=%.2f) futAsk=%.2f spotBid=%.4f "
                              "lots=%.0f spotQty=%.0f",
                              id(), closePosBasis, _rev_open_basis_pts, _fut_quote.ask1, _spot_quote.bid1, _fut_lots,
                              spotQty);
                ctx->stra_log_info(msg);
                dispatchPairOrders(ctx, ArbiState::OPENING_REV, _fut_lots, spotQty);
            }
            return;
        }
    } else if (_state == ArbiState::HOLDING_POS) {
        // 正向套利平仓（基差收敛至 close_basis_pts 以下）
        if (closePosBasis <= _close_basis_pts && _fut_quote.ask1_qty >= _min_bbo_qty) {
            if (!hasSufficientSpotSellable(ctx, _holding_spot_qty)) return;

            char msg[200];
            std::snprintf(msg, sizeof(msg),
                          "[IndexCashCarryArbi:%s] CLOSE_POS signal basis=%.2f(<=%.2f) futAsk=%.2f spotBid=%.4f",
                          id(), closePosBasis, _close_basis_pts, _fut_quote.ask1, _spot_quote.bid1);
            ctx->stra_log_info(msg);
            dispatchPairOrders(ctx, ArbiState::CLOSING_POS, _holding_fut_lots, _holding_spot_qty);
        }
    } else if (_state == ArbiState::HOLDING_REV) {
        // 反向套利平仓（基差修复至 rev_close_basis_pts 以上）
        if (openPosBasis >= _rev_close_basis_pts && _fut_quote.bid1_qty >= _min_bbo_qty) {
            char msg[200];
            std::snprintf(msg, sizeof(msg),
                          "[IndexCashCarryArbi:%s] CLOSE_REV signal basis=%.2f(>=%.2f) futBid=%.2f spotAsk=%.4f",
                          id(), openPosBasis, _rev_close_basis_pts, _fut_quote.bid1, _spot_quote.ask1);
            ctx->stra_log_info(msg);
            dispatchPairOrders(ctx, ArbiState::CLOSING_REV, _holding_fut_lots, _holding_spot_qty);
        }
    }
}

void QtStraIndexArbi::dispatchPairOrders(IHftStraCtx* ctx, ArbiState targetState, double futLots, double spotQty) {
    resetLegOrders();

    const ArbiState prevState = _state;
    _state = targetState;
    _leg_start_ms = _last_tick_ms;

    uint32_t futOid = 0;
    uint32_t spotOid = 0;
    const double futOffset = static_cast<double>(_price_offset_ticks) * _fut_price_tick;
    const double spotOffset = static_cast<double>(_price_offset_ticks) * _spot_price_tick;

    if (targetState == ArbiState::OPENING_POS) {
        // 期货卖开 + 现货买入
        const double futPx = roundToTick(_fut_quote.bid1 - futOffset, _fut_price_tick, false);
        const double spotPx = roundToTick(_spot_quote.ask1 + spotOffset, _spot_price_tick, true);
        futOid = ctx->stra_enter_short(_fut_code.c_str(), futPx, futLots, "arbi_open_pos_fut", _order_flag);
        OrderIDs sIds = ctx->stra_buy(_spot_code.c_str(), spotPx, spotQty, "arbi_open_pos_spot", _order_flag, false);
        spotOid = sIds.empty() ? 0U : sIds.front();
        _fut_order.is_buy = false;
        _spot_order.is_buy = true;
    } else if (targetState == ArbiState::CLOSING_POS) {
        // 期货买平 + 现货卖出
        const double futPx = roundToTick(_fut_quote.ask1 + futOffset, _fut_price_tick, true);
        const double spotPx = roundToTick(_spot_quote.bid1 - spotOffset, _spot_price_tick, false);
        futOid = ctx->stra_exit_short(_fut_code.c_str(), futPx, futLots, "arbi_close_pos_fut", false, _order_flag);
        OrderIDs sIds = ctx->stra_sell(_spot_code.c_str(), spotPx, spotQty, "arbi_close_pos_spot", _order_flag, true);
        spotOid = sIds.empty() ? 0U : sIds.front();
        _fut_order.is_buy = true;
        _spot_order.is_buy = false;
    } else if (targetState == ArbiState::OPENING_REV) {
        // 期货买开 + 现货卖出
        const double futPx = roundToTick(_fut_quote.ask1 + futOffset, _fut_price_tick, true);
        const double spotPx = roundToTick(_spot_quote.bid1 - spotOffset, _spot_price_tick, false);
        futOid = ctx->stra_enter_long(_fut_code.c_str(), futPx, futLots, "arbi_open_rev_fut", _order_flag);
        OrderIDs sIds = ctx->stra_sell(_spot_code.c_str(), spotPx, spotQty, "arbi_open_rev_spot", _order_flag, false);
        spotOid = sIds.empty() ? 0U : sIds.front();
        _fut_order.is_buy = true;
        _spot_order.is_buy = false;
    } else if (targetState == ArbiState::CLOSING_REV) {
        // 期货卖平 + 现货买入
        const double futPx = roundToTick(_fut_quote.bid1 - futOffset, _fut_price_tick, false);
        const double spotPx = roundToTick(_spot_quote.ask1 + spotOffset, _spot_price_tick, true);
        futOid = ctx->stra_exit_long(_fut_code.c_str(), futPx, futLots, "arbi_close_rev_fut", false, _order_flag);
        OrderIDs sIds = ctx->stra_buy(_spot_code.c_str(), spotPx, spotQty, "arbi_close_rev_spot", _order_flag, false);
        spotOid = sIds.empty() ? 0U : sIds.front();
        _fut_order.is_buy = false;
        _spot_order.is_buy = true;
    }

    _fut_order.localid = futOid;
    _fut_order.target_qty = futLots;
    _fut_order.active = (futOid != 0U);
    _fut_order.rejected = (futOid == 0U);

    _spot_order.localid = spotOid;
    _spot_order.target_qty = spotQty;
    _spot_order.active = (spotOid != 0U);
    _spot_order.rejected = (spotOid == 0U);

    if (futOid == 0U && spotOid == 0U) {
        _state = prevState;
        char err[160];
        std::snprintf(err, sizeof(err), "[IndexCashCarryArbi:%s] both legs failed to submit, reverted to %s", id(),
                      stateToStr(static_cast<uint8_t>(prevState)));
        ctx->stra_log_error(err);
        return;
    }

    logStateTransition(ctx, prevState, _state, "pair_orders_dispatched");
}

void QtStraIndexArbi::on_trade(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double vol,
                               double price, const char* userTag) {
    (void)stdCode;
    (void)isBuy;
    (void)price;
    (void)userTag;

    if (localid != 0U && localid == _fut_order.localid) {
        _fut_order.filled_qty += vol;
        if (_fut_order.filled_qty + kQtyEps >= _fut_order.target_qty) {
            _fut_order.active = false;
        }
        handleLegCompletion(ctx);
    } else if (localid != 0U && localid == _spot_order.localid) {
        _spot_order.filled_qty += vol;
        if (_spot_order.filled_qty + kQtyEps >= _spot_order.target_qty) {
            _spot_order.active = false;
        }
        handleLegCompletion(ctx);
    }
}

void QtStraIndexArbi::on_order(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double totalQty,
                               double leftQty, double price, bool isCanceled, const char* userTag) {
    (void)stdCode;
    (void)isBuy;
    (void)totalQty;
    (void)price;
    (void)userTag;

    if (localid != 0U && localid == _fut_order.localid) {
        if (leftQty <= kQtyEps || isCanceled) {
            _fut_order.active = false;
        }
        if (isCanceled && leftQty > kQtyEps && _spot_order.filled_qty > kQtyEps) {
            chaseUnfilledLeg(ctx, true, _last_tick_ms);
        } else {
            handleLegCompletion(ctx);
        }
    } else if (localid != 0U && localid == _spot_order.localid) {
        if (leftQty <= kQtyEps || isCanceled) {
            _spot_order.active = false;
        }
        if (isCanceled && leftQty > kQtyEps && _fut_order.filled_qty > kQtyEps) {
            chaseUnfilledLeg(ctx, false, _last_tick_ms);
        } else {
            handleLegCompletion(ctx);
        }
    }
}

void QtStraIndexArbi::on_entrust(uint32_t localid, bool bSuccess, const char* message, const char* userTag) {
    (void)userTag;
    if (bSuccess) return;

    if (localid != 0U && localid == _fut_order.localid) {
        _fut_order.active = false;
        _fut_order.rejected = true;
        if (_ctx != nullptr) {
            char buf[220];
            std::snprintf(buf, sizeof(buf), "[IndexCashCarryArbi:%s] fut order %u rejected: %s", id(), localid,
                          message ? message : "");
            _ctx->stra_log_error(buf);
        }
    } else if (localid != 0U && localid == _spot_order.localid) {
        _spot_order.active = false;
        _spot_order.rejected = true;
        if (_ctx != nullptr) {
            char buf[220];
            std::snprintf(buf, sizeof(buf), "[IndexCashCarryArbi:%s] spot order %u rejected: %s", id(), localid,
                          message ? message : "");
            _ctx->stra_log_error(buf);
        }
    }

    if (_ctx != nullptr) {
        handleLegCompletion(_ctx);
    }
}

void QtStraIndexArbi::handleLegCompletion(IHftStraCtx* ctx) {
    const bool futDone = (_fut_order.filled_qty + kQtyEps >= _fut_order.target_qty);
    const bool spotDone = (_spot_order.filled_qty + kQtyEps >= _spot_order.target_qty);

    if (futDone && spotDone) {
        const ArbiState prev = _state;
        if (_state == ArbiState::OPENING_POS) {
            _holding_groups++;
            _holding_fut_lots = _fut_order.filled_qty;
            _holding_spot_qty = _spot_order.filled_qty;
            _state = ArbiState::HOLDING_POS;
        } else if (_state == ArbiState::CLOSING_POS) {
            if (_holding_groups > 0) _holding_groups--;
            _holding_fut_lots = 0.0;
            _holding_spot_qty = 0.0;
            _state = ArbiState::IDLE;
        } else if (_state == ArbiState::OPENING_REV) {
            _holding_groups++;
            _holding_fut_lots = _fut_order.filled_qty;
            _holding_spot_qty = _spot_order.filled_qty;
            _state = ArbiState::HOLDING_REV;
        } else if (_state == ArbiState::CLOSING_REV) {
            if (_holding_groups > 0) _holding_groups--;
            _holding_fut_lots = 0.0;
            _holding_spot_qty = 0.0;
            _state = ArbiState::IDLE;
        }
        resetLegOrders();
        logStateTransition(ctx, prev, _state, "both_legs_filled");
        return;
    }

    // 两腿均已终止且均未成交 -> 安全回退至前序稳态
    if (!_fut_order.active && !_spot_order.active && _fut_order.filled_qty <= kQtyEps &&
        _spot_order.filled_qty <= kQtyEps) {
        const ArbiState prev = _state;
        if (_state == ArbiState::OPENING_POS || _state == ArbiState::OPENING_REV) {
            _state = ArbiState::IDLE;
        } else if (_state == ArbiState::CLOSING_POS) {
            _state = ArbiState::HOLDING_POS;
        } else if (_state == ArbiState::CLOSING_REV) {
            _state = ArbiState::HOLDING_REV;
        }
        resetLegOrders();
        logStateTransition(ctx, prev, _state, "both_legs_unfilled_reverted");
    }
}

void QtStraIndexArbi::checkOrderTimeout(IHftStraCtx* ctx, uint64_t nowMs) {
    if (_leg_start_ms == 0 || nowMs <= _leg_start_ms) return;
    if (nowMs - _leg_start_ms < static_cast<uint64_t>(_order_timeout_ms)) return;

    const bool futDone = (_fut_order.filled_qty + kQtyEps >= _fut_order.target_qty);
    const bool spotDone = (_spot_order.filled_qty + kQtyEps >= _spot_order.target_qty);

    if (futDone && !spotDone) {
        if (_spot_order.active && _spot_order.localid != 0U) {
            ctx->stra_cancel(_spot_order.localid);
            _spot_order.active = false;
        }
        chaseUnfilledLeg(ctx, false, nowMs);
    } else if (spotDone && !futDone) {
        if (_fut_order.active && _fut_order.localid != 0U) {
            ctx->stra_cancel(_fut_order.localid);
            _fut_order.active = false;
        }
        chaseUnfilledLeg(ctx, true, nowMs);
    } else if (!futDone && !spotDone) {
        // 两腿均未完全成交：先撤在途单；若存在部分成交则分别追单
        cancelWorkingOrders(ctx);
        if (_fut_order.filled_qty > kQtyEps || _spot_order.filled_qty > kQtyEps) {
            if (!futDone) chaseUnfilledLeg(ctx, true, nowMs);
            if (!spotDone) chaseUnfilledLeg(ctx, false, nowMs);
        } else {
            handleLegCompletion(ctx);
        }
    }
}

void QtStraIndexArbi::chaseUnfilledLeg(IHftStraCtx* ctx, bool isFutureLeg, uint64_t nowMs) {
    if (ctx == nullptr) return;
    LegOrder& leg = isFutureLeg ? _fut_order : _spot_order;
    const double remain = leg.target_qty - leg.filled_qty;
    if (remain <= kQtyEps) return;

    if (leg.chase_count >= _max_chase_retries) {
        char err[220];
        std::snprintf(err, sizeof(err),
                      "[IndexCashCarryArbi:%s] LEGGING ALERT: %s leg exhausted %u chase retries, remain=%.0f", id(),
                      isFutureLeg ? "FUT" : "SPOT", _max_chase_retries, remain);
        ctx->stra_log_error(err);
        _leg_start_ms = nowMs;
        return;
    }

    leg.chase_count++;
    _leg_start_ms = nowMs;

    uint32_t newOid = 0;
    if (isFutureLeg) {
        const double offset = static_cast<double>(_chase_offset_ticks) * _fut_price_tick;
        if (_state == ArbiState::OPENING_POS) {
            const double px = roundToTick(_fut_quote.bid1 - offset, _fut_price_tick, false);
            newOid = ctx->stra_enter_short(_fut_code.c_str(), px, remain, "arbi_chase_fut", _order_flag);
        } else if (_state == ArbiState::CLOSING_POS) {
            const double px = roundToTick(_fut_quote.ask1 + offset, _fut_price_tick, true);
            newOid = ctx->stra_exit_short(_fut_code.c_str(), px, remain, "arbi_chase_fut", false, _order_flag);
        } else if (_state == ArbiState::OPENING_REV) {
            const double px = roundToTick(_fut_quote.ask1 + offset, _fut_price_tick, true);
            newOid = ctx->stra_enter_long(_fut_code.c_str(), px, remain, "arbi_chase_fut", _order_flag);
        } else if (_state == ArbiState::CLOSING_REV) {
            const double px = roundToTick(_fut_quote.bid1 - offset, _fut_price_tick, false);
            newOid = ctx->stra_exit_long(_fut_code.c_str(), px, remain, "arbi_chase_fut", false, _order_flag);
        }
    } else {
        const double offset = static_cast<double>(_chase_offset_ticks) * _spot_price_tick;
        if (leg.is_buy) {
            const double px = roundToTick(_spot_quote.ask1 + offset, _spot_price_tick, true);
            OrderIDs ids = ctx->stra_buy(_spot_code.c_str(), px, remain, "arbi_chase_spot", _order_flag, false);
            newOid = ids.empty() ? 0U : ids.front();
        } else {
            const double px = roundToTick(_spot_quote.bid1 - offset, _spot_price_tick, false);
            OrderIDs ids = ctx->stra_sell(_spot_code.c_str(), px, remain, "arbi_chase_spot", _order_flag, true);
            newOid = ids.empty() ? 0U : ids.front();
        }
    }

    leg.localid = newOid;
    leg.active = (newOid != 0U);
    leg.rejected = (newOid == 0U);

    char msg[200];
    std::snprintf(msg, sizeof(msg), "[IndexCashCarryArbi:%s] chase %s leg attempt=%u/%u remain=%.0f oid=%u", id(),
                  isFutureLeg ? "FUT" : "SPOT", leg.chase_count, _max_chase_retries, remain, newOid);
    ctx->stra_log_warn(msg);
}

void QtStraIndexArbi::resetLegOrders() noexcept {
    _fut_order = LegOrder{};
    _spot_order = LegOrder{};
    _leg_start_ms = 0;
}

void QtStraIndexArbi::cancelWorkingOrders(IHftStraCtx* ctx) {
    if (ctx == nullptr) return;
    if (_fut_order.active && _fut_order.localid != 0U) {
        ctx->stra_cancel(_fut_order.localid);
        _fut_order.active = false;
    }
    if (_spot_order.active && _spot_order.localid != 0U) {
        ctx->stra_cancel(_spot_order.localid);
        _spot_order.active = false;
    }
}

void QtStraIndexArbi::logStateTransition(IHftStraCtx* ctx, ArbiState fromState, ArbiState toState, const char* reason) {
    if (ctx == nullptr) return;
    char buf[200];
    std::snprintf(buf, sizeof(buf), "[IndexCashCarryArbi:%s] state %s -> %s (%s) groups=%u", id(),
                  stateToStr(static_cast<uint8_t>(fromState)), stateToStr(static_cast<uint8_t>(toState)),
                  reason ? reason : "", _holding_groups);
    ctx->stra_log_info(buf);
}
