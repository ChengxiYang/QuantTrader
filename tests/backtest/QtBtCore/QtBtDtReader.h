#pragma once
#include <stdint.h>
#include <string>

#include "Common/Base/BoostMappingFile.hpp"
#include "Common/Base/StdUtils.hpp"
#include "Includes/FasterDefs.h"
#include "Includes/IBtDtReader.h"

#include "Includes/DataDefine.h"

NS_QT_BEGIN
struct DataStoreConfig;
class WTSTickSlice;
class WTSKlineSlice;
class WTSOrdDtlSlice;
class WTSOrdQueSlice;
class WTSTransSlice;
class WTSArray;

class IBaseDataMgr;
class IHotMgr;
typedef std::shared_ptr<BoostMappingFile> BoostMFPtr;

class WtBtDtReader : public IBtDtReader {
   public:
    WtBtDtReader();
    virtual ~WtBtDtReader();

    //////////////////////////////////////////////////////////////////////////
    // IBtDtReader
   public:
    virtual void init(const DataStoreConfig& cfg, IBtDtReaderSink* sink) override;

    virtual bool read_raw_bars(const char* exchg, const char* code, QTKlinePeriod period, std::string& buffer) override;
    virtual bool read_raw_ticks(const char* exchg, const char* code, uint32_t uDate, std::string& buffer) override;

    virtual bool read_raw_order_details(const char* exchg, const char* code, uint32_t uDate,
                                        std::string& buffer) override;
    virtual bool read_raw_order_queues(const char* exchg, const char* code, uint32_t uDate,
                                       std::string& buffer) override;
    virtual bool read_raw_transactions(const char* exchg, const char* code, uint32_t uDate,
                                       std::string& buffer) override;

   private:
    std::string _base_dir;
};

NS_QT_END