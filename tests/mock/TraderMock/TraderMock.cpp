/*!
 * \file TraderMock.cpp
 * \project QuantTrader
 *
 * \brief 模拟交易柜台插件实现：支持异步回调线程、资金/T+1持仓校验、即时/延迟/部分成交与撤单
 */
#include "TraderMock.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "Common/Base/TimeUtils.hpp"
#include "Common/Base/fmtlib.h"
#include "Includes/IBaseDataMgr.h"
#include "Includes/WTSCollection.hpp"
#include "Includes/WTSContractInfo.hpp"
#include "Includes/WTSError.hpp"
#include "Includes/WTSVariant.hpp"

template <typename... Args>
inline void write_trader_log(ITraderSpi* sink, QTLogLevel ll, const char* format, const Args&... args) {
    if (sink == NULL) return;
    const char* buffer = fmtutil::format(format, args...);
    sink->handleTraderLog(ll, buffer);
}

extern "C" {
EXPORT_FLAG ITraderApi* createTrader() { return new TraderMock(); }

EXPORT_FLAG void deleteTrader(ITraderApi*& trader) {
    if (trader != NULL) {
        delete trader;
        trader = NULL;
    }
}
}

TraderMock::TraderMock()
    : _sink(NULL),
      _bd_mgr(NULL),
      _init_cash(1000000.0),
      _balance(1000000.0),
      _available(1000000.0),
      _frozen_cash(0.0),
      _commission(0.0),
      _commission_rate(0.0003),
      _fill_mode(FillMode::Instant),
      _fill_delay_ms(100),
      _t_plus_one(true),
      _trading_date(0),
      _connected(false),
      _logged_in(false),
      _stopped(true),
      _entrust_seq(1),
      _order_seq(1),
      _trade_seq(1) {}

TraderMock::~TraderMock() { release(); }

std::string TraderMock::makePosKey(const std::string& exchg, const std::string& code) const {
    return fmt::format("{}.{}", exchg, code);
}

bool TraderMock::init(QTVariant* params) {
    _trading_date = TimeUtils::getCurDate();

    if (params != NULL) {
        if (params->has("init_cash")) _init_cash = params->getDouble("init_cash");
        if (params->has("commission_rate")) _commission_rate = params->getDouble("commission_rate");
        if (params->has("fill_delay_ms")) _fill_delay_ms = params->getUInt32("fill_delay_ms");
        if (params->has("t_plus_one")) _t_plus_one = params->getBoolean("t_plus_one");
        if (params->has("trading_date")) {
            uint32_t cfgDate = params->getUInt32("trading_date");
            if (cfgDate > 0) _trading_date = cfgDate;
        }

        std::string modeStr = params->getString("fill_mode");
        if (wt_stricmp(modeStr.c_str(), "delayed") == 0) {
            _fill_mode = FillMode::Delayed;
        } else if (wt_stricmp(modeStr.c_str(), "partial") == 0) {
            _fill_mode = FillMode::Partial;
        } else {
            _fill_mode = FillMode::Instant;
        }

        _balance = _init_cash;
        _available = _init_cash;
        _frozen_cash = 0.0;
        _commission = 0.0;

        QTVariant* cfgPos = params->get("init_positions");
        if (cfgPos != NULL && cfgPos->isArray()) {
            std::lock_guard<std::mutex> lock(_mtx_state);
            for (uint32_t i = 0; i < cfgPos->size(); ++i) {
                QTVariant* item = cfgPos->get(i);
                if (item == NULL) continue;
                PositionRecord rec;
                rec.exchg = item->getString("exchg");
                rec.code = item->getString("code");
                rec.pre_pos = item->getDouble("pre_pos");
                rec.avail_pre_pos = rec.pre_pos;
                rec.avg_price = item->getDouble("avg_price");
                rec.total_cost = rec.pre_pos * rec.avg_price;
                if (!rec.exchg.empty() && !rec.code.empty() && rec.pre_pos > 0.0) {
                    _positions[makePosKey(rec.exchg, rec.code)] = rec;
                }
            }
        }
    }

    write_trader_log(_sink, LL_INFO,
                     "[TraderMock] Initialized, init_cash={:.2f}, t_plus_one={}, fill_delay_ms={}, init_positions={}",
                     _init_cash, _t_plus_one ? "true" : "false", _fill_delay_ms, _positions.size());
    return true;
}

void TraderMock::release() {
    disconnect();
    _stopped.store(true);
    _cv_queue.notify_all();
    if (_worker.joinable()) {
        _worker.join();
    }
}

void TraderMock::registerSpi(ITraderSpi* listener) {
    _sink = listener;
    if (_sink != NULL) {
        _bd_mgr = _sink->getBaseDataMgr();
    }
}

void TraderMock::enqueueTask(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(_mtx_queue);
        _tasks.emplace(std::move(task));
    }
    _cv_queue.notify_one();
}

void TraderMock::workerLoop() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(_mtx_queue);
            _cv_queue.wait(lock, [this]() { return _stopped.load() || !_tasks.empty(); });
            if (_stopped.load() && _tasks.empty()) break;
            task = std::move(_tasks.front());
            _tasks.pop();
        }
        if (task) task();
    }
}

void TraderMock::connect() {
    if (_stopped.exchange(false)) {
        _worker = std::thread(&TraderMock::workerLoop, this);
    }

    _connected.store(true);
    enqueueTask([this]() {
        write_trader_log(_sink, LL_INFO, "[TraderMock] Connected to in-memory simulated broker");
        if (_sink != NULL) _sink->handleEvent(WTE_Connect, 0);
    });
}

void TraderMock::disconnect() {
    bool wasConnected = _connected.exchange(false);
    _logged_in.store(false);
    if (wasConnected && _sink != NULL) {
        _sink->handleEvent(WTE_Close, 0);
    }
}

bool TraderMock::isConnected() { return _connected.load(); }

bool TraderMock::makeEntrustID(char* buffer, int length) {
    if (buffer == NULL || length <= 0) return false;
    uint64_t seq = _entrust_seq.fetch_add(1);
    std::string id = fmt::format("MOCK_E_{:08d}", seq);
    wt_strcpy(buffer, id.c_str(), std::min<std::size_t>(id.size(), static_cast<std::size_t>(length - 1)));
    return true;
}

int TraderMock::login(const char* user, const char* /*pass*/, const char* /*productInfo*/) {
    std::string userStr = (user != NULL) ? user : "";
    enqueueTask([this, userStr]() {
        _logged_in.store(true);
        write_trader_log(_sink, LL_INFO, "[TraderMock] User '{}' logged in, trading_date={}", userStr.c_str(),
                         _trading_date);
        if (_sink != NULL) {
            _sink->onLoginResult(true, "TraderMock login succeed", _trading_date);
        }
    });
    return 0;
}

int TraderMock::logout() {
    enqueueTask([this]() {
        _logged_in.store(false);
        if (_sink != NULL) _sink->onLogout();
    });
    return 0;
}

WTSOrderInfo* TraderMock::buildOrderInfo(const OrderRecord& rec) {
    WTSOrderInfo* ord = WTSOrderInfo::create();
    ord->setExchange(rec.exchg.c_str());
    ord->setCode(rec.code.c_str());
    ord->setDirection(rec.direction);
    ord->setOffsetType(rec.offset);
    ord->setPriceType(rec.price_type);
    ord->setOrderFlag(rec.order_flag);
    ord->setBusinessType(rec.biz_type);
    ord->setPrice(rec.price);
    ord->setVolume(rec.volume);
    ord->setVolTraded(rec.vol_traded);
    ord->setVolLeft(rec.vol_left);
    ord->setEntrustID(rec.entrust_id.c_str());
    ord->setOrderID(rec.order_id.c_str());
    ord->setUserTag(rec.user_tag.c_str());
    ord->setOrderDate(rec.order_date);
    ord->setOrderTime(rec.order_time);
    ord->setOrderState(rec.state);
    ord->setStateMsg(rec.state_msg.c_str());
    if (_bd_mgr != NULL) {
        WTSContractInfo* cInfo = _bd_mgr->getContract(rec.code.c_str(), rec.exchg.c_str());
        if (cInfo != NULL) ord->setContractInfo(cInfo);
    }
    return ord;
}

WTSTradeInfo* TraderMock::buildTradeInfo(const TradeRecord& rec) {
    WTSTradeInfo* trd = WTSTradeInfo::create(rec.code.c_str(), rec.exchg.c_str(), rec.biz_type);
    trd->setTradeID(rec.trade_id.c_str());
    trd->setRefOrder(rec.order_id.c_str());
    trd->setUserTag(rec.user_tag.c_str());
    trd->setDirection(rec.direction);
    trd->setOffsetType(rec.offset);
    trd->setPrice(rec.price);
    trd->setVolume(rec.volume);
    trd->setAmount(rec.amount);
    trd->setTradeDate(rec.trade_date);
    trd->setTradeTime(rec.trade_time);
    if (_bd_mgr != NULL) {
        WTSContractInfo* cInfo = _bd_mgr->getContract(rec.code.c_str(), rec.exchg.c_str());
        if (cInfo != NULL) trd->setContractInfo(cInfo);
    }
    return trd;
}

int TraderMock::orderInsert(WTSEntrust* entrust) {
    if (entrust == NULL) return -1;
    entrust->retain();
    enqueueTask([this, entrust]() {
        handleOrderInsert(entrust);
        entrust->release();
    });
    return 0;
}

void TraderMock::handleOrderInsert(WTSEntrust* entrust) {
    const double vol = entrust->getVolume();
    const double price = (entrust->getPrice() > 0.0) ? entrust->getPrice() : 10.0;
    const bool isBuy = (entrust->getDirection() == WDT_LONG && entrust->getOffsetType() == WOT_OPEN) ||
                       (entrust->getDirection() == WDT_SHORT && entrust->getOffsetType() != WOT_OPEN);

    auto rejectOrder = [&](const char* reason) {
        write_trader_log(_sink, LL_WARN, "[TraderMock] Order rejected: {} ({}.{} qty={})", reason, entrust->getExchg(),
                         entrust->getCode(), vol);
        if (_sink != NULL) {
            WTSError* err = WTSError::create(WEC_ORDERINSERT, reason);
            _sink->onRspEntrust(entrust, err);
            err->release();
        }
    };

    if (!_logged_in.load()) {
        rejectOrder("TraderMock not logged in");
        return;
    }
    if (vol <= 0.0) {
        rejectOrder("Invalid order volume <= 0");
        return;
    }

    OrderRecord rec;
    {
        std::lock_guard<std::mutex> lock(_mtx_state);
        std::string posKey = makePosKey(entrust->getExchg(), entrust->getCode());

        if (isBuy) {
            double neededCash = price * vol * (1.0 + _commission_rate);
            if (_available + 1e-6 < neededCash) {
                rejectOrder("Insufficient available cash");
                return;
            }
            _available -= neededCash;
            _frozen_cash += neededCash;
            rec.frozen_cash = neededCash;
        } else {
            auto pit = _positions.find(posKey);
            if (pit == _positions.end()) {
                rejectOrder("No position available to sell");
                return;
            }
            PositionRecord& pos = pit->second;
            double sellable = _t_plus_one ? pos.avail_pre_pos : (pos.avail_pre_pos + pos.avail_new_pos);
            if (sellable + 1e-6 < vol) {
                rejectOrder(_t_plus_one ? "Insufficient T+1 sellable pre-position" : "Insufficient sellable position");
                return;
            }

            double rem = vol;
            double takePre = std::min(pos.avail_pre_pos, rem);
            pos.avail_pre_pos -= takePre;
            rem -= takePre;
            if (rem > 1e-6 && !_t_plus_one) {
                pos.avail_new_pos = std::max(0.0, pos.avail_new_pos - rem);
            }
        }

        uint64_t ordSeq = _order_seq.fetch_add(1);
        rec.order_id = fmt::format("MOCK_ORD_{:06d}", ordSeq);
        rec.entrust_id = entrust->getEntrustID();
        rec.user_tag = entrust->getUserTag();
        rec.exchg = entrust->getExchg();
        rec.code = entrust->getCode();
        rec.direction = entrust->getDirection();
        rec.offset = entrust->getOffsetType();
        rec.price_type = entrust->getPriceType();
        rec.order_flag = entrust->getOrderFlag();
        rec.biz_type = entrust->getBusinessType();
        rec.state = WOS_NotTraded_Queuing;
        rec.price = price;
        rec.volume = vol;
        rec.vol_traded = 0.0;
        rec.vol_left = vol;
        rec.state_msg = "Accepted by TraderMock";

        uint32_t curDate = 0;
        uint32_t curTime = 0;
        TimeUtils::getDateTime(curDate, curTime);
        rec.order_date = curDate;
        rec.order_time = curTime;

        _orders[rec.order_id] = rec;
    }

    if (_sink != NULL) {
        _sink->onRspEntrust(entrust, NULL);
        WTSOrderInfo* ordInfo = buildOrderInfo(rec);
        _sink->onPushOrder(ordInfo);
        ordInfo->release();
    }

    const std::string orderId = rec.order_id;
    if (_fill_mode == FillMode::Instant) {
        executeFill(orderId, vol);
    } else if (_fill_mode == FillMode::Delayed) {
        enqueueTask([this, orderId, vol]() {
            if (_fill_delay_ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(_fill_delay_ms));
            executeFill(orderId, vol);
        });
    } else if (_fill_mode == FillMode::Partial) {
        double half = std::floor(vol / 200.0) * 100.0;
        if (half <= 0.0 || half >= vol) {
            executeFill(orderId, vol);
        } else {
            double secondHalf = vol - half;
            executeFill(orderId, half);
            enqueueTask([this, orderId, secondHalf]() {
                if (_fill_delay_ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(_fill_delay_ms));
                executeFill(orderId, secondHalf);
            });
        }
    }
}

void TraderMock::executeFill(const std::string& orderId, double fillQty) {
    OrderRecord ordSnapshot;
    TradeRecord trdSnapshot;

    {
        std::lock_guard<std::mutex> lock(_mtx_state);
        auto it = _orders.find(orderId);
        if (it == _orders.end()) return;

        OrderRecord& rec = it->second;
        if (rec.state == WOS_Canceled || rec.state == WOS_AllTraded || rec.vol_left <= 1e-6) return;

        double actualFill = std::min(fillQty, rec.vol_left);
        double amount = actualFill * rec.price;
        double fee = amount * _commission_rate;

        const bool isBuy = (rec.direction == WDT_LONG && rec.offset == WOT_OPEN) ||
                           (rec.direction == WDT_SHORT && rec.offset != WOT_OPEN);

        std::string posKey = makePosKey(rec.exchg, rec.code);
        PositionRecord& pos = _positions[posKey];
        if (pos.exchg.empty()) {
            pos.exchg = rec.exchg;
            pos.code = rec.code;
        }

        if (isBuy) {
            double releaseFrozen = std::min(rec.frozen_cash, amount + fee);
            rec.frozen_cash -= releaseFrozen;
            _frozen_cash = std::max(0.0, _frozen_cash - releaseFrozen);
            _balance -= fee;
            _commission += fee;

            pos.new_pos += actualFill;
            if (!_t_plus_one) pos.avail_new_pos += actualFill;
            pos.total_cost += amount;
            double totPos = pos.pre_pos + pos.new_pos;
            pos.avg_price = (totPos > 1e-6) ? (pos.total_cost / totPos) : 0.0;
        } else {
            double rem = actualFill;
            double decPre = std::min(pos.pre_pos, rem);
            pos.pre_pos -= decPre;
            rem -= decPre;
            if (rem > 1e-6) {
                pos.new_pos = std::max(0.0, pos.new_pos - rem);
            }
            double totPos = pos.pre_pos + pos.new_pos;
            pos.total_cost = totPos * pos.avg_price;

            double proceeds = amount - fee;
            _available += proceeds;
            _balance -= fee;
            _commission += fee;
        }

        rec.vol_traded += actualFill;
        rec.vol_left -= actualFill;
        if (rec.vol_left <= 1e-6) {
            rec.vol_left = 0.0;
            rec.state = WOS_AllTraded;
            rec.state_msg = "All traded";
            // Return any rounding dust left in frozen_cash
            if (rec.frozen_cash > 0.0) {
                _available += rec.frozen_cash;
                _frozen_cash = std::max(0.0, _frozen_cash - rec.frozen_cash);
                rec.frozen_cash = 0.0;
            }
        } else {
            rec.state = WOS_PartTraded_Queuing;
            rec.state_msg = "Partially traded";
        }

        uint32_t curDate = 0;
        uint32_t curTime = 0;
        TimeUtils::getDateTime(curDate, curTime);

        uint64_t trdSeq = _trade_seq.fetch_add(1);
        trdSnapshot.trade_id = fmt::format("MOCK_TRD_{:06d}", trdSeq);
        trdSnapshot.order_id = rec.order_id;
        trdSnapshot.user_tag = rec.user_tag;
        trdSnapshot.exchg = rec.exchg;
        trdSnapshot.code = rec.code;
        trdSnapshot.direction = rec.direction;
        trdSnapshot.offset = rec.offset;
        trdSnapshot.biz_type = rec.biz_type;
        trdSnapshot.price = rec.price;
        trdSnapshot.volume = actualFill;
        trdSnapshot.amount = amount;
        trdSnapshot.trade_date = curDate;
        trdSnapshot.trade_time = curTime;
        _trades.emplace_back(trdSnapshot);

        ordSnapshot = rec;
    }

    write_trader_log(_sink, LL_INFO, "[TraderMock] Fill order={}, trade={}, {}.{} qty={} @ {:.4f}",
                     ordSnapshot.order_id.c_str(), trdSnapshot.trade_id.c_str(), trdSnapshot.exchg.c_str(),
                     trdSnapshot.code.c_str(), trdSnapshot.volume, trdSnapshot.price);

    if (_sink != NULL) {
        WTSOrderInfo* ordInfo = buildOrderInfo(ordSnapshot);
        _sink->onPushOrder(ordInfo);
        ordInfo->release();

        WTSTradeInfo* trdInfo = buildTradeInfo(trdSnapshot);
        _sink->onPushTrade(trdInfo);
        trdInfo->release();
    }
}

int TraderMock::orderAction(WTSEntrustAction* action) {
    if (action == NULL) return -1;
    action->retain();
    enqueueTask([this, action]() {
        handleOrderCancel(action);
        action->release();
    });
    return 0;
}

void TraderMock::handleOrderCancel(WTSEntrustAction* action) {
    OrderRecord ordSnapshot;
    bool canceled = false;

    {
        std::lock_guard<std::mutex> lock(_mtx_state);
        auto it = _orders.find(action->getOrderID());
        if (it == _orders.end() && strlen(action->getEntrustID()) > 0) {
            for (auto iter = _orders.begin(); iter != _orders.end(); ++iter) {
                if (iter->second.entrust_id == action->getEntrustID()) {
                    it = iter;
                    break;
                }
            }
        }

        if (it != _orders.end()) {
            OrderRecord& rec = it->second;
            if (rec.state == WOS_NotTraded_Queuing || rec.state == WOS_PartTraded_Queuing) {
                const bool isBuy = (rec.direction == WDT_LONG && rec.offset == WOT_OPEN) ||
                                   (rec.direction == WDT_SHORT && rec.offset != WOT_OPEN);
                if (isBuy) {
                    _available += rec.frozen_cash;
                    _frozen_cash = std::max(0.0, _frozen_cash - rec.frozen_cash);
                    rec.frozen_cash = 0.0;
                } else {
                    std::string posKey = makePosKey(rec.exchg, rec.code);
                    auto pit = _positions.find(posKey);
                    if (pit != _positions.end()) {
                        PositionRecord& pos = pit->second;
                        double unfreezePre = std::min(pos.pre_pos - pos.avail_pre_pos, rec.vol_left);
                        pos.avail_pre_pos += unfreezePre;
                        double rem = rec.vol_left - unfreezePre;
                        if (rem > 1e-6 && !_t_plus_one) {
                            pos.avail_new_pos = std::min(pos.new_pos, pos.avail_new_pos + rem);
                        }
                    }
                }

                rec.state = WOS_Canceled;
                rec.state_msg = "Canceled by user";
                ordSnapshot = rec;
                canceled = true;
            }
        }
    }

    if (canceled) {
        write_trader_log(_sink, LL_INFO, "[TraderMock] Order {} canceled", ordSnapshot.order_id.c_str());
        if (_sink != NULL) {
            WTSOrderInfo* ordInfo = buildOrderInfo(ordSnapshot);
            _sink->onPushOrder(ordInfo);
            ordInfo->release();
        }
    } else if (_sink != NULL) {
        WTSError* err = WTSError::create(WEC_ORDERCANCEL, "Order not found or already finished");
        _sink->onTraderError(err);
        err->release();
    }
}

int TraderMock::queryAccount() {
    enqueueTask([this]() {
        WTSArray* ayAccounts = WTSArray::create();
        WTSAccountInfo* acc = WTSAccountInfo::create();
        {
            std::lock_guard<std::mutex> lock(_mtx_state);
            acc->setCurrency("CNY");
            acc->setPreBalance(_init_cash);
            acc->setBalance(_balance);
            acc->setAvailable(_available);
            acc->setFrozenMargin(_frozen_cash);
            acc->setCommission(_commission);
        }
        ayAccounts->append(acc, false);

        if (_sink != NULL) _sink->onRspAccount(ayAccounts);
        ayAccounts->release();
    });
    return 0;
}

int TraderMock::queryPositions() {
    enqueueTask([this]() {
        WTSArray* ayPos = WTSArray::create();
        {
            std::lock_guard<std::mutex> lock(_mtx_state);
            for (const auto& kv : _positions) {
                const PositionRecord& rec = kv.second;
                if (rec.pre_pos + rec.new_pos <= 1e-6) continue;

                WTSPositionItem* item = WTSPositionItem::create(rec.code.c_str(), "CNY", rec.exchg.c_str());
                item->setDirection(WDT_LONG);
                item->setPrePosition(rec.pre_pos);
                item->setAvailPrePos(rec.avail_pre_pos);
                item->setNewPosition(rec.new_pos);
                item->setAvailNewPos(rec.avail_new_pos);
                item->setAvgPrice(rec.avg_price);
                item->setPositionCost(rec.total_cost);
                if (_bd_mgr != NULL) {
                    WTSContractInfo* cInfo = _bd_mgr->getContract(rec.code.c_str(), rec.exchg.c_str());
                    if (cInfo != NULL) item->setContractInfo(cInfo);
                }
                ayPos->append(item, false);
            }
        }

        if (_sink != NULL) _sink->onRspPosition(ayPos);
        ayPos->release();
    });
    return 0;
}

int TraderMock::queryOrders() {
    enqueueTask([this]() {
        WTSArray* ayOrders = WTSArray::create();
        {
            std::lock_guard<std::mutex> lock(_mtx_state);
            for (const auto& kv : _orders) {
                ayOrders->append(buildOrderInfo(kv.second), false);
            }
        }

        if (_sink != NULL) _sink->onRspOrders(ayOrders);
        ayOrders->release();
    });
    return 0;
}

int TraderMock::queryTrades() {
    enqueueTask([this]() {
        WTSArray* ayTrades = WTSArray::create();
        {
            std::lock_guard<std::mutex> lock(_mtx_state);
            for (const TradeRecord& rec : _trades) {
                ayTrades->append(buildTradeInfo(rec), false);
            }
        }

        if (_sink != NULL) _sink->onRspTrades(ayTrades);
        ayTrades->release();
    });
    return 0;
}
