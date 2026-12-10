#pragma once
#include <memory>

#include "Includes/FasterDefs.h"
#include "Includes/IParserApi.h"
#include "Includes/QtConfig.hpp"

NS_QT_BEGIN
class IHotMgr;

class IParserStub {
   public:
    virtual void handle_push_quote(QTTickData* curTick) {}

    virtual void handle_push_order_detail(WTSOrdDtlData* curOrdDtl) {}
    virtual void handle_push_order_queue(WTSOrdQueData* curOrdQue) {}
    virtual void handle_push_transaction(WTSTransData* curTrans) {}
};

class ParserAdapter : public IParserSpi {
    ParserAdapter(const ParserAdapter&) = delete;
    ParserAdapter& operator=(const ParserAdapter&) = delete;

   public:
    ParserAdapter();
    ~ParserAdapter();

   public:
    bool init(const char* id, const ParserConfig& cfg, IParserStub* stub, IBaseDataMgr* bgMgr, IHotMgr* hotMgr = NULL);

    bool initExt(const char* id, IParserApi* api, IParserStub* stub, IBaseDataMgr* bgMgr, IHotMgr* hotMgr = NULL);

    void release();

    bool run();

    const char* id() const { return _id.c_str(); }

   public:
    virtual void handleSymbolList(const std::vector<WTSContractInfo*>& aySymbols) override {}

    /*
     *	处理实时行情
     *	@quote		实时行情
     *	@bNeedSlice	是否需要切片,如果是从外部接入的快照行情数据,则需要切片,如果是内部广播的就不需要切片
     */
    virtual void handleQuote(QTTickData* quote, uint32_t procFlag) override;

    /*
     *	处理委托队列数据（股票level2）
     *	@ordQueData	委托对垒数据
     */
    virtual void handleOrderQueue(WTSOrdQueData* ordQueData) override;

    /*
     *	处理逐笔委托数据（股票level2）
     *	@ordDetailData	逐笔委托数据
     */
    virtual void handleOrderDetail(WTSOrdDtlData* ordDetailData) override;

    /*
     *	处理逐笔成交数据
     *	@transData	逐笔成交数据
     */
    virtual void handleTransaction(WTSTransData* transData) override;

    virtual void handleParserLog(QTLogLevel ll, const char* message) override;

    virtual IBaseDataMgr* getBaseDataMgr() override { return _bd_mgr; }

   private:
    IParserApi* _parser_api;
    FuncDeleteParser _remover;

    bool _stopped;

    /*
     *	检查时间设置项
     *	如果为true，则在收到行情的时候进行时间检查
     *	主要适用于直接从行情源接入
     *	因为直接从行情源接入很可能会有错误时间戳的数据进来
     *	该选项默认为false
     */
    bool _check_time;
    int32_t _pin_core;

    typedef wt_hashset<std::string> ExchgFilter;
    ExchgFilter _exchg_filter;
    ExchgFilter _code_filter;
    IBaseDataMgr* _bd_mgr;
    IHotMgr* _hot_mgr;
    IParserStub* _stub;
    ParserConfig _cfg;
    bool _inited = false;
    std::string _id;
};

typedef std::shared_ptr<ParserAdapter> ParserAdapterPtr;
typedef wt_hashmap<std::string, ParserAdapterPtr> ParserAdapterMap;

class ParserAdapterMgr {
   public:
    ParserAdapterMgr() = default;
    ParserAdapterMgr(const ParserAdapterMgr&) = delete;
    ParserAdapterMgr& operator=(const ParserAdapterMgr&) = delete;

   public:
    void release();

    void run();

    ParserAdapterPtr getAdapter(const char* id);

    bool addAdapter(const char* id, ParserAdapterPtr& adapter);

   public:
    ParserAdapterMap _adapters;
};

NS_QT_END