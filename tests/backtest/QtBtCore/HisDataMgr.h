#pragma once
#include <functional>

#include "Includes/IBtDtReader.h"

typedef std::function<void(std::string&)> FuncLoadDataCallback;

NS_QT_BEGIN
struct DataStoreConfig;
NS_QT_END

USING_NS_QT;

class HisDataMgr : public IBtDtReaderSink {
   public:
    HisDataMgr() : _reader(NULL), _own_reader(false) {}
    ~HisDataMgr();

   public:
    virtual void reader_log(QTLogLevel ll, const char* message) override;

   public:
    bool init(const DataStoreConfig& cfg);

    bool load_raw_bars(const char* exchg, const char* code, QTKlinePeriod period, FuncLoadDataCallback cb);

    bool load_raw_ticks(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb);

    bool load_raw_ordque(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb);

    bool load_raw_orddtl(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb);

    bool load_raw_trans(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb);

   private:
    IBtDtReader* _reader;
    bool _own_reader;
};
