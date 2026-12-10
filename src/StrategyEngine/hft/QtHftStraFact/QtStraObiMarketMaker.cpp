#include "QtStraObiMarketMaker.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "Includes/IHftStraCtx.h"
#include "Includes/QtConfig.hpp"
#include "Includes/QtContractInfo.hpp"
#include "Includes/QtDataDef.hpp"

extern const char* HFT_FACT_NAME;

namespace {
constexpr double kEps = 1e-6;
constexpr double kLevelWeights[5] = {1.0, 0.6, 0.35, 0.2, 0.1};
}  // namespace

QtStraObiMarketMaker::QtStraObiMarketMaker(const char* id)
    : HftStrategy(id),
      _depth_levels(5),
      _order_lots(1.0),
      _max_inventory(3.0),
      _base_half_spread_ticks(1.0),
      _obi_alpha_ticks(0.8),
      _inv_skew_ticks(0.6),
      _toxic_obi_threshold(0.70),
      _min_bbo_qty(1.0),
      _requote_ticks(1),
      _min_quote_life_ms(300),
      _max_cancels_per_day(450),
      _max_daily_loss(20000.0),
      _use_lock_position(false),
      _price_tick(0.2),
      _vol_scale(300.0),
      _ctx(nullptr),
      _channel_ready(false),
      _halted(false),
      _net_inv(0.0),
      _avg_entry_px(0.0),
      _realized_pnl(0.0),
      _cancel_count(0),
      _last_tick_ms(0) {}

QtStraObiMarketMaker::~QtStraObiMarketMaker() {}

const char* QtStraObiMarketMaker::getName() { return "ObiMarketMaker"; }

const char* QtStraObiMarketMaker::getFactName() { return HFT_FACT_NAME; }

bool QtStraObiMarketMaker::init(const HftStrategyConfig& cfg) {
    _code = cfg.getString("code");
    if (_code.empty()) return false;

    if (cfg.has("depth_levels")) _depth_levels = cfg.getInt32("depth_levels", _depth_levels);
    if (cfg.has("order_lots")) _order_lots = cfg.getDouble("order_lots", _order_lots);
    if (cfg.has("max_inventory")) _max_inventory = cfg.getDouble("max_inventory", _max_inventory);
    if (cfg.has("base_half_spread_ticks"))
        _base_half_spread_ticks = cfg.getDouble("base_half_spread_ticks", _base_half_spread_ticks);
    if (cfg.has("obi_alpha_ticks")) _obi_alpha_ticks = cfg.getDouble("obi_alpha_ticks", _obi_alpha_ticks);
    if (cfg.has("inv_skew_ticks")) _inv_skew_ticks = cfg.getDouble("inv_skew_ticks", _inv_skew_ticks);
    if (cfg.has("toxic_obi_threshold"))
        _toxic_obi_threshold = cfg.getDouble("toxic_obi_threshold", _toxic_obi_threshold);
    if (cfg.has("min_bbo_qty")) _min_bbo_qty = cfg.getDouble("min_bbo_qty", _min_bbo_qty);
    if (cfg.has("requote_ticks")) _requote_ticks = cfg.getInt32("requote_ticks", _requote_ticks);
    if (cfg.has("min_quote_life_ms")) _min_quote_life_ms = cfg.getUInt32("min_quote_life_ms", _min_quote_life_ms);
    if (cfg.has("max_cancels_per_day"))
        _max_cancels_per_day = cfg.getUInt32("max_cancels_per_day", _max_cancels_per_day);
    if (cfg.has("max_daily_loss")) _max_daily_loss = cfg.getDouble("max_daily_loss", _max_daily_loss);
    if (cfg.has("use_lock_position")) _use_lock_position = cfg.getBool("use_lock_position", _use_lock_position);

    if (_depth_levels < 1) _depth_levels = 1;
    if (_depth_levels > 5) _depth_levels = 5;
    if (_order_lots <= 0.0) _order_lots = 1.0;
    if (_max_inventory < _order_lots) _max_inventory = _order_lots;
    if (_base_half_spread_ticks < 0.5) _base_half_spread_ticks = 0.5;
    if (_requote_ticks < 1) _requote_ticks = 1;

    return true;
}

void QtStraObiMarketMaker::on_init(IHftStraCtx* ctx) {
    _ctx = ctx;
    if (ctx == nullptr) return;

    QTCommodityInfo* comm = ctx->stra_get_comminfo(_code.c_str());
    if (comm != nullptr) {
        if (comm->getPriceTick() > 0.0) _price_tick = comm->getPriceTick();
        if (comm->getVolScale() > 0) _vol_scale = static_cast<double>(comm->getVolScale());
    }

    ctx->stra_sub_ticks(_code.c_str());

    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "[ObiMarketMaker:%s] initialized code=%s tick=%.4f scale=%.0f lots=%.0f maxInv=%.0f "
                  "halfSpread=%.2ft obiAlpha=%.2ft invSkew=%.2ft toxic=%.2f lock=%s",
                  id(), _code.c_str(), _price_tick, _vol_scale, _order_lots, _max_inventory, _base_half_spread_ticks,
                  _obi_alpha_ticks, _inv_skew_ticks, _toxic_obi_threshold, _use_lock_position ? "on" : "off");
    ctx->stra_log_info(buf);
}

void QtStraObiMarketMaker::on_session_begin(IHftStraCtx* ctx, uint32_t uTDate) {
    _halted = false;
    _cancel_count = 0;
    _realized_pnl = 0.0;
    if (ctx != nullptr) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "[ObiMarketMaker:%s] session begin date=%u netInv=%.0f", id(), uTDate,
                      _net_inv);
        ctx->stra_log_info(buf);
    }
}

void QtStraObiMarketMaker::on_session_end(IHftStraCtx* ctx, uint32_t uTDate) {
    cancelAllQuotes(ctx);
    if (ctx != nullptr) {
        char buf[180];
        std::snprintf(buf, sizeof(buf),
                      "[ObiMarketMaker:%s] session end date=%u netInv=%.0f realizedPnL=%.2f cancels=%u", id(), uTDate,
                      _net_inv, _realized_pnl, _cancel_count);
        ctx->stra_log_info(buf);
    }
}

void QtStraObiMarketMaker::on_channel_ready(IHftStraCtx* ctx) {
    _channel_ready = true;
    if (ctx != nullptr) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "[ObiMarketMaker:%s] trade channel ready", id());
        ctx->stra_log_info(buf);
    }
}

void QtStraObiMarketMaker::on_channel_lost(IHftStraCtx* ctx) {
    _channel_ready = false;
    if (ctx != nullptr) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "[ObiMarketMaker:%s] trade channel lost, quoting paused", id());
        ctx->stra_log_warn(buf);
    }
}

uint64_t QtStraObiMarketMaker::encodeTimeMs(uint32_t actionDate, uint32_t actionTime) noexcept {
    const uint64_t ms = actionTime % 1000U;
    const uint64_t sec = (actionTime / 1000U) % 100U;
    const uint64_t min = (actionTime / 100000U) % 100U;
    const uint64_t hour = actionTime / 10000000U;
    const uint64_t dayMs = ((hour * 60ULL + min) * 60ULL + sec) * 1000ULL + ms;
    return static_cast<uint64_t>(actionDate) * 86400000ULL + dayMs;
}

double QtStraObiMarketMaker::roundToTick(double price, double tick, bool roundUp) noexcept {
    if (tick <= 0.0 || price <= 0.0) return price;
    const double steps = price / tick;
    const double rounded = roundUp ? std::ceil(steps - 1e-9) : std::floor(steps + 1e-9);
    return rounded * tick;
}

double QtStraObiMarketMaker::computeWeightedObi(const QTTickData* tick) const noexcept {
    double bidSum = 0.0;
    double askSum = 0.0;
    for (int i = 0; i < _depth_levels; ++i) {
        const double w = kLevelWeights[i];
        const double bq = tick->bidqty(i);
        const double aq = tick->askqty(i);
        if (bq > 0.0) bidSum += w * bq;
        if (aq > 0.0) askSum += w * aq;
    }
    const double total = bidSum + askSum;
    if (total <= kEps) return 0.0;
    return (bidSum - askSum) / total;
}

double QtStraObiMarketMaker::computeMicroPrice(const QTTickData* tick) const noexcept {
    const double b1 = tick->bidprice(0);
    const double a1 = tick->askprice(0);
    const double bq1 = tick->bidqty(0);
    const double aq1 = tick->askqty(0);
    const double total = bq1 + aq1;
    if (total <= kEps) return 0.5 * (b1 + a1);
    return (b1 * aq1 + a1 * bq1) / total;
}

double QtStraObiMarketMaker::computeMarkToMarketPnL(double midPrice) const noexcept {
    double unrealized = 0.0;
    if (std::fabs(_net_inv) > kEps && _avg_entry_px > 0.0 && midPrice > 0.0) {
        unrealized = (midPrice - _avg_entry_px) * _net_inv * _vol_scale;
    }
    return _realized_pnl + unrealized;
}

void QtStraObiMarketMaker::on_tick(IHftStraCtx* ctx, const char* code, QTTickData* newTick) {
    if (ctx == nullptr || code == nullptr || newTick == nullptr) return;
    if (std::strcmp(code, _code.c_str()) != 0) return;

    const double b1 = newTick->bidprice(0);
    const double a1 = newTick->askprice(0);
    if (b1 <= 0.0 || a1 <= 0.0 || a1 < b1) return;

    const uint64_t nowMs = encodeTimeMs(newTick->actiondate(), newTick->actiontime());
    if (nowMs > _last_tick_ms) _last_tick_ms = nowMs;

    if (!_channel_ready || _halted) return;

    const double mid = 0.5 * (b1 + a1);
    // 日内最大回撤熔断检查
    if (_max_daily_loss > 0.0) {
        const double mtm = computeMarkToMarketPnL(mid);
        if (mtm <= -_max_daily_loss) {
            _halted = true;
            cancelAllQuotes(ctx);
            char err[200];
            std::snprintf(err, sizeof(err), "[ObiMarketMaker:%s] CIRCUIT BREAKER: mtmPnL=%.2f <= -%.2f, quoting halted",
                          id(), mtm, _max_daily_loss);
            ctx->stra_log_error(err);
            return;
        }
    }

    if (newTick->bidqty(0) < _min_bbo_qty || newTick->askqty(0) < _min_bbo_qty) return;

    const double obi = computeWeightedObi(newTick);
    const double microPx = computeMicroPrice(newTick);

    // 毒流检测：强烈单边失衡时，立即撤销易被逆向击穿的一侧挂单
    const bool toxicSell = (obi <= -_toxic_obi_threshold);
    const bool toxicBuy = (obi >= _toxic_obi_threshold);

    // Avellaneda-Stoikov 风格公允保留价 = MicroPrice + OBI 偏移 - 库存线性惩罚
    const double reservationPx =
        microPx + (_obi_alpha_ticks * _price_tick * obi) - (_inv_skew_ticks * _price_tick * _net_inv);
    const double halfSpread = _base_half_spread_ticks * _price_tick;

    double targetBid = roundToTick(reservationPx - halfSpread, _price_tick, false);
    double targetAsk = roundToTick(reservationPx + halfSpread, _price_tick, true);

    // 严格被动挂单约束：不主动穿透对手盘一档，且防止双边自成交
    const double maxPassiveBid = a1 - _price_tick;
    const double minPassiveAsk = b1 + _price_tick;
    if (targetBid > maxPassiveBid) targetBid = roundToTick(maxPassiveBid, _price_tick, false);
    if (targetAsk < minPassiveAsk) targetAsk = roundToTick(minPassiveAsk, _price_tick, true);
    if (targetBid >= targetAsk) {
        targetBid = roundToTick(mid - _price_tick, _price_tick, false);
        targetAsk = roundToTick(mid + _price_tick, _price_tick, true);
    }

    const bool allowBid = !toxicSell && (_net_inv + _order_lots <= _max_inventory + kEps);
    const bool allowAsk = !toxicBuy && (_net_inv - _order_lots >= -_max_inventory - kEps);

    manageSideQuote(ctx, _bid_quote, true, allowBid, toxicSell, targetBid, nowMs);
    manageSideQuote(ctx, _ask_quote, false, allowAsk, toxicBuy, targetAsk, nowMs);
}

void QtStraObiMarketMaker::manageSideQuote(IHftStraCtx* ctx, SideQuote& side, bool isBuy, bool allowQuote,
                                           bool toxicCancel, double targetPx, uint64_t nowMs) {
    if (side.active) {
        if (side.cancel_pending) return;

        // 毒流触发或库存越界 -> 无视 min_quote_life_ms 立即撤单
        if (!allowQuote || toxicCancel) {
            if (_cancel_count < _max_cancels_per_day && ctx->stra_cancel(side.localid)) {
                _cancel_count++;
                side.cancel_pending = true;
            }
            return;
        }

        // 正常改价：需同时满足价差偏离 >= requote_ticks 且存活时间 >= min_quote_life_ms
        const double pxDiff = std::fabs(targetPx - side.price);
        const bool needRequote = (pxDiff >= static_cast<double>(_requote_ticks) * _price_tick - 1e-9);
        const bool lifeOk =
            (nowMs >= side.send_ms) && (nowMs - side.send_ms >= static_cast<uint64_t>(_min_quote_life_ms));
        if (needRequote && lifeOk && _cancel_count < _max_cancels_per_day) {
            if (ctx->stra_cancel(side.localid)) {
                _cancel_count++;
                side.cancel_pending = true;
            }
        }
        return;
    }

    if (!allowQuote || targetPx <= 0.0) return;

    const uint32_t oid = submitQuoteOrder(ctx, isBuy, targetPx, _order_lots);
    if (oid != 0U) {
        side.localid = oid;
        side.price = targetPx;
        side.qty = _order_lots;
        side.filled_qty = 0.0;
        side.send_ms = nowMs;
        side.active = true;
        side.cancel_pending = false;
    }
}

uint32_t QtStraObiMarketMaker::submitQuoteOrder(IHftStraCtx* ctx, bool isBuy, double price, double qty) {
    if (ctx == nullptr || qty <= kEps || price <= 0.0) return 0U;

    // 当存在反向持仓且未开启锁仓模式时，优先平仓；否则开立新仓（含中金所锁仓模式）
    if (isBuy) {
        const bool shouldClose = (!_use_lock_position) && (_net_inv < -kEps);
        return shouldClose ? ctx->stra_exit_short(_code.c_str(), price, qty, "mm_bid_close", false, HFT_OrderFlag_Nor)
                           : ctx->stra_enter_long(_code.c_str(), price, qty, "mm_bid_open", HFT_OrderFlag_Nor);
    }
    const bool shouldClose = (!_use_lock_position) && (_net_inv > kEps);
    return shouldClose ? ctx->stra_exit_long(_code.c_str(), price, qty, "mm_ask_close", false, HFT_OrderFlag_Nor)
                       : ctx->stra_enter_short(_code.c_str(), price, qty, "mm_ask_open", HFT_OrderFlag_Nor);
}

void QtStraObiMarketMaker::on_trade(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double vol,
                                    double price, const char* userTag) {
    (void)stdCode;
    (void)userTag;

    const double signedVol = isBuy ? vol : -vol;
    const double prevInv = _net_inv;
    const double nextInv = prevInv + signedVol;

    // 实时更新持仓均价与日内已实现盈亏
    if (std::fabs(prevInv) <= kEps) {
        _avg_entry_px = price;
    } else if ((prevInv > 0.0 && signedVol > 0.0) || (prevInv < 0.0 && signedVol < 0.0)) {
        const double totalAbs = std::fabs(prevInv) + vol;
        _avg_entry_px = (_avg_entry_px * std::fabs(prevInv) + price * vol) / totalAbs;
    } else {
        const double closedQty = std::min(std::fabs(prevInv), vol);
        const double dir = (prevInv > 0.0) ? 1.0 : -1.0;
        _realized_pnl += (price - _avg_entry_px) * dir * closedQty * _vol_scale;
        if (std::fabs(nextInv) <= kEps) {
            _avg_entry_px = 0.0;
        } else if ((prevInv > 0.0 && nextInv < 0.0) || (prevInv < 0.0 && nextInv > 0.0)) {
            _avg_entry_px = price;
        }
    }
    _net_inv = nextInv;

    if (localid != 0U && localid == _bid_quote.localid) {
        _bid_quote.filled_qty += vol;
        if (_bid_quote.filled_qty + kEps >= _bid_quote.qty) {
            _bid_quote.active = false;
            _bid_quote.cancel_pending = false;
        }
    } else if (localid != 0U && localid == _ask_quote.localid) {
        _ask_quote.filled_qty += vol;
        if (_ask_quote.filled_qty + kEps >= _ask_quote.qty) {
            _ask_quote.active = false;
            _ask_quote.cancel_pending = false;
        }
    }

    if (ctx != nullptr) {
        char buf[180];
        std::snprintf(buf, sizeof(buf), "[ObiMarketMaker:%s] fill %s %.0f@%.4f netInv=%.0f realizedPnL=%.2f", id(),
                      isBuy ? "BUY" : "SELL", vol, price, _net_inv, _realized_pnl);
        ctx->stra_log_info(buf);
    }
}

void QtStraObiMarketMaker::on_order(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy,
                                    double totalQty, double leftQty, double price, bool isCanceled,
                                    const char* userTag) {
    (void)ctx;
    (void)stdCode;
    (void)isBuy;
    (void)totalQty;
    (void)price;
    (void)userTag;

    if (localid != 0U && localid == _bid_quote.localid) {
        if (leftQty <= kEps || isCanceled) {
            _bid_quote.active = false;
            _bid_quote.cancel_pending = false;
        }
    } else if (localid != 0U && localid == _ask_quote.localid) {
        if (leftQty <= kEps || isCanceled) {
            _ask_quote.active = false;
            _ask_quote.cancel_pending = false;
        }
    }
}

void QtStraObiMarketMaker::on_entrust(uint32_t localid, bool bSuccess, const char* message, const char* userTag) {
    (void)userTag;
    if (bSuccess) return;

    if (localid != 0U && localid == _bid_quote.localid) {
        _bid_quote.active = false;
        _bid_quote.cancel_pending = false;
    } else if (localid != 0U && localid == _ask_quote.localid) {
        _ask_quote.active = false;
        _ask_quote.cancel_pending = false;
    }

    if (_ctx != nullptr) {
        char buf[200];
        std::snprintf(buf, sizeof(buf), "[ObiMarketMaker:%s] order %u rejected: %s", id(), localid,
                      message ? message : "");
        _ctx->stra_log_error(buf);
    }
}

void QtStraObiMarketMaker::cancelAllQuotes(IHftStraCtx* ctx) {
    if (ctx == nullptr) return;
    if (_bid_quote.active && !_bid_quote.cancel_pending && _bid_quote.localid != 0U) {
        if (ctx->stra_cancel(_bid_quote.localid)) _cancel_count++;
        _bid_quote.cancel_pending = true;
    }
    if (_ask_quote.active && !_ask_quote.cancel_pending && _ask_quote.localid != 0U) {
        if (ctx->stra_cancel(_ask_quote.localid)) _cancel_count++;
        _ask_quote.cancel_pending = true;
    }
}
