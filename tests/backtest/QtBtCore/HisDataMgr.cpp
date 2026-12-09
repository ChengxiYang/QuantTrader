#include "HisDataMgr.h"

#include "Common/Base/DLLHelper.hpp"
#include "Includes/QtConfig.hpp"

#include "Common/Tools/QtLogger.h"

#include "QtBtDtReader.h"
#include "Common/Tools/QtHelper.h"

HisDataMgr::~HisDataMgr() {
    if (_own_reader && _reader != NULL) {
        delete _reader;
        _reader = NULL;
    }
}

void HisDataMgr::reader_log(QTLogLevel ll, const char* message) { WTSLogger::log_raw(ll, message); }

bool HisDataMgr::init(const DataStoreConfig& cfg) {
    if (cfg.module.empty() || cfg.module == "QtDataStorage") {
        _reader = new WtBtDtReader();
        _own_reader = true;
        WTSLogger::debug("Using built-in WtBtDtReader for backtest data storage");
    } else {
        std::string module = WtHelper::getInstDir() + DLLHelper::wrap_module(cfg.module.c_str());
        DllHandle libParser = DLLHelper::load_library(module.c_str());
        if (libParser) {
            FuncCreateBtDtReader pFuncCreator =
                (FuncCreateBtDtReader)DLLHelper::get_symbol(libParser, "createBtDtReader");
            if (pFuncCreator == NULL) {
                WTSLogger::error(
                    "Initializing of backtest data reader failed: function createBtDtReader not found...");
            } else {
                _reader = pFuncCreator();
            }

            WTSLogger::debug("Back data storage module {} loaded", module);
        } else {
            WTSLogger::error("Loading back data storage module {} failed", module);
        }
    }

    if (_reader == NULL) return false;

    _reader->init(cfg, this);

    return true;
}

bool HisDataMgr::load_raw_bars(const char* exchg, const char* code, QTKlinePeriod period, FuncLoadDataCallback cb) {
    if (_reader == NULL) {
        WTSLogger::log_raw(LL_ERROR, "Backtest Data Reader not initialized");
        return false;
    }

    std::string buffer;
    bool bSucc = _reader->read_raw_bars(exchg, code, period, buffer);
    if (bSucc) cb(buffer);
    return bSucc;
}

bool HisDataMgr::load_raw_ticks(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb) {
    if (_reader == NULL) {
        WTSLogger::log_raw(LL_ERROR, "Backtest Data Reader not initialized");
        return false;
    }

    std::string buffer;
    bool bSucc = _reader->read_raw_ticks(exchg, code, uDate, buffer);
    if (bSucc) cb(buffer);
    return bSucc;
}

bool HisDataMgr::load_raw_trans(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb) {
    if (_reader == NULL) {
        WTSLogger::log_raw(LL_ERROR, "Backtest Data Reader not initialized");
        return false;
    }

    std::string buffer;
    bool bSucc = _reader->read_raw_transactions(exchg, code, uDate, buffer);
    if (bSucc) cb(buffer);
    return bSucc;
}

bool HisDataMgr::load_raw_ordque(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb) {
    if (_reader == NULL) {
        WTSLogger::log_raw(LL_ERROR, "Backtest Data Reader not initialized");
        return false;
    }

    std::string buffer;
    bool bSucc = _reader->read_raw_order_queues(exchg, code, uDate, buffer);
    if (bSucc) cb(buffer);
    return bSucc;
}

bool HisDataMgr::load_raw_orddtl(const char* exchg, const char* code, uint32_t uDate, FuncLoadDataCallback cb) {
    if (_reader == NULL) {
        WTSLogger::log_raw(LL_ERROR, "Backtest Data Reader not initialized");
        return false;
    }

    std::string buffer;
    bool bSucc = _reader->read_raw_order_details(exchg, code, uDate, buffer);
    if (bSucc) cb(buffer);
    return bSucc;
}