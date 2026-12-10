/*!
 * \file WtDataManager.h
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief
 */
#pragma once
#include <memory>
#include <vector>

#include "Includes/FasterDefs.h"
#include "Includes/IDataManager.h"
#include "Includes/IDataReader.h"
#include "Includes/QtDataDef.hpp"

NS_QT_BEGIN
struct DataStoreConfig;
struct DataMgrConfig;
class QTTickData;
class WTSKlineSlice;
class WTSTickSlice;
class IBaseDataMgr;
class IBaseDataMgr;
class QtEngine;

class WtDtMgr : public IDataReaderSink, public IDataManager {
   public:
    WtDtMgr();
    ~WtDtMgr();

   private:
    bool initStore(const DataStoreConfig& cfg);

   public:
    bool init(const DataMgrConfig& cfg, QtEngine* engine, bool bForceCache = false);

    void regsiter_loader(IHisDataLoader* loader) { _loader = loader; }

    void handle_push_quote(const char* stdCode, QTTickData* newTick);

    //////////////////////////////////////////////////////////////////////////
    // IDataManager 接口
    virtual std::unique_ptr<WTSTickSlice> get_tick_slice(const char* stdCode, uint32_t count,
                                                         uint64_t etime = 0) override;
    virtual std::unique_ptr<WTSOrdQueSlice> get_order_queue_slice(const char* stdCode, uint32_t count,
                                                                  uint64_t etime = 0) override;
    virtual std::unique_ptr<WTSOrdDtlSlice> get_order_detail_slice(const char* stdCode, uint32_t count,
                                                                   uint64_t etime = 0) override;
    virtual std::unique_ptr<WTSTransSlice> get_transaction_slice(const char* stdCode, uint32_t count,
                                                                 uint64_t etime = 0) override;
    virtual std::unique_ptr<WTSKlineSlice> get_kline_slice(const char* stdCode, QTKlinePeriod period, uint32_t times,
                                                           uint32_t count, uint64_t etime = 0) override;
    virtual std::unique_ptr<QTTickData> grab_last_tick(const char* stdCode) override;
    virtual double get_adjusting_factor(const char* stdCode, uint32_t uDate) override;

    virtual uint32_t get_adjusting_flag() override;

    //////////////////////////////////////////////////////////////////////////
    // IDataReaderSink
    virtual void on_bar(const char* code, QTKlinePeriod period, QTBarStruct* newBar) override;
    virtual void on_all_bar_updated(uint32_t updateTime) override;

    virtual IBaseDataMgr* get_basedata_mgr() override;
    virtual IHotMgr* get_hot_mgr() override;
    virtual uint32_t get_date() override;
    virtual uint32_t get_min_time() override;
    virtual uint32_t get_secs() override;

    virtual void reader_log(QTLogLevel ll, const char* message) override;

    inline IDataReader* reader() { return _reader; }
    inline IHisDataLoader* loader() { return _loader; }

   private:
    IDataReader* _reader;
    IHisDataLoader* _loader;
    QtEngine* _engine;

    bool _align_by_section;  // 强制小节对齐
    bool _force_cache;       // 强制缓存K线

    wt_hashset<std::string> _subed_basic_bars;
    wt_hashmap<std::string, std::unique_ptr<WTSKlineData>> _bars_cache;  // K线缓存
    wt_hashmap<std::string, QTTickData> _rt_tick_map;                    // 实时tick缓存
    // By Wesley @ 2022.02.11
    // 这个只有后复权tick数据
    // 因为前复权和不复权，都不需要缓存
    wt_hashmap<std::string, std::vector<QTTickStruct>> _ticks_adjusted;  // 复权tick缓存

    typedef struct _NotifyItem {
        char _code[MAX_INSTRUMENT_LENGTH];
        char _period[2] = {0};
        uint32_t _times;
        QTBarStruct* _newBar;

        _NotifyItem(const char* code, char period, uint32_t times, QTBarStruct* newBar)
            : _times(times), _newBar(newBar) {
            qt_strcpy(_code, code);
            _period[0] = period;
        }
    } NotifyItem;

    std::vector<NotifyItem> _bar_notifies;
};

NS_QT_END