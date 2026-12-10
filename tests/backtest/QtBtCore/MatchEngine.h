#pragma once
#include <functional>
#include <map>
#include <memory>
#include <stdint.h>
#include <string.h>
#include <vector>

#include "Includes/FasterDefs.h"
#include "Includes/QtDataDef.hpp"
#include "Includes/QtMarcos.h"

NS_QT_BEGIN
class QTTickData;
struct MatchEngineConfig;
NS_QT_END

USING_NS_QT;

typedef std::vector<uint32_t> OrderIDs;

typedef wt_hashmap<std::string, QTTickData> WTSTickCache;

class IMatchSink {
   public:
    /*
     *	成交回报
     *	code	合约代码
     *	isBuy	买or卖
     *	vol		成交数量, 这里没有正负, 通过isBuy确定买入还是卖出
     *	price	成交价格
     */
    virtual void handle_trade(uint32_t localid, const char* stdCode, bool isBuy, double vol, double fireprice,
                              double price, uint64_t ordTime) = 0;

    /*
     *	订单回报
     *	localid	本地单号
     *	code	合约代码
     *	isBuy	买or卖
     *	leftover	剩余数量
     *	price	委托价格
     *	isCanceled	是否已撤销
     */
    virtual void handle_order(uint32_t localid, const char* stdCode, bool isBuy, double leftover, double price,
                              bool isCanceled, uint64_t ordTime) = 0;

    /*
     *
     */
    virtual void handle_entrust(uint32_t localid, const char* stdCode, bool bSuccess, const char* message,
                                uint64_t ordTime) = 0;
};

typedef std::function<void(double)> FuncCancelCallback;

class MatchEngine {
   public:
    MatchEngine() : _sink(NULL), _cancelrate(0) {}

   private:
    void fire_orders(const char* stdCode, OrderIDs& to_erase);
    void match_orders(QTTickData* curTick, OrderIDs& to_erase);
    void update_lob(QTTickData* curTick);

    inline std::unique_ptr<QTTickData> grab_last_tick(const char* stdCode);

   public:
    void init(const MatchEngineConfig& cfg);

    void regisSink(IMatchSink* sink) { _sink = sink; }

    void clear();

    void handle_tick(const char* stdCode, QTTickData* curTick);

    OrderIDs buy(const char* stdCode, double price, double qty, uint64_t curTime);
    OrderIDs sell(const char* stdCode, double price, double qty, uint64_t curTime);
    double cancel(uint32_t localid);
    virtual OrderIDs cancel(const char* stdCode, bool isBuy, double qty, FuncCancelCallback cb);

   private:
    typedef struct _OrderInfo {
        char _code[32];
        bool _buy;
        double _qty;
        double _left;
        double _traded;
        double _limit;
        double _price;
        uint32_t _state;
        uint64_t _time;
        double _queue;
        bool _positive;

        _OrderInfo() { memset(this, 0, sizeof(_OrderInfo)); }
    } OrderInfo;

    typedef wt_hashmap<uint32_t, OrderInfo> Orders;
    Orders _orders;

    typedef std::map<uint32_t, double> LOBItems;

    typedef struct _LmtOrdBook {
        LOBItems _items;
        uint32_t _cur_px;
        uint32_t _ask_px;
        uint32_t _bid_px;

        void clear() {
            _items.clear();
            _cur_px = 0;
            _ask_px = 0;
            _bid_px = 0;
        }

        _LmtOrdBook() {
            _cur_px = 0;
            _ask_px = 0;
            _bid_px = 0;
        }
    } LmtOrdBook;
    typedef wt_hashmap<std::string, LmtOrdBook> LmtOrdBooks;
    LmtOrdBooks _lmt_ord_books;

    IMatchSink* _sink;

    double _cancelrate;
    WTSTickCache _tick_cache;
};
