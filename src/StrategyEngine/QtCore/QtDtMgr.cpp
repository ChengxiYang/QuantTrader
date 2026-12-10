/*!
 * \file WtDataManager.cpp
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief
 */
#include "QtDtMgr.h"

#include "Common/Base/CodeHelper.hpp"
#include "Common/Base/StrUtil.hpp"
#include "Includes/QtConfig.hpp"
#include "Includes/QtDataDef.hpp"

#include "Common/Tools/QtDataFactory.h"
#include "Common/Tools/QtHelper.h"
#include "Common/Tools/QtLogger.h"

#include "QtEngine.h"

WTSDataFactory g_dataFact;

WtDtMgr::WtDtMgr() : _reader(NULL), _loader(NULL), _engine(NULL), _align_by_section(false), _force_cache(false) {}

WtDtMgr::~WtDtMgr() = default;

bool WtDtMgr::initStore(const DataStoreConfig& cfg) {
    if (cfg.module.empty()) {
        WTSLogger::info("No external data store module configured; running in in-memory mode");
        return true;
    }

    std::string module = WtHelper::getInstDir() + DLLHelper::wrap_module(cfg.module.c_str());

    DllHandle hInst = DLLHelper::load_library(module.c_str());
    if (hInst == NULL) {
        WTSLogger::error("Loading data reader module {} failed", module.c_str());
        return false;
    }

    FuncCreateDataReader funcCreator = (FuncCreateDataReader)DLLHelper::get_symbol(hInst, "createDataReader");
    if (funcCreator == NULL) {
        WTSLogger::error("Loading data reader module {} failed, entrance function createDataReader not found",
                         module.c_str());
        DLLHelper::free_library(hInst);
        return false;
    }

    _reader = funcCreator();
    if (_reader == NULL) {
        WTSLogger::error("Creating instance of data reader module {} failed", module.c_str());
        DLLHelper::free_library(hInst);
        return false;
    }

    _reader->init(cfg, this, _loader);

    return true;
}

bool WtDtMgr::init(const DataMgrConfig& cfg, QtEngine* engine, bool bForceCache /* = false */) {
    _engine = engine;

    _align_by_section = cfg.align_by_section;

    _force_cache = bForceCache;

    WTSLogger::info("Resampled bars will be aligned by section: {}", _align_by_section ? "yes" : " no");

    WTSLogger::info("Force to cache bars: {}", _force_cache ? "yes" : " no");

    return initStore(cfg.store);
}

void WtDtMgr::on_all_bar_updated(uint32_t updateTime) {
    if (_bar_notifies.empty()) return;

    WTSLogger::debug("All bars updated, on_bar will be triggered");

    for (const NotifyItem& item : _bar_notifies) {
        _engine->on_bar(item._code, item._period, item._times, item._newBar);
    }

    _bar_notifies.clear();
}

IBaseDataMgr* WtDtMgr::get_basedata_mgr() { return _engine->get_basedata_mgr(); }

IHotMgr* WtDtMgr::get_hot_mgr() { return _engine->get_hot_mgr(); }

uint32_t WtDtMgr::get_date() { return _engine->get_date(); }

uint32_t WtDtMgr::get_min_time() { return _engine->get_min_time(); }

uint32_t WtDtMgr::get_secs() { return _engine->get_secs(); }

void WtDtMgr::reader_log(QTLogLevel ll, const char* message) { WTSLogger::log_raw(ll, message); }

void WtDtMgr::on_bar(const char* code, QTKlinePeriod period, QTBarStruct* newBar) {
    std::string key_pattern = fmt::format("{}-{}", code, period);

    char speriod;
    uint32_t times = 1;
    switch (period) {
        case KP_Minute1:
            speriod = 'm';
            times = 1;
            break;
        case KP_Minute5:
            speriod = 'm';
            times = 5;
            break;
        default:
            speriod = 'd';
            times = 1;
            break;
    }

    if (_subed_basic_bars.find(key_pattern) != _subed_basic_bars.end()) {
        // 如果是基础周期, 直接触发on_bar事件
        //_engine->on_bar(code, speriod.c_str(), times, newBar);
        // 更新完K线以后, 统一通知交易引擎
        _bar_notifies.emplace_back(NotifyItem(code, speriod, times, newBar));
    }

    // 然后再处理非基础周期
    if (_bars_cache.empty()) return;

    WTSSessionInfo* sInfo = _engine->get_session_info(code, true);

    for (auto it = _bars_cache.begin(); it != _bars_cache.end(); it++) {
        const char* key = it->first.c_str();
        if (memcmp(key, key_pattern.c_str(), key_pattern.size()) != 0) continue;

        WTSKlineData* kData = it->second.get();
        if (kData->times() != 1) {
            g_dataFact.updateKlineData(kData, newBar, sInfo, _align_by_section);
            if (kData->isClosed()) {
                // 如果基础周期K线的时间和自定义周期K线的时间一致, 说明K线关闭了
                // 这里也要触发on_bar事件
                QTBarStruct* lastBar = kData->at(-1);
                //_engine->on_bar(code, speriod.c_str(), times, lastBar);
                // 更新完K线以后, 统一通知交易引擎
                _bar_notifies.emplace_back(NotifyItem(code, speriod, times * kData->times(), lastBar));
            }
        } else {
            // 如果是强制缓存的一倍周期，直接压到缓存队列里
            kData->getDataRef().emplace_back(*newBar);
            _bar_notifies.emplace_back(NotifyItem(code, speriod, times, newBar));
        }
    }
}

void WtDtMgr::handle_push_quote(const char* stdCode, QTTickData* newTick) {
    if (newTick == NULL) return;

    _rt_tick_map[stdCode] = *newTick;

    auto it = _ticks_adjusted.find(stdCode);
    if (it != _ticks_adjusted.end()) {
        it->second.emplace_back(newTick->getTickStruct());
    }
}

std::unique_ptr<QTTickData> WtDtMgr::grab_last_tick(const char* code) {
    auto it = _rt_tick_map.find(code);
    if (it == _rt_tick_map.end()) return nullptr;

    return std::make_unique<QTTickData>(it->second);
}

double WtDtMgr::get_adjusting_factor(const char* stdCode, uint32_t uDate) {
    if (_reader) return _reader->getAdjFactorByDate(stdCode, uDate);

    return 1.0;
}

uint32_t WtDtMgr::get_adjusting_flag() {
    static uint32_t flag = UINT_MAX;
    if (flag == UINT_MAX) {
        if (_reader)
            flag = _reader->getAdjustingFlag();
        else
            flag = 0;
    }

    return flag;
}

std::unique_ptr<WTSTickSlice> WtDtMgr::get_tick_slice(const char* stdCode, uint32_t count, uint64_t etime /* = 0 */) {
    if (_reader == NULL) return nullptr;

    /*
     *	By Wesley @ 2022.02.11
     *	这里要重新处理一下
     *	如果是不复权或者前复权，则直接读取底层的实时缓存即可
     */
    auto len = strlen(stdCode);
    bool isHFQ = (stdCode[len - 1] == SUFFIX_HFQ);

    // 不是后复权，缓存直接用底层缓存
    if (!isHFQ) return _reader->readTickSlice(stdCode, count, etime);

    // 先转成不带+的标准代码
    std::string pureStdCode(stdCode, len - 1);

    // 如果缓存没有，先重新生成一下缓存
    auto it = _ticks_adjusted.find(pureStdCode);
    if (it == _ticks_adjusted.end()) {
        // 先读取全部tick数据
        double factor = _engine->get_exright_factor(stdCode, NULL);
        auto slice = _reader->readTickSlice(pureStdCode.c_str(), 999999, etime);
        std::vector<QTTickStruct> ayTicks;
        ayTicks.resize(slice->size());
        std::size_t offset = 0;
        for (std::size_t bIdx = 0; bIdx < slice->get_block_counts(); bIdx++) {
            memcpy(&ayTicks[0] + offset, slice->get_block_addr(bIdx),
                   slice->get_block_size(bIdx) * sizeof(QTTickStruct));
            offset += slice->get_block_size(bIdx);
        }

        // 缓存的数据做一个复权处理
        for (QTTickStruct& tick : ayTicks) {
            tick.price *= factor;
            tick.open *= factor;
            tick.high *= factor;
            tick.low *= factor;
        }

        // 添加到缓存中
        it = _ticks_adjusted.emplace(pureStdCode, std::move(ayTicks)).first;
    }

    uint32_t curDate, curTime, curSecs;
    if (etime == 0) {
        curDate = get_date();
        curTime = get_min_time();
        curSecs = get_secs();

        etime = (uint64_t)curDate * 1000000000 + curTime * 100000 + curSecs;
    } else {
        // 20190807124533900
        curDate = (uint32_t)(etime / 1000000000);
        curTime = (uint32_t)(etime % 1000000000) / 100000;
        curSecs = (uint32_t)(etime % 100000);
    }

    // 比较时间的对象
    QTTickStruct eTick;
    eTick.action_date = curDate;
    eTick.action_time = curTime * 100000 + curSecs;

    auto& ticks = it->second;

    QTTickStruct* pTick =
        std::lower_bound(&ticks.front(), &ticks.back(), eTick, [](const QTTickStruct& a, const QTTickStruct& b) {
            if (a.action_date != b.action_date)
                return a.action_date < b.action_date;
            else
                return a.action_time < b.action_time;
        });

    uint32_t eIdx = pTick - &ticks.front();

    // 如果光标定位的tick时间比目标时间打, 则全部回退一个
    if (pTick->action_date > eTick.action_date || pTick->action_time > eTick.action_time) {
        pTick--;
        eIdx--;
    }

    uint32_t cnt = min(eIdx + 1, count);
    uint32_t sIdx = eIdx + 1 - cnt;
    return WTSTickSlice::create(stdCode, &ticks.front() + sIdx, cnt);
}

std::unique_ptr<WTSOrdQueSlice> WtDtMgr::get_order_queue_slice(const char* stdCode, uint32_t count,
                                                               uint64_t etime /* = 0 */) {
    if (_reader == NULL) return nullptr;

    return _reader->readOrdQueSlice(stdCode, count, etime);
}

std::unique_ptr<WTSOrdDtlSlice> WtDtMgr::get_order_detail_slice(const char* stdCode, uint32_t count,
                                                                uint64_t etime /* = 0 */) {
    if (_reader == NULL) return nullptr;

    return _reader->readOrdDtlSlice(stdCode, count, etime);
}

std::unique_ptr<WTSTransSlice> WtDtMgr::get_transaction_slice(const char* stdCode, uint32_t count,
                                                              uint64_t etime /* = 0 */) {
    if (_reader == NULL) return nullptr;

    return _reader->readTransSlice(stdCode, count, etime);
}

std::unique_ptr<WTSKlineSlice> WtDtMgr::get_kline_slice(const char* stdCode, QTKlinePeriod period, uint32_t times,
                                                        uint32_t count, uint64_t etime /* = 0 */) {
    if (_reader == NULL) return nullptr;

    thread_local static char key[64] = {0};
    fmtutil::format_to(key, "{}-{}", stdCode, (uint32_t)period);

    // 如果不强制缓存，并且重采样倍数为1，则直接读取slice返回
    if (times == 1 && !_force_cache) {
        _subed_basic_bars.insert(key);

        return _reader->readKlineSlice(stdCode, period, count, etime);
    }

    // 只有非基础周期的会进到下面的步骤
    WTSSessionInfo* sInfo = _engine->get_session_info(stdCode, true);

    fmtutil::format_to(key, "{}-{}-{}", stdCode, (uint32_t)period, times);

    auto bit = _bars_cache.find(key);
    WTSKlineData* kData = (bit != _bars_cache.end()) ? bit->second.get() : nullptr;
    // 如果缓存里的K线条数大于请求的条数, 则直接返回
    if (kData == nullptr || kData->size() < count) {
        uint32_t realCount = times == 1 ? count : (count * times + times);
        auto rawData = _reader->readKlineSlice(stdCode, period, realCount, etime);
        std::unique_ptr<WTSKlineData> newKData;
        if (rawData != nullptr && rawData->size() > 0) {
            if (times != 1) {
                newKData = g_dataFact.extractKlineData(rawData.get(), period, times, sInfo, true, _align_by_section);
            } else {
                newKData = WTSKlineData::create(stdCode, rawData->size());
                newKData->setPeriod(period, 1);
                newKData->setClosed(true);
                QTBarStruct* pBar = newKData->getDataRef().data();
                for (uint32_t bIdx = 0; bIdx < rawData->get_block_counts(); bIdx++) {
                    memcpy(pBar, rawData->get_block_addr(bIdx), sizeof(QTBarStruct) * rawData->get_block_size(bIdx));
                    pBar += rawData->get_block_size(bIdx);
                }
            }
        } else {
            return nullptr;
        }

        if (newKData) {
            kData = newKData.get();
            _bars_cache[key] = std::move(newKData);
            if (times != 1)
                WTSLogger::debug("{} bars of {} resampled every {} bars: {} -> {}", PERIOD_NAME[period], stdCode, times,
                                 realCount, kData->size());
        }
    }

    /*
     *	By Wesley @ 2023.03.03
     *	当多周期K线跨越小节时，如果重启了组合
     *	这个时候就会在启动的时候拉到一条未闭合的K线
     *	但是未闭合的K线等一下还会重新推一遍
     *	所以这里必须要做一个修正
     *	只处理已经闭合的K线
     */
    uint32_t closedSz = kData->size();
    if (closedSz > 0 && !kData->isClosed()) closedSz--;

    int32_t sIdx = 0;
    uint32_t rtCnt = min(closedSz, count);
    sIdx = closedSz - rtCnt;
    QTBarStruct* rtHead = kData->at(sIdx);
    return WTSKlineSlice::create(stdCode, period, times, rtHead, rtCnt);
}
