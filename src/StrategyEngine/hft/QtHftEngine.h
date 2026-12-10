#pragma once
#include <atomic>
#include <thread>

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winterference-size"
#endif
#include "Common/ThirdParty/rigtorp/SPSCQueue.h"
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12
#pragma GCC diagnostic pop
#endif
#include "Includes/IHftStraCtx.h"
#include "Includes/QtConfig.hpp"

#include "StrategyEngine/QtCore/QtEngine.h"

NS_QT_BEGIN

class WtHftRtTicker;

typedef std::shared_ptr<IHftStraCtx> HftContextPtr;

enum class HftEventType : uint8_t {
    Quote = 0,
    OrderDetail = 1,
    OrderQueue = 2,
    Transaction = 3,
};

struct alignas(64) HftMarketEvent {
    HftEventType type;
    WTSContractInfo* contract;
    union {
        QTTickStruct tick;
        QTSOrdertruct orddtl;
        QTOrdQueStruct ordque;
        QTTransStruct trans;
    };

    HftMarketEvent() noexcept : type(HftEventType::Quote), contract(nullptr), tick() {}

    HftMarketEvent(const HftMarketEvent& rhs) noexcept : type(rhs.type), contract(rhs.contract) {
        switch (type) {
            case HftEventType::Quote:
                tick = rhs.tick;
                break;
            case HftEventType::OrderDetail:
                orddtl = rhs.orddtl;
                break;
            case HftEventType::OrderQueue:
                ordque = rhs.ordque;
                break;
            case HftEventType::Transaction:
                trans = rhs.trans;
                break;
        }
    }

    HftMarketEvent& operator=(const HftMarketEvent& rhs) noexcept {
        if (this != &rhs) {
            type = rhs.type;
            contract = rhs.contract;
            switch (type) {
                case HftEventType::Quote:
                    tick = rhs.tick;
                    break;
                case HftEventType::OrderDetail:
                    orddtl = rhs.orddtl;
                    break;
                case HftEventType::OrderQueue:
                    ordque = rhs.ordque;
                    break;
                case HftEventType::Transaction:
                    trans = rhs.trans;
                    break;
            }
        }
        return *this;
    }

    ~HftMarketEvent() noexcept {}
};

class WtHftEngine : public QtEngine {
   public:
    WtHftEngine();
    virtual ~WtHftEngine();

   public:
    //////////////////////////////////////////////////////////////////////////
    // WtEngine 接口
    virtual void init(const EnvConfig& cfg, IBaseDataMgr* bdMgr, WtDtMgr* dataMgr, IHotMgr* hotMgr,
                      EventNotifier* notifier) override;

    virtual void run() override;

    virtual void handle_push_quote(QTTickData* newTick) override;
    virtual void handle_push_order_detail(WTSOrdDtlData* curOrdDtl) override;
    virtual void handle_push_order_queue(WTSOrdQueData* curOrdQue) override;
    virtual void handle_push_transaction(WTSTransData* curTrans) override;

    virtual void on_tick(const char* stdCode, QTTickData* curTick) override;

    virtual void on_bar(const char* stdCode, const char* period, uint32_t times, QTBarStruct* newBar) override;

    virtual void on_session_begin() override;

    virtual void on_session_end() override;

   public:
    std::unique_ptr<WTSOrdQueSlice> get_order_queue_slice(uint32_t sid, const char* stdCode, uint32_t count);
    std::unique_ptr<WTSOrdDtlSlice> get_order_detail_slice(uint32_t sid, const char* stdCode, uint32_t count);
    std::unique_ptr<WTSTransSlice> get_transaction_slice(uint32_t sid, const char* stdCode, uint32_t count);

   public:
    void on_minute_end(uint32_t curDate, uint32_t curTime);

    void addContext(HftContextPtr ctx);

    HftContextPtr getContext(uint32_t id);

    void sub_order_queue(uint32_t sid, const char* stdCode);
    void sub_order_detail(uint32_t sid, const char* stdCode);
    void sub_transaction(uint32_t sid, const char* stdCode);

   private:
    void spsc_consumer_loop();
    void process_quote(QTTickData* newTick);
    void process_order_detail(WTSOrdDtlData* curOrdDtl);
    void process_order_queue(WTSOrdQueData* curOrdQue);
    void process_transaction(WTSTransData* curTrans);

    typedef wt_hashmap<uint32_t, HftContextPtr> ContextMap;
    ContextMap _ctx_map;

    WtHftRtTicker* _tm_ticker;
    EnvConfig _cfg;

    StraSubMap _ordque_sub_map;  // 委托队列订阅表
    StraSubMap _orddtl_sub_map;  // 委托明细订阅表
    StraSubMap _trans_sub_map;   // 成交明细订阅表

    // Low-latency SPSC RingBuffer & pinned consumer thread
    rigtorp::SPSCQueue<HftMarketEvent> _spsc_queue{65536};
    std::thread _spsc_thread;
    std::atomic<bool> _spsc_running{false};
    bool _spsc_enabled{true};
    bool _busy_spin{false};
    int32_t _engine_core{-1};
    std::atomic<uint64_t> _spsc_drops{0};
};

NS_QT_END