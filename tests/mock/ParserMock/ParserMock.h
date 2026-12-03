/*!
 * \file ParserMock.h
 * \project QuantTrader
 *
 * \brief 模拟行情源插件：支持合成行情（synthetic）、CSV回放（csv）与二进制回放（binary）三种模式
 */
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Includes/IParserApi.h"
#include "Includes/WTSStruct.h"

USING_NS_WTP;

class ParserMock : public IParserApi {
   public:
    ParserMock();
    ~ParserMock() override;

   public:
    bool init(QTVariant* config) override;
    void release() override;

    bool connect() override;
    bool disconnect() override;
    bool isConnected() override;

    void subscribe(const CodeSet& setCodes) override;
    void unsubscribe(const CodeSet& setCodes) override;

    void registerSpi(IParserSpi* listener) override;

   private:
    enum class MockMode {
        Synthetic = 0,
        Csv = 1,
        Binary = 2
    };

    struct SynthState {
        std::string exchg;
        std::string code;
        double pre_close = 10.0;
        double open = 10.0;
        double high = 10.0;
        double low = 10.0;
        double last_price = 10.0;
        double price_tick = 0.01;
        double total_volume = 0.0;
        double total_turnover = 0.0;
        bool initialized = false;
    };

    void workerLoop();
    void runSyntheticLoop();
    void runCsvLoop();
    void runBinaryLoop();

    bool loadCsvTicks(const std::string& filepath, std::vector<WTSTickStruct>& outTicks);
    bool loadBinaryTicks(const std::string& filepath, std::vector<WTSTickStruct>& outTicks);

    void emitTick(WTSTickStruct& tick);
    void sleepInterruptible(uint32_t ms);
    bool isCodeSubscribed(const char* exchg, const char* code);
    void getSimTimestamp(uint32_t& outDate, uint32_t& outTime, uint32_t& outTDate);
    static void advanceSimTime(uint32_t& curDate, uint32_t& curTime, uint32_t stepMs);
    static double roundToTick(double price, double tick);

   private:
    IParserSpi* _sink;
    IBaseDataMgr* _bd_mgr;

    MockMode _mode;
    std::string _file_path;
    uint32_t _interval_ms;
    bool _loop;
    bool _rewrite_time;
    bool _use_local_time;
    uint32_t _start_date;
    uint32_t _start_time;
    uint32_t _time_step_ms;
    double _base_price;
    double _volatility;
    double _default_price_tick;
    uint32_t _seed;

    std::map<std::string, double> _init_prices;
    std::vector<std::string> _cfg_codes;

    std::mutex _mtx_sub;
    CodeSet _subscribed;

    std::atomic<bool> _connected;
    std::atomic<bool> _stopped;
    std::mutex _mtx_wait;
    std::condition_variable _cv_wait;
    std::thread _worker;
};
