#pragma once
#include <memory>
#include "QtDataDef.hpp"

#include "../Includes/QtTypes.h"

NS_QT_BEGIN
class WTSTickSlice;
class WTSKlineSlice;
class QTTickData;
class WTSOrdQueSlice;
class WTSOrdDtlSlice;
class WTSTransSlice;

class IDataManager {
   public:
    virtual std::unique_ptr<WTSTickSlice> get_tick_slice(const char* stdCode, uint32_t count, uint64_t etime = 0) {
        return nullptr;
    }
    virtual std::unique_ptr<WTSOrdQueSlice> get_order_queue_slice(const char* stdCode, uint32_t count,
                                                                  uint64_t etime = 0) {
        return nullptr;
    }
    virtual std::unique_ptr<WTSOrdDtlSlice> get_order_detail_slice(const char* stdCode, uint32_t count,
                                                                   uint64_t etime = 0) {
        return nullptr;
    }
    virtual std::unique_ptr<WTSTransSlice> get_transaction_slice(const char* stdCode, uint32_t count,
                                                                 uint64_t etime = 0) {
        return nullptr;
    }
    virtual std::unique_ptr<WTSKlineSlice> get_kline_slice(const char* stdCode, QTKlinePeriod period, uint32_t times,
                                                           uint32_t count, uint64_t etime = 0) {
        return nullptr;
    }

    virtual std::unique_ptr<QTTickData> grab_last_tick(const char* stdCode) { return nullptr; }

    virtual double get_adjusting_factor(const char* stdCode, uint32_t uDate) { return 1.0; }

    virtual uint32_t get_adjusting_flag() { return 0; }
};

NS_QT_END
