/*!
 * \file TraderMock.h
 * \project QuantTrader
 *
 * \brief 模拟交易柜台插件（ITraderApi）：支持内存撮合、A股T+1持仓校验、异步SPI回调线程与撤单
 */
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

#include "Includes/ITraderApi.h"
#include "Includes/WTSTradeDef.hpp"

USING_NS_WTP;

class TraderMock : public ITraderApi {
   public:
    TraderMock();
    ~TraderMock() override;

   public:
    bool init(QTVariant* params) override;
    void release() override;
    void registerSpi(ITraderSpi* listener) override;

    void connect() override;
    void disconnect() override;
    bool isConnected() override;

    bool makeEntrustID(char* buffer, int length) override;

    int login(const char* user, const char* pass, const char* productInfo) override;
    int logout() override;

    int orderInsert(WTSEntrust* entrust) override;
    int orderAction(WTSEntrustAction* action) override;

    int queryAccount() override;
    int queryPositions() override;
    int queryOrders() override;
    int queryTrades() override;

   private:
    enum class FillMode {
        Instant = 0,
        Delayed = 1,
        Partial = 2
    };

    struct PositionRecord {
        std::string exchg;
        std::string code;
        double pre_pos = 0.0;
        double avail_pre_pos = 0.0;
        double new_pos = 0.0;
        double avail_new_pos = 0.0;
        double avg_price = 0.0;
        double total_cost = 0.0;
    };

    struct OrderRecord {
        std::string order_id;
        std::string entrust_id;
        std::string user_tag;
        std::string exchg;
        std::string code;
        WTSDirectionType direction = WDT_LONG;
        WTSOffsetType offset = WOT_OPEN;
        WTSPriceType price_type = WPT_LIMITPRICE;
        WTSOrderFlag order_flag = WOF_NOR;
        WTSBusinessType biz_type = BT_CASH;
        WTSOrderState state = WOS_NotTraded_Queuing;
        double price = 0.0;
        double volume = 0.0;
        double vol_traded = 0.0;
        double vol_left = 0.0;
        double frozen_cash = 0.0;
        uint32_t order_date = 0;
        uint64_t order_time = 0;
        std::string state_msg;
    };

    struct TradeRecord {
        std::string trade_id;
        std::string order_id;
        std::string user_tag;
        std::string exchg;
        std::string code;
        WTSDirectionType direction = WDT_LONG;
        WTSOffsetType offset = WOT_OPEN;
        WTSBusinessType biz_type = BT_CASH;
        double price = 0.0;
        double volume = 0.0;
        double amount = 0.0;
        uint32_t trade_date = 0;
        uint64_t trade_time = 0;
    };

    void enqueueTask(std::function<void()> task);
    void workerLoop();

    void handleOrderInsert(WTSEntrust* entrust);
    void handleOrderCancel(WTSEntrustAction* action);
    void executeFill(const std::string& orderId, double fillQty);

    WTSOrderInfo* buildOrderInfo(const OrderRecord& rec);
    WTSTradeInfo* buildTradeInfo(const TradeRecord& rec);
    std::string makePosKey(const std::string& exchg, const std::string& code) const;

   private:
    ITraderSpi* _sink;
    IBaseDataMgr* _bd_mgr;

    double _init_cash;
    double _balance;
    double _available;
    double _frozen_cash;
    double _commission;
    double _commission_rate;
    FillMode _fill_mode;
    uint32_t _fill_delay_ms;
    bool _t_plus_one;
    uint32_t _trading_date;

    std::atomic<bool> _connected;
    std::atomic<bool> _logged_in;
    std::atomic<bool> _stopped;
    std::atomic<uint64_t> _entrust_seq;
    std::atomic<uint64_t> _order_seq;
    std::atomic<uint64_t> _trade_seq;

    std::mutex _mtx_state;
    std::map<std::string, PositionRecord> _positions;
    std::map<std::string, OrderRecord> _orders;
    std::vector<TradeRecord> _trades;

    std::mutex _mtx_queue;
    std::condition_variable _cv_queue;
    std::queue<std::function<void()>> _tasks;
    std::thread _worker;
};
