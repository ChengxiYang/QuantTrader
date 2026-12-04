#define WIN32_LEAN_AND_MEAN

#include "WtHftEngine.h"

#include "Common/Base/CodeHelper.hpp"
#include "Common/Base/CpuAffinity.hpp"
#include "Common/Base/decimal.h"
#include "Includes/WTSContractInfo.hpp"
#include "Includes/WTSVariant.hpp"

#include "Common/Tools/WTSLogger.h"

#include "StrategyEngine/WtCore/TraderAdapter.h"
#include "StrategyEngine/WtCore/WtDtMgr.h"
#include "StrategyEngine/WtCore/WtHelper.h"
#include "WtHftTicker.h"

#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
namespace rj = rapidjson;

USING_NS_WTP;

WtHftEngine::WtHftEngine() : _cfg(NULL), _tm_ticker(NULL) {}

WtHftEngine::~WtHftEngine() {
    if (_spsc_running.exchange(false, std::memory_order_acq_rel)) {
        if (_spsc_thread.joinable()) _spsc_thread.join();
    }
    if (_tm_ticker) {
        _tm_ticker->stop();
        delete _tm_ticker;
        _tm_ticker = NULL;
    }

    if (_cfg) _cfg->release();
}

void WtHftEngine::init(QTVariant* cfg, IBaseDataMgr* bdMgr, WtDtMgr* dataMgr, IHotMgr* hotMgr,
                       EventNotifier* notifier /* = NULL */) {
    QtEngine::init(cfg, bdMgr, dataMgr, hotMgr, notifier);

    _cfg = cfg;
    _cfg->retain();

    if (_cfg) {
        _spsc_enabled = _cfg->has("spsc_enabled") ? _cfg->getBoolean("spsc_enabled") : true;
        _engine_core = _cfg->has("engine_core") ? _cfg->getInt32("engine_core") : -1;
        _busy_spin = _cfg->has("busy_spin") ? _cfg->getBoolean("busy_spin") : (_engine_core >= 0);
    }
}

void WtHftEngine::run() {
    for (auto it = _ctx_map.begin(); it != _ctx_map.end(); it++) {
        HftContextPtr& ctx = (HftContextPtr&)it->second;
        ctx->on_init();
    }

    _tm_ticker = new WtHftRtTicker(this);
    QTVariant* cfgProd = _cfg->get("product");
    _tm_ticker->init(_data_mgr->reader(), cfgProd->getCString("session"));

    // 启动之前,先把运行中的策略落地
    {
        rj::Document root(rj::kObjectType);
        rj::Document::AllocatorType& allocator = root.GetAllocator();

        rj::Value jStraList(rj::kArrayType);
        for (auto& m : _ctx_map) {
            const HftContextPtr& ctx = m.second;
            jStraList.PushBack(rj::Value(ctx->name(), allocator), allocator);
        }

        root.AddMember("marks", jStraList, allocator);

        rj::Value jChnlList(rj::kArrayType);
        for (auto& m : _adapter_mgr->getAdapters()) {
            const TraderAdapterPtr& adapter = m.second;
            jChnlList.PushBack(rj::Value(adapter->id(), allocator), allocator);
        }

        root.AddMember("channels", jChnlList, allocator);

        root.AddMember("engine", rj::Value("HFT", allocator), allocator);

        std::string filename = WtHelper::getBaseDir();
        filename += "marker.json";

        rj::StringBuffer sb;
        rj::PrettyWriter<rj::StringBuffer> writer(sb);
        root.Accept(writer);
        StdFile::write_file_content(filename.c_str(), sb.GetString());
    }

    _tm_ticker->run();

    if (_spsc_enabled && !_spsc_running.load(std::memory_order_acquire)) {
        _spsc_running.store(true, std::memory_order_release);
        _spsc_thread = std::thread(&WtHftEngine::spsc_consumer_loop, this);
    }
}

void WtHftEngine::handle_push_quote(WTSTickData* newTick) {
    if (!newTick) return;
    if (_spsc_enabled && _spsc_running.load(std::memory_order_acquire)) {
        HftMarketEvent ev;
        ev.type = HftEventType::Quote;
        ev.contract = newTick->getContractInfo();
        ev.tick = newTick->getTickStruct();
        if (!_spsc_queue.try_push(ev)) {
            _spsc_drops.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }
    process_quote(newTick);
}

void WtHftEngine::process_quote(WTSTickData* newTick) {
    if (_tm_ticker) _tm_ticker->on_tick(newTick);
}

void WtHftEngine::handle_push_order_detail(WTSOrdDtlData* curOrdDtl) {
    if (!curOrdDtl) return;
    if (_spsc_enabled && _spsc_running.load(std::memory_order_acquire)) {
        HftMarketEvent ev;
        ev.type = HftEventType::OrderDetail;
        ev.contract = NULL;
        ev.orddtl = curOrdDtl->getOrdDtlStruct();
        if (!_spsc_queue.try_push(ev)) {
            _spsc_drops.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }
    process_order_detail(curOrdDtl);
}

void WtHftEngine::process_order_detail(WTSOrdDtlData* curOrdDtl) {
    const char* stdCode = curOrdDtl->code();
    auto sit = _orddtl_sub_map.find(stdCode);
    if (sit != _orddtl_sub_map.end()) {
        const SubList& sids = sit->second;
        for (auto it = sids.begin(); it != sids.end(); it++) {
            // By Wesley @ 2022.02.07
            // Level2数据一般用于HFT场景，所以不做复权处理
            // 所以不读取订阅标记
            uint32_t sid = it->first;
            auto cit = _ctx_map.find(sid);
            if (cit != _ctx_map.end()) {
                HftContextPtr& ctx = (HftContextPtr&)cit->second;
                ctx->on_order_detail(stdCode, curOrdDtl);
            }
        }
    }
}

void WtHftEngine::handle_push_order_queue(WTSOrdQueData* curOrdQue) {
    if (!curOrdQue) return;
    if (_spsc_enabled && _spsc_running.load(std::memory_order_acquire)) {
        HftMarketEvent ev;
        ev.type = HftEventType::OrderQueue;
        ev.contract = NULL;
        ev.ordque = curOrdQue->getOrdQueStruct();
        if (!_spsc_queue.try_push(ev)) {
            _spsc_drops.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }
    process_order_queue(curOrdQue);
}

void WtHftEngine::process_order_queue(WTSOrdQueData* curOrdQue) {
    const char* stdCode = curOrdQue->code();
    auto sit = _ordque_sub_map.find(stdCode);
    if (sit != _ordque_sub_map.end()) {
        const SubList& sids = sit->second;
        for (auto it = sids.begin(); it != sids.end(); it++) {
            // By Wesley @ 2022.02.07
            // Level2数据一般用于HFT场景，所以不做复权处理
            // 所以不读取订阅标记
            uint32_t sid = it->first;
            auto cit = _ctx_map.find(sid);
            if (cit != _ctx_map.end()) {
                HftContextPtr& ctx = (HftContextPtr&)cit->second;
                ctx->on_order_queue(stdCode, curOrdQue);
            }
        }
    }
}

void WtHftEngine::handle_push_transaction(WTSTransData* curTrans) {
    if (!curTrans) return;
    if (_spsc_enabled && _spsc_running.load(std::memory_order_acquire)) {
        HftMarketEvent ev;
        ev.type = HftEventType::Transaction;
        ev.contract = NULL;
        ev.trans = curTrans->getTransStruct();
        if (!_spsc_queue.try_push(ev)) {
            _spsc_drops.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }
    process_transaction(curTrans);
}

void WtHftEngine::process_transaction(WTSTransData* curTrans) {
    const char* stdCode = curTrans->code();
    auto sit = _trans_sub_map.find(stdCode);
    if (sit != _trans_sub_map.end()) {
        const SubList& sids = sit->second;
        for (auto it = sids.begin(); it != sids.end(); it++) {
            // By Wesley @ 2022.02.07
            // Level2数据一般用于HFT场景，所以不做复权处理
            // 所以不读取订阅标记
            uint32_t sid = it->first;
            auto cit = _ctx_map.find(sid);
            if (cit != _ctx_map.end()) {
                HftContextPtr& ctx = (HftContextPtr&)cit->second;
                ctx->on_transaction(stdCode, curTrans);
            }
        }
    }
}

void WtHftEngine::sub_order_detail(uint32_t sid, const char* stdCode) {
    std::size_t length = strlen(stdCode);
    if (stdCode[length - 1] == SUFFIX_QFQ || stdCode[length - 1] == SUFFIX_HFQ) length--;

    SubList& sids = _orddtl_sub_map[std::string(stdCode, length)];
    sids[sid] = std::make_pair(sid, 0);
}

void WtHftEngine::sub_order_queue(uint32_t sid, const char* stdCode) {
    std::size_t length = strlen(stdCode);
    if (stdCode[length - 1] == SUFFIX_QFQ || stdCode[length - 1] == SUFFIX_HFQ) length--;

    SubList& sids = _ordque_sub_map[std::string(stdCode, length)];
    sids[sid] = std::make_pair(sid, 0);
}

void WtHftEngine::sub_transaction(uint32_t sid, const char* stdCode) {
    std::size_t length = strlen(stdCode);
    if (stdCode[length - 1] == SUFFIX_QFQ || stdCode[length - 1] == SUFFIX_HFQ) length--;

    SubList& sids = _trans_sub_map[std::string(stdCode, length)];
    sids[sid] = std::make_pair(sid, 0);
}

void WtHftEngine::on_tick(const char* stdCode, WTSTickData* curTick) {
    QtEngine::on_tick(stdCode, curTick);

    _data_mgr->handle_push_quote(stdCode, curTick);

    /*
     *	By Wesley @ 2022.02.07
     *	这里做了一个彻底的调整
     *	第一，检查订阅标记，如果标记为0，即无复权模式，则直接按照原始代码触发ontick
     *	第二，如果标记为1，即前复权模式，则将代码转成xxxx-，再触发ontick
     *	第三，如果标记为2，即后复权模式，则将代码转成xxxx+，再把tick数据做一个修正，再触发ontick
     */
    if (_ready) {
        auto sit = _tick_sub_map.find(stdCode);
        if (sit != _tick_sub_map.end()) {
            const SubList& sids = sit->second;
            for (auto it = sids.begin(); it != sids.end(); it++) {
                uint32_t sid = it->first;

                auto cit = _ctx_map.find(sid);
                if (cit != _ctx_map.end()) {
                    HftContextPtr& ctx = (HftContextPtr&)cit->second;
                    uint32_t opt = it->second.second;

                    if (opt == 0) {
                        ctx->on_tick(stdCode, curTick);
                    } else {
                        std::string wCode = stdCode;
                        wCode = fmt::format("{}{}", stdCode, opt == 1 ? SUFFIX_QFQ : SUFFIX_HFQ);
                        if (opt == 1) {
                            ctx->on_tick(wCode.c_str(), curTick);
                        } else  //(opt == 2)
                        {
                            WTSTickData* newTick = WTSTickData::create(curTick->getTickStruct());
                            WTSTickStruct& newTS = newTick->getTickStruct();
                            newTick->setContractInfo(curTick->getContractInfo());

                            // 这里做一个复权因子的处理
                            double factor = get_exright_factor(stdCode, curTick->getContractInfo()->getCommInfo());
                            newTS.open *= factor;
                            newTS.high *= factor;
                            newTS.low *= factor;
                            newTS.price *= factor;

                            _price_map[wCode] = newTS.price;

                            ctx->on_tick(wCode.c_str(), newTick);
                            newTick->release();
                        }
                    }
                }
            }
        }
    }
}

void WtHftEngine::on_bar(const char* stdCode, const char* period, uint32_t times, WTSBarStruct* newBar) {
    thread_local static char key[64] = {0};
    fmtutil::format_to(key, "{}-{}-{}", stdCode, period, times);

    const SubList& sids = _bar_sub_map[key];
    for (auto it = sids.begin(); it != sids.end(); it++) {
        uint32_t sid = it->first;
        auto cit = _ctx_map.find(sid);
        if (cit != _ctx_map.end()) {
            HftContextPtr& ctx = (HftContextPtr&)cit->second;
            ctx->on_bar(stdCode, period, times, newBar);
        }
    }
}

void WtHftEngine::on_session_begin() {
    WTSLogger::info("Trading day {} begun", _cur_tdate);
    QtEngine::on_session_begin();

    for (auto it = _ctx_map.begin(); it != _ctx_map.end(); it++) {
        HftContextPtr& ctx = (HftContextPtr&)it->second;
        ctx->on_session_begin(_cur_tdate);
    }

    if (_evt_listener) _evt_listener->on_session_event(_cur_tdate, true);

    _ready = true;
}

void WtHftEngine::on_session_end() {
    QtEngine::on_session_end();

    for (auto it = _ctx_map.begin(); it != _ctx_map.end(); it++) {
        HftContextPtr& ctx = (HftContextPtr&)it->second;
        ctx->on_session_end(_cur_tdate);
    }

    WTSLogger::info("Trading day {} ended", _cur_tdate);
    if (_evt_listener) _evt_listener->on_session_event(_cur_tdate, false);
}

void WtHftEngine::on_minute_end(uint32_t curDate, uint32_t curTime) {
    // 已去掉高频策略的on_schedule
    // for(auto& cit : _ctx_map)
    //{
    //	HftContextPtr& ctx = cit.second;
    //	ctx->on_schedule(curDate, curTime);
    // }
}

void WtHftEngine::addContext(HftContextPtr ctx) {
    uint32_t sid = ctx->id();
    _ctx_map[sid] = ctx;
}

HftContextPtr WtHftEngine::getContext(uint32_t id) {
    auto it = _ctx_map.find(id);
    if (it == _ctx_map.end()) return HftContextPtr();

    return it->second;
}

WTSOrdQueSlice* WtHftEngine::get_order_queue_slice(uint32_t sid, const char* code, uint32_t count) {
    return _data_mgr->get_order_queue_slice(code, count);
}

WTSOrdDtlSlice* WtHftEngine::get_order_detail_slice(uint32_t sid, const char* code, uint32_t count) {
    return _data_mgr->get_order_detail_slice(code, count);
}

WTSTransSlice* WtHftEngine::get_transaction_slice(uint32_t sid, const char* code, uint32_t count) {
    return _data_mgr->get_transaction_slice(code, count);
}
void WtHftEngine::spsc_consumer_loop() {
    CpuAffinity::setThreadName("wt_hft_engine");
    if (_engine_core >= 0) {
        if (CpuAffinity::pinCurrentThread(_engine_core)) {
            WTSLogger::info("HFT SPSC consumer thread pinned to CPU core {}", _engine_core);
        } else {
            WTSLogger::warn("Failed to pin HFT SPSC consumer thread to CPU core {}", _engine_core);
        }
    }

    while (_spsc_running.load(std::memory_order_acquire)) {
        if (HftMarketEvent* ev = _spsc_queue.front()) {
            do {
                switch (ev->type) {
                    case HftEventType::Quote: {
                        WTSTickData* tick = WTSTickData::create(ev->tick);
                        tick->setContractInfo(ev->contract);
                        process_quote(tick);
                        tick->release();
                        break;
                    }
                    case HftEventType::OrderDetail: {
                        WTSOrdDtlData* dtl = WTSOrdDtlData::create(ev->orddtl);
                        process_order_detail(dtl);
                        dtl->release();
                        break;
                    }
                    case HftEventType::OrderQueue: {
                        WTSOrdQueData* que = WTSOrdQueData::create(ev->ordque);
                        process_order_queue(que);
                        que->release();
                        break;
                    }
                    case HftEventType::Transaction: {
                        WTSTransData* tr = WTSTransData::create(ev->trans);
                        process_transaction(tr);
                        tr->release();
                        break;
                    }
                }
                _spsc_queue.pop();
            } while ((ev = _spsc_queue.front()) != nullptr);
        } else {
            if (_busy_spin) {
                CpuAffinity::cpuRelax();
            } else {
                std::this_thread::yield();
            }
        }
    }
}
