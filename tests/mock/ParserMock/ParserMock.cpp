/*!
 * \file ParserMock.cpp
 * \project QuantTrader
 *
 * \brief 模拟行情源插件实现：支持合成行情（synthetic）、CSV回放（csv）与二进制回放（binary）
 */
#include "ParserMock.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>

#include "Common/Base/StrUtil.hpp"
#include "Common/Base/TimeUtils.hpp"
#include "Common/Base/fmtlib.h"
#include "Includes/IBaseDataMgr.h"
#include "Includes/WTSContractInfo.hpp"
#include "Includes/WTSDataDef.hpp"
#include "Includes/WTSVariant.hpp"

#include "MarketData/WtDataStorage/DataDefine.h"

template <typename... Args>
inline void write_parser_log(IParserSpi* sink, QTLogLevel ll, const char* format, const Args&... args) {
    if (sink == NULL) return;
    const char* buffer = fmtutil::format(format, args...);
    sink->handleParserLog(ll, buffer);
}

extern "C" {
EXPORT_FLAG IParserApi* createParser() { return new ParserMock(); }

EXPORT_FLAG void deleteParser(IParserApi*& parser) {
    if (parser != NULL) {
        delete parser;
        parser = NULL;
    }
}
}

ParserMock::ParserMock()
    : _sink(NULL),
      _bd_mgr(NULL),
      _mode(MockMode::Synthetic),
      _interval_ms(500),
      _loop(false),
      _rewrite_time(false),
      _use_local_time(true),
      _start_date(20260105),
      _start_time(93000000),
      _time_step_ms(500),
      _base_price(10.0),
      _volatility(0.0008),
      _default_price_tick(0.01),
      _seed(42),
      _connected(false),
      _stopped(true) {}

ParserMock::~ParserMock() { release(); }

bool ParserMock::init(QTVariant* config) {
    if (config == NULL) return true;

    std::string modeStr = config->getString("mode");
    if (qt_stricmp(modeStr.c_str(), "csv") == 0) {
        _mode = MockMode::Csv;
    } else if (qt_stricmp(modeStr.c_str(), "binary") == 0 || qt_stricmp(modeStr.c_str(), "bin") == 0) {
        _mode = MockMode::Binary;
    } else {
        _mode = MockMode::Synthetic;
    }

    _file_path = config->getString("file");
    if (config->has("interval_ms")) _interval_ms = config->getUInt32("interval_ms");
    if (config->has("loop")) _loop = config->getBoolean("loop");
    if (config->has("rewrite_time")) _rewrite_time = config->getBoolean("rewrite_time");
    if (config->has("use_local_time")) _use_local_time = config->getBoolean("use_local_time");
    if (config->has("start_date")) _start_date = config->getUInt32("start_date");
    if (config->has("start_time")) _start_time = config->getUInt32("start_time");
    if (config->has("time_step_ms"))
        _time_step_ms = config->getUInt32("time_step_ms");
    else
        _time_step_ms = (_interval_ms > 0) ? _interval_ms : 500;

    if (config->has("base_price")) _base_price = config->getDouble("base_price");
    if (config->has("volatility")) _volatility = config->getDouble("volatility");
    if (config->has("price_tick")) _default_price_tick = config->getDouble("price_tick");
    if (config->has("seed")) _seed = config->getUInt32("seed");

    QTVariant* cfgPrices = config->get("prices");
    if (cfgPrices != NULL && cfgPrices->isObject()) {
        for (const std::string& k : cfgPrices->memberNames()) {
            _init_prices[k] = cfgPrices->getDouble(k.c_str());
        }
    }

    std::string strCodes = config->getString("code");
    if (!strCodes.empty()) {
        StringVector ay = StrUtil::split(strCodes, ",");
        for (const std::string& c : ay) {
            std::string trimmed = StrUtil::trim(c.c_str());
            if (!trimmed.empty()) _cfg_codes.emplace_back(trimmed);
        }
    }

    write_parser_log(_sink, LL_INFO, "[ParserMock] Initialized, mode={}, file='{}', interval_ms={}, loop={}",
                     modeStr.empty() ? "synthetic" : modeStr.c_str(), _file_path.c_str(), _interval_ms,
                     _loop ? "true" : "false");
    return true;
}

void ParserMock::release() { disconnect(); }

bool ParserMock::connect() {
    if (_connected.load()) return true;

    _stopped.store(false);
    _connected.store(true);

    if (_sink != NULL) {
        _sink->handleEvent(WPE_Connect, 0);
        _sink->handleEvent(WPE_Login, 0);
    }

    _worker = std::thread(&ParserMock::workerLoop, this);
    return true;
}

bool ParserMock::disconnect() {
    bool wasConnected = _connected.exchange(false);
    _stopped.store(true);
    _cv_wait.notify_all();

    if (_worker.joinable()) {
        _worker.join();
    }

    if (wasConnected && _sink != NULL) {
        _sink->handleEvent(WPE_Logout, 0);
        _sink->handleEvent(WPE_Close, 0);
    }
    return true;
}

bool ParserMock::isConnected() { return _connected.load(); }

void ParserMock::subscribe(const CodeSet& setCodes) {
    std::lock_guard<std::mutex> lock(_mtx_sub);
    for (const std::string& code : setCodes) {
        _subscribed.insert(code);
    }
    write_parser_log(_sink, LL_INFO, "[ParserMock] Subscribed {} symbols (total={})", setCodes.size(),
                     _subscribed.size());
}

void ParserMock::unsubscribe(const CodeSet& setCodes) {
    std::lock_guard<std::mutex> lock(_mtx_sub);
    for (const std::string& code : setCodes) {
        _subscribed.erase(code);
    }
}

void ParserMock::registerSpi(IParserSpi* listener) {
    _sink = listener;
    if (_sink != NULL) {
        _bd_mgr = _sink->getBaseDataMgr();
    }
}

void ParserMock::sleepInterruptible(uint32_t ms) {
    if (ms == 0 || _stopped.load()) return;
    std::unique_lock<std::mutex> lock(_mtx_wait);
    _cv_wait.wait_for(lock, std::chrono::milliseconds(ms), [this]() { return _stopped.load(); });
}

bool ParserMock::isCodeSubscribed(const char* exchg, const char* code) {
    std::lock_guard<std::mutex> lock(_mtx_sub);
    if (_subscribed.empty()) return true;

    std::string full = fmt::format("{}.{}", exchg, code);
    if (_subscribed.find(full) != _subscribed.end()) return true;
    if (_subscribed.find(code) != _subscribed.end()) return true;
    return false;
}

double ParserMock::roundToTick(double price, double tick) {
    if (tick <= 0.0) return price;
    return std::round(price / tick) * tick;
}

void ParserMock::advanceSimTime(uint32_t& curDate, uint32_t& curTime, uint32_t stepMs) {
    uint32_t hh = curTime / 10000000;
    uint32_t mm = (curTime / 100000) % 100;
    uint32_t ss = (curTime / 1000) % 100;
    uint32_t ms = curTime % 1000;

    uint64_t totalMs = (static_cast<uint64_t>(hh) * 3600ULL + static_cast<uint64_t>(mm) * 60ULL + ss) * 1000ULL + ms;
    totalMs += stepMs;

    const uint64_t dayMs = 24ULL * 3600ULL * 1000ULL;
    if (totalMs >= dayMs) {
        totalMs %= dayMs;
        curDate = TimeUtils::getNextDate(curDate, 1);
    }

    uint32_t newHh = static_cast<uint32_t>(totalMs / 3600000ULL);
    totalMs %= 3600000ULL;
    uint32_t newMm = static_cast<uint32_t>(totalMs / 60000ULL);
    totalMs %= 60000ULL;
    uint32_t newSs = static_cast<uint32_t>(totalMs / 1000ULL);
    uint32_t newMs = static_cast<uint32_t>(totalMs % 1000ULL);

    curTime = newHh * 10000000U + newMm * 100000U + newSs * 1000U + newMs;
}

void ParserMock::getSimTimestamp(uint32_t& outDate, uint32_t& outTime, uint32_t& outTDate) {
    if (_use_local_time) {
        TimeUtils::getDateTime(outDate, outTime);
        outTDate = outDate;
    } else {
        outDate = _start_date;
        outTime = _start_time;
        outTDate = _start_date;
        advanceSimTime(_start_date, _start_time, _time_step_ms);
    }
}

void ParserMock::emitTick(WTSTickStruct& tick) {
    if (_sink == NULL || _stopped.load()) return;

    if (_rewrite_time) {
        uint32_t curDate = 0;
        uint32_t curTime = 0;
        TimeUtils::getDateTime(curDate, curTime);
        tick.action_date = curDate;
        tick.trading_date = curDate;
        tick.action_time = curTime;
    }

    if (tick.trading_date == 0) tick.trading_date = tick.action_date;

    WTSTickData* quote = WTSTickData::create(tick);
    if (quote != NULL) {
        _sink->handleQuote(quote, 1);
        quote->release();
    }
}

void ParserMock::workerLoop() {
    // Give engine a brief moment to finish startup wiring before pushing ticks
    sleepInterruptible(200);
    if (_stopped.load()) return;

    switch (_mode) {
        case MockMode::Csv:
            runCsvLoop();
            break;
        case MockMode::Binary:
            runBinaryLoop();
            break;
        case MockMode::Synthetic:
        default:
            runSyntheticLoop();
            break;
    }
}

void ParserMock::runSyntheticLoop() {
    std::vector<SynthState> states;

    {
        std::lock_guard<std::mutex> lock(_mtx_sub);
        std::vector<std::string> targets;
        if (!_subscribed.empty()) {
            for (const std::string& s : _subscribed) targets.emplace_back(s);
        } else if (!_cfg_codes.empty()) {
            targets = _cfg_codes;
        } else {
            targets.emplace_back("SSE.600000");
        }

        for (const std::string& fullCode : targets) {
            auto parts = StrUtil::split(fullCode, ".");
            if (parts.size() < 2) continue;

            SynthState st;
            st.exchg = parts[0];
            st.code = parts.back();
            st.price_tick = _default_price_tick;

            if (_bd_mgr != NULL) {
                WTSContractInfo* cInfo = _bd_mgr->getContract(st.code.c_str(), st.exchg.c_str());
                if (cInfo != NULL && cInfo->getCommInfo() != NULL && cInfo->getCommInfo()->getPriceTick() > 0.0) {
                    st.price_tick = cInfo->getCommInfo()->getPriceTick();
                }
            }

            std::string key = fmt::format("{}.{}", st.exchg, st.code);
            auto pit = _init_prices.find(key);
            if (pit != _init_prices.end()) {
                st.pre_close = pit->second;
            } else {
                auto pit2 = _init_prices.find(st.code);
                st.pre_close = (pit2 != _init_prices.end()) ? pit2->second : _base_price;
            }

            st.pre_close = roundToTick(st.pre_close, st.price_tick);
            st.open = st.pre_close;
            st.high = st.pre_close;
            st.low = st.pre_close;
            st.last_price = st.pre_close;
            st.initialized = true;
            states.emplace_back(st);
        }
    }

    if (states.empty()) {
        write_parser_log(_sink, LL_WARN, "[ParserMock] Synthetic mode has no valid symbols to emit");
        return;
    }

    write_parser_log(_sink, LL_INFO, "[ParserMock] Synthetic feed started for {} symbols, interval={}ms", states.size(),
                     _interval_ms);

    std::mt19937 rng(_seed);
    std::normal_distribution<double> stepDist(0.0, _volatility);
    std::uniform_int_distribution<int> volDist(1, 30);

    uint64_t tickSeq = 0;
    while (!_stopped.load()) {
        uint32_t curDate = 0;
        uint32_t curTime = 0;
        uint32_t curTDate = 0;
        getSimTimestamp(curDate, curTime, curTDate);

        for (SynthState& st : states) {
            if (_stopped.load()) break;

            double upperLimit = roundToTick(st.pre_close * 1.10, st.price_tick);
            double lowerLimit = std::max(st.price_tick, roundToTick(st.pre_close * 0.90, st.price_tick));

            // Mild mean-reverting random walk + small sine drift to trigger breakout strategies
            double drift = 0.0002 * std::sin(static_cast<double>(tickSeq) * 0.05);
            double shock = stepDist(rng);
            double nextPrice = st.last_price * (1.0 + drift + shock);
            nextPrice = roundToTick(nextPrice, st.price_tick);
            nextPrice = std::max(lowerLimit, std::min(upperLimit, nextPrice));

            st.last_price = nextPrice;
            if (nextPrice > st.high) st.high = nextPrice;
            if (nextPrice < st.low) st.low = nextPrice;

            double vol = static_cast<double>(volDist(rng) * 100);
            double turnover = vol * nextPrice;
            st.total_volume += vol;
            st.total_turnover += turnover;

            WTSTickStruct ts;
            qt_strcpy(ts.exchg, st.exchg.c_str());
            qt_strcpy(ts.code, st.code.c_str());
            ts.price = st.last_price;
            ts.open = st.open;
            ts.high = st.high;
            ts.low = st.low;
            ts.pre_close = st.pre_close;
            ts.upper_limit = upperLimit;
            ts.lower_limit = lowerLimit;
            ts.volume = vol;
            ts.total_volume = st.total_volume;
            ts.turn_over = turnover;
            ts.total_turnover = st.total_turnover;
            ts.action_date = curDate;
            ts.action_time = curTime;
            ts.trading_date = curTDate;

            for (int lvl = 0; lvl < 5; ++lvl) {
                double bidP = roundToTick(st.last_price - st.price_tick * static_cast<double>(lvl + 1), st.price_tick);
                double askP = roundToTick(st.last_price + st.price_tick * static_cast<double>(lvl + 1), st.price_tick);
                ts.bid_prices[lvl] = std::max(lowerLimit, bidP);
                ts.ask_prices[lvl] = std::min(upperLimit, askP);
                ts.bid_qty[lvl] = static_cast<double>((lvl + 2) * 500);
                ts.ask_qty[lvl] = static_cast<double>((lvl + 2) * 500);
            }

            emitTick(ts);
        }

        ++tickSeq;
        sleepInterruptible(_interval_ms);
    }
}

bool ParserMock::loadCsvTicks(const std::string& filepath, std::vector<WTSTickStruct>& outTicks) {
    std::ifstream ifs(filepath);
    if (!ifs.is_open()) {
        write_parser_log(_sink, LL_ERROR, "[ParserMock] Failed to open CSV file: {}", filepath.c_str());
        return false;
    }

    std::string line;
    uint32_t lineNo = 0;
    while (std::getline(ifs, line)) {
        ++lineNo;
        std::string trimmed = StrUtil::trim(line.c_str());
        if (trimmed.empty() || trimmed[0] == '#') continue;

        auto cols = StrUtil::split(trimmed, ",");
        if (cols.size() < 6) continue;

        // Skip header row automatically
        if (lineNo == 1 && (qt_stricmp(StrUtil::trim(cols[0].c_str()).c_str(), "exchg") == 0 ||
                            qt_stricmp(StrUtil::trim(cols[0].c_str()).c_str(), "exchange") == 0)) {
            continue;
        }

        auto getDouble = [&](std::size_t idx, double defVal) -> double {
            if (idx >= cols.size()) return defVal;
            std::string v = StrUtil::trim(cols[idx].c_str());
            if (v.empty()) return defVal;
            return std::strtod(v.c_str(), NULL);
        };
        auto getUInt = [&](std::size_t idx, uint32_t defVal) -> uint32_t {
            if (idx >= cols.size()) return defVal;
            std::string v = StrUtil::trim(cols[idx].c_str());
            if (v.empty()) return defVal;
            return static_cast<uint32_t>(std::strtoul(v.c_str(), NULL, 10));
        };

        WTSTickStruct ts;
        std::string exchg = StrUtil::trim(cols[0].c_str());
        std::string code = StrUtil::trim(cols[1].c_str());
        qt_strcpy(ts.exchg, exchg.c_str());
        qt_strcpy(ts.code, code.c_str());

        ts.action_date = getUInt(2, 0);
        ts.action_time = getUInt(3, 0);
        ts.trading_date = getUInt(4, ts.action_date);
        ts.price = getDouble(5, 0.0);
        ts.open = getDouble(6, ts.price);
        ts.high = getDouble(7, ts.price);
        ts.low = getDouble(8, ts.price);
        ts.pre_close = getDouble(9, ts.price);
        ts.volume = getDouble(10, 100.0);
        ts.total_volume = getDouble(11, ts.volume);
        ts.turn_over = getDouble(12, ts.volume * ts.price);
        ts.total_turnover = getDouble(13, ts.turn_over);

        double tickSz = _default_price_tick;
        ts.bid_prices[0] = getDouble(14, std::max(tickSz, ts.price - tickSz));
        ts.bid_qty[0] = getDouble(15, 1000.0);
        ts.ask_prices[0] = getDouble(16, ts.price + tickSz);
        ts.ask_qty[0] = getDouble(17, 1000.0);
        ts.upper_limit = roundToTick(ts.pre_close * 1.10, tickSz);
        ts.lower_limit = std::max(tickSz, roundToTick(ts.pre_close * 0.90, tickSz));

        outTicks.emplace_back(ts);
    }

    return !outTicks.empty();
}

void ParserMock::runCsvLoop() {
    if (_file_path.empty()) {
        write_parser_log(_sink, LL_ERROR, "[ParserMock] CSV mode requires 'file' path in config");
        return;
    }

    std::vector<WTSTickStruct> ticks;
    if (!loadCsvTicks(_file_path, ticks)) {
        write_parser_log(_sink, LL_ERROR, "[ParserMock] No valid ticks loaded from CSV: {}", _file_path.c_str());
        return;
    }

    write_parser_log(_sink, LL_INFO, "[ParserMock] CSV replay started: {} ticks from {}, interval={}ms, loop={}",
                     ticks.size(), _file_path.c_str(), _interval_ms, _loop ? "true" : "false");

    do {
        for (const WTSTickStruct& src : ticks) {
            if (_stopped.load()) break;
            if (!isCodeSubscribed(src.exchg, src.code)) continue;

            WTSTickStruct copy = src;
            emitTick(copy);
            sleepInterruptible(_interval_ms);
        }
    } while (_loop && !_stopped.load());

    write_parser_log(_sink, LL_INFO, "[ParserMock] CSV replay finished");
}

bool ParserMock::loadBinaryTicks(const std::string& filepath, std::vector<WTSTickStruct>& outTicks) {
    std::ifstream ifs(filepath, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) {
        write_parser_log(_sink, LL_ERROR, "[ParserMock] Failed to open binary file: {}", filepath.c_str());
        return false;
    }

    std::streamsize fileSize = ifs.tellg();
    if (fileSize <= 0) return false;
    ifs.seekg(0, std::ios::beg);

    std::string raw(static_cast<std::size_t>(fileSize), '\0');
    if (!ifs.read(&raw[0], fileSize)) return false;

    std::size_t offset = 0;
    bool isOldStruct = false;

    // Auto-detect WonderTrader DataDefine BlockHeader (&^%$#@!\0)
    if (raw.size() >= sizeof(BlockHeader) && std::memcmp(raw.data(), BLK_FLAG, FLAG_SIZE) == 0) {
        const BlockHeader* hdr = reinterpret_cast<const BlockHeader*>(raw.data());
        if (hdr->is_compressed()) {
            write_parser_log(_sink, LL_ERROR,
                             "[ParserMock] Compressed .dsb block is not directly supported in binary replay; "
                             "please supply uncompressed RT/His tick block or raw WTSTickStruct stream");
            return false;
        }
        isOldStruct = hdr->is_old_version();
        if (hdr->_type == BT_RT_Ticks) {
            offset = sizeof(RTDayBlockHeader);
        } else {
            offset = sizeof(BlockHeader);
        }
    }

    if (offset >= raw.size()) return false;
    const char* dataPtr = raw.data() + offset;
    std::size_t payloadBytes = raw.size() - offset;

    if (isOldStruct) {
        std::size_t cnt = payloadBytes / sizeof(WTSTickStructOld);
        outTicks.reserve(cnt);
        const WTSTickStructOld* arr = reinterpret_cast<const WTSTickStructOld*>(dataPtr);
        for (std::size_t i = 0; i < cnt; ++i) {
            WTSTickStruct ts;
            ts = arr[i];
            if (ts.code[0] != '\0') outTicks.emplace_back(ts);
        }
    } else {
        std::size_t cnt = payloadBytes / sizeof(WTSTickStruct);
        outTicks.reserve(cnt);
        const WTSTickStruct* arr = reinterpret_cast<const WTSTickStruct*>(dataPtr);
        for (std::size_t i = 0; i < cnt; ++i) {
            if (arr[i].code[0] != '\0') outTicks.emplace_back(arr[i]);
        }
    }

    return !outTicks.empty();
}

void ParserMock::runBinaryLoop() {
    if (_file_path.empty()) {
        write_parser_log(_sink, LL_ERROR, "[ParserMock] Binary mode requires 'file' path in config");
        return;
    }

    std::vector<WTSTickStruct> ticks;
    if (!loadBinaryTicks(_file_path, ticks)) {
        write_parser_log(_sink, LL_ERROR, "[ParserMock] No valid ticks loaded from binary file: {}",
                         _file_path.c_str());
        return;
    }

    write_parser_log(_sink, LL_INFO, "[ParserMock] Binary replay started: {} ticks from {}, interval={}ms, loop={}",
                     ticks.size(), _file_path.c_str(), _interval_ms, _loop ? "true" : "false");

    do {
        for (const WTSTickStruct& src : ticks) {
            if (_stopped.load()) break;
            if (!isCodeSubscribed(src.exchg, src.code)) continue;

            WTSTickStruct copy = src;
            emitTick(copy);
            sleepInterruptible(_interval_ms);
        }
    } while (_loop && !_stopped.load());

    write_parser_log(_sink, LL_INFO, "[ParserMock] Binary replay finished");
}
