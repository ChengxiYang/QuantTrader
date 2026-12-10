/*!
 * \file WTSDataDef.hpp
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief Wt行情数据定义文件,包括tick、bar、orderqueue、orderdetail、transaction等数据
 */
#pragma once
#include <chrono>
#include <deque>
#include <memory>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "QtMarcos.h"
#include "QtStruct.h"
#include "QtTypes.h"

using namespace std;

#pragma warning(disable : 4267)

NS_QT_BEGIN
class WTSContractInfo;
/*
 *	K线数据切片
 *	这个比较特殊,因为要拼接当日和历史的
 *	所以有两个开始地址
 */
class WTSKlineSlice {
   private:
    char _code[MAX_INSTRUMENT_LENGTH];
    QTKlinePeriod _period;
    uint32_t _times;
    typedef std::pair<QTBarStruct*, uint32_t> BarBlock;
    std::vector<BarBlock> _blocks;
    uint32_t _count;

   protected:
    WTSKlineSlice() : _period(KP_Minute1), _times(1), _count(0) {}

    inline int32_t translateIdx(int32_t idx) const {
        int32_t totalCnt = _count;
        if (idx < 0) {
            return max(0, totalCnt + idx);
        }

        return idx;
    }

   public:
    static std::unique_ptr<WTSKlineSlice> create(const char* code, QTKlinePeriod period, uint32_t times,
                                                 QTBarStruct* bars = NULL, int32_t count = 0) {
        auto pRet = std::unique_ptr<WTSKlineSlice>(new WTSKlineSlice);
        qt_strcpy(pRet->_code, code);
        pRet->_period = period;
        pRet->_times = times;
        if (bars) pRet->_blocks.emplace_back(BarBlock(bars, count));
        pRet->_count = count;

        return pRet;
    }

    inline bool appendBlock(QTBarStruct* bars, uint32_t count) {
        if (bars == NULL || count == 0) return false;

        _count += count;
        _blocks.emplace_back(BarBlock(bars, count));
        return true;
    }

    inline std::size_t get_block_counts() const { return _blocks.size(); }

    inline QTBarStruct* get_block_addr(std::size_t blkIdx) {
        if (blkIdx >= _blocks.size()) return NULL;

        return _blocks[blkIdx].first;
    }

    inline uint32_t get_block_size(std::size_t blkIdx) {
        if (blkIdx >= _blocks.size()) return 0;

        return _blocks[blkIdx].second;
    }

    inline QTBarStruct* at(int32_t idx) {
        if (_count == 0) return NULL;

        idx = translateIdx(idx);
        do {
            for (auto& item : _blocks) {
                if ((uint32_t)idx >= item.second)
                    idx -= item.second;
                else
                    return item.first + idx;
            }
        } while (false);

        return NULL;
    }

    inline const QTBarStruct* at(int32_t idx) const {
        if (_count == 0) return NULL;

        idx = translateIdx(idx);
        do {
            for (auto& item : _blocks) {
                if ((uint32_t)idx >= item.second)
                    idx -= item.second;
                else
                    return item.first + idx;
            }
        } while (false);
        return NULL;
    }

    /*
     *	查找指定范围内的最大价格
     *	@head 起始位置
     *	@tail 结束位置
     *	如果位置超出范围,返回INVALID_VALUE
     */
    double maxprice(int32_t head, int32_t tail) const {
        head = translateIdx(head);
        tail = translateIdx(tail);

        int32_t begin = max(0, min(head, tail));
        int32_t end = min(max(head, tail), size() - 1);

        double maxValue = this->at(begin)->high;
        for (int32_t i = begin; i <= end; i++) {
            maxValue = max(maxValue, at(i)->high);
        }
        return maxValue;
    }

    /*
     *	查找指定范围内的最小价格
     *	@head 起始位置
     *	@tail 结束位置
     *	如果位置超出范围,返回INVALID_VALUE
     */
    double minprice(int32_t head, int32_t tail) const {
        head = translateIdx(head);
        tail = translateIdx(tail);

        int32_t begin = max(0, min(head, tail));
        int32_t end = min(max(head, tail), size() - 1);

        double minValue = at(begin)->low;
        for (int32_t i = begin; i <= end; i++) {
            minValue = min(minValue, at(i)->low);
        }

        return minValue;
    }

    /*
     *	返回K线的大小
     */
    inline int32_t size() const { return _count; }
    inline bool empty() const { return _count == 0; }

    /*
     *	返回K线对象的合约代码
     */
    inline const char* code() const { return _code; }
    inline void setCode(const char* code) { qt_strcpy(_code, code); }

    /*
     *	将指定范围内的某个特定字段的数据全部抓取出来
     *	并保存的一个数值数组中
     *	如果超出范围,则返回NULL
     *	@type 支持的类型有KT_OPEN、KT_HIGH、KT_LOW、KT_CLOSE,KFT_VOLUME、KT_DATE
     */
};

/*
 *	K线数据
 *	K线数据的内部数据使用WTSBarStruct
 *	WTSBarStruct是一个结构体
 *	因为K线数据单独使用的可能性较低
 *	所以不做WTSObject派生类的封装
 */
class WTSKlineData {
   public:
    typedef std::vector<QTBarStruct> WTSBarList;

   protected:
    char m_strCode[32];
    QTKlinePeriod m_kpPeriod;
    uint32_t m_uTimes;
    bool m_bUnixTime;  // 是否是时间戳格式,目前只在秒线上有效
    WTSBarList m_vecBarData;
    bool m_bClosed;  // 是否是闭合K线

   protected:
    WTSKlineData() : m_kpPeriod(KP_Minute1), m_uTimes(1), m_bUnixTime(false), m_bClosed(true) {}

    inline int32_t translateIdx(int32_t idx) const {
        if (idx < 0) {
            return max(0, (int32_t)m_vecBarData.size() + idx);
        }

        return idx;
    }

   public:
    /*
     *	创建一个K线数据对象
     *	@code 要创建的合约代码
     *	@size 初始分配的数据长度
     */
    static std::unique_ptr<WTSKlineData> create(const char* code, uint32_t size) {
        auto pRet = std::unique_ptr<WTSKlineData>(new WTSKlineData);
        pRet->m_vecBarData.resize(size);
        qt_strcpy(pRet->m_strCode, code);

        return pRet;
    }

    inline void setClosed(bool bClosed) { m_bClosed = bClosed; }
    inline bool isClosed() const { return m_bClosed; }

    /*
     *	设置周期和步长
     *	@period	基础周期
     *	@times 倍数
     */
    inline void setPeriod(QTKlinePeriod period, uint32_t times = 1) {
        m_kpPeriod = period;
        m_uTimes = times;
    }

    inline void setUnixTime(bool bEnabled = true) { m_bUnixTime = bEnabled; }

    inline QTKlinePeriod period() const { return m_kpPeriod; }
    inline uint32_t times() const { return m_uTimes; }
    inline bool isUnixTime() const { return m_bUnixTime; }

    /*
     *	查找指定范围内的最大价格
     *	@head 起始位置
     *	@tail 结束位置
     *	如果位置超出范围,返回INVALID_VALUE
     */
    inline double maxprice(int32_t head, int32_t tail) const {
        head = translateIdx(head);
        tail = translateIdx(tail);

        uint32_t begin = min(head, tail);
        uint32_t end = max(head, tail);

        if (begin >= m_vecBarData.size() || end > m_vecBarData.size()) return INVALID_DOUBLE;

        double maxValue = m_vecBarData[begin].high;
        for (uint32_t i = begin; i <= end; i++) {
            maxValue = max(maxValue, m_vecBarData[i].high);
        }

        return maxValue;
    }

    /*
     *	查找指定范围内的最小价格
     *	@head 起始位置
     *	@tail 结束位置
     *	如果位置超出范围,返回INVALID_VALUE
     */
    inline double minprice(int32_t head, int32_t tail) const {
        head = translateIdx(head);
        tail = translateIdx(tail);

        uint32_t begin = min(head, tail);
        uint32_t end = max(head, tail);

        if (begin >= m_vecBarData.size() || end > m_vecBarData.size()) return INVALID_DOUBLE;

        double minValue = m_vecBarData[begin].low;
        for (uint32_t i = begin; i <= end; i++) {
            minValue = min(minValue, m_vecBarData[i].low);
        }

        return minValue;
    }

    /*
     *	返回K线的大小
     */
    inline uint32_t size() const { return m_vecBarData.size(); }
    inline bool IsEmpty() const { return m_vecBarData.empty(); }

    /*
     *	返回K线对象的合约代码
     */
    inline const char* code() const { return m_strCode; }
    inline void setCode(const char* code) { qt_strcpy(m_strCode, code); }

    /*
     *	读取指定位置的开盘价
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double open(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].open;
    }

    /*
     *	读取指定位置的最高价
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double high(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].high;
    }

    /*
     *	读取指定位置的最低价
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double low(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].low;
    }

    /*
     *	读取指定位置的收盘价
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double close(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].close;
    }

    /*
     *	读取指定位置的成交量
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double volume(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].vol;
    }

    /*
     *	读取指定位置的总持
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double openinterest(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_UINT32;

        return m_vecBarData[idx].hold;
    }

    /*
     *	读取指定位置的增仓
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double additional(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].add;
    }

    /*
     *	读取指定位置的总持
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double bidprice(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_UINT32;

        return m_vecBarData[idx].bid;
    }

    /*
     *	读取指定位置的增仓
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double askprice(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].ask;
    }

    /*
     *	读取指定位置的成交额
     *	如果超出范围则返回INVALID_VALUE
     */
    inline double money(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_DOUBLE;

        return m_vecBarData[idx].money;
    }

    /*
     *	读取指定位置的日期
     *	如果超出范围则返回INVALID_VALUE
     */
    inline uint32_t date(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_UINT32;

        return m_vecBarData[idx].date;
    }

    /*
     *	读取指定位置的时间
     *	如果超出范围则返回INVALID_VALUE
     */
    inline uint64_t time(int32_t idx) const {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return INVALID_UINT32;

        return m_vecBarData[idx].time;
    }

    /*
     *	将指定范围内的某个特定字段的数据全部抓取出来
     *	并保存的一个数值数组中
     *	如果超出范围,则返回NULL
     *	@type 支持的类型有KT_OPEN、KT_HIGH、KT_LOW、KT_CLOSE,KFT_VOLUME、KT_DATE
     */
   public:
    /*
     *	获取K线内部vector的引用
     */
    inline WTSBarList& getDataRef() { return m_vecBarData; }

    inline QTBarStruct* at(int32_t idx) {
        idx = translateIdx(idx);

        if (idx < 0 || idx >= (int32_t)m_vecBarData.size()) return NULL;
        return &m_vecBarData[idx];
    }

    /*
     *	释放K线数据
     *	并delete所有的日线数据,清空vector
     */
    /*
     *	追加一条K线
     */
    inline void appendBar(const QTBarStruct& bar) {
        if (m_vecBarData.empty()) {
            m_vecBarData.emplace_back(bar);
        } else {
            QTBarStruct* lastBar = at(-1);
            if (lastBar->date == bar.date && lastBar->time == bar.time) {
                memcpy(lastBar, &bar, sizeof(QTBarStruct));
            } else {
                m_vecBarData.emplace_back(bar);
            }
        }
    }
};

/*
 *	Tick数据对象
 *	内部封装WTSTickStruct
 *	封装的主要目的是出于跨语言的考虑
 */
class QTTickData {
   public:
    QTTickData() : m_pContract(NULL) {}

    explicit QTTickData(const char* stdCode) : m_pContract(NULL) {
        auto len = strlen(stdCode);
        memcpy(m_tickStruct.code, stdCode, len);
        m_tickStruct.code[len] = 0;
    }

    explicit QTTickData(const QTTickStruct& tickData) : m_tickStruct(tickData), m_pContract(NULL) {}

    static inline QTTickData create(const char* stdCode) { return QTTickData(stdCode); }

    static inline QTTickData create(const QTTickStruct& tickData) { return QTTickData(tickData); }

    inline void setCode(const char* code, std::size_t len = 0) {
        len = (len == 0) ? strlen(code) : len;

        memcpy(m_tickStruct.code, code, len);
        m_tickStruct.code[len] = '\0';
    }

    /*
     *	读取合约代码
     */
    inline const char* code() const { return m_tickStruct.code; }

    /*
     *	读取市场代码
     */
    inline const char* exchg() const { return m_tickStruct.exchg; }

    /*
     *	读取最新价
     */
    inline double price() const { return m_tickStruct.price; }

    inline double open() const { return m_tickStruct.open; }

    /*
     *	最高价
     */
    inline double high() const { return m_tickStruct.high; }

    /*
     *	最低价
     */
    inline double low() const { return m_tickStruct.low; }

    // 昨收价,如果是期货则是昨结算
    inline double preclose() const { return m_tickStruct.pre_close; }
    inline double presettle() const { return m_tickStruct.pre_settle; }
    inline double preinterest() const { return m_tickStruct.pre_interest; }

    inline double upperlimit() const { return m_tickStruct.upper_limit; }
    inline double lowerlimit() const { return m_tickStruct.lower_limit; }
    // 成交量
    inline double totalvolume() const { return m_tickStruct.total_volume; }

    // 成交量
    inline double volume() const { return m_tickStruct.volume; }

    // 结算价
    inline double settlepx() const { return m_tickStruct.settle_price; }

    // 总持
    inline double openinterest() const { return m_tickStruct.open_interest; }

    inline double additional() const { return m_tickStruct.diff_interest; }

    // 成交额
    inline double totalturnover() const { return m_tickStruct.total_turnover; }

    // 成交额
    inline double turnover() const { return m_tickStruct.turn_over; }

    // 交易日
    inline uint32_t tradingdate() const { return m_tickStruct.trading_date; }

    // 数据发生日期
    inline uint32_t actiondate() const { return m_tickStruct.action_date; }

    // 数据发生时间
    inline uint32_t actiontime() const { return m_tickStruct.action_time; }

    /*
     *	读取指定档位的委买价
     *	@idx 0-9
     */
    inline double bidprice(int idx) const {
        if (idx < 0 || idx >= 10) return -1;

        return m_tickStruct.bid_prices[idx];
    }

    /*
     *	读取指定档位的委卖价
     *	@idx 0-9
     */
    inline double askprice(int idx) const {
        if (idx < 0 || idx >= 10) return -1;

        return m_tickStruct.ask_prices[idx];
    }

    /*
     *	读取指定档位的委买量
     *	@idx 0-9
     */
    inline double bidqty(int idx) const {
        if (idx < 0 || idx >= 10) return -1;

        return m_tickStruct.bid_qty[idx];
    }

    /*
     *	读取指定档位的委卖量
     *	@idx 0-9
     */
    inline double askqty(int idx) const {
        if (idx < 0 || idx >= 10) return -1;

        return m_tickStruct.ask_qty[idx];
    }

    /*
     *	返回tick结构体的引用
     */
    inline QTTickStruct& getTickStruct() { return m_tickStruct; }

    inline void setContractInfo(WTSContractInfo* cInfo) { m_pContract = cInfo; }
    inline WTSContractInfo* getContractInfo() const { return m_pContract; }

   private:
    QTTickStruct m_tickStruct;
    WTSContractInfo* m_pContract;
};

class WTSOrdQueData {
   public:
    WTSOrdQueData() : m_pContract(NULL) {}
    explicit WTSOrdQueData(const char* code) : m_pContract(NULL) { qt_strcpy(m_oqStruct.code, code); }
    explicit WTSOrdQueData(const QTOrdQueStruct& ordQueData) : m_oqStruct(ordQueData), m_pContract(NULL) {}

    static inline WTSOrdQueData create(const char* code) { return WTSOrdQueData(code); }
    static inline WTSOrdQueData create(const QTOrdQueStruct& ordQueData) { return WTSOrdQueData(ordQueData); }

    inline QTOrdQueStruct& getOrdQueStruct() { return m_oqStruct; }

    inline const char* exchg() const { return m_oqStruct.exchg; }
    inline const char* code() const { return m_oqStruct.code; }
    inline uint32_t tradingdate() const { return m_oqStruct.trading_date; }
    inline uint32_t actiondate() const { return m_oqStruct.action_date; }
    inline uint32_t actiontime() const { return m_oqStruct.action_time; }

    inline void setCode(const char* code) { qt_strcpy(m_oqStruct.code, code); }

    inline void setContractInfo(WTSContractInfo* cInfo) { m_pContract = cInfo; }
    inline WTSContractInfo* getContractInfo() const { return m_pContract; }

   private:
    QTOrdQueStruct m_oqStruct;
    WTSContractInfo* m_pContract;
};

class WTSOrdDtlData {
   public:
    WTSOrdDtlData() : m_pContract(NULL) {}
    explicit WTSOrdDtlData(const char* code) : m_pContract(NULL) { qt_strcpy(m_odStruct.code, code); }
    explicit WTSOrdDtlData(const QTSOrdertruct& odData) : m_odStruct(odData), m_pContract(NULL) {}

    static inline WTSOrdDtlData create(const char* code) { return WTSOrdDtlData(code); }
    static inline WTSOrdDtlData create(const QTSOrdertruct& odData) { return WTSOrdDtlData(odData); }

    inline QTSOrdertruct& getOrdDtlStruct() { return m_odStruct; }

    inline const char* exchg() const { return m_odStruct.exchg; }
    inline const char* code() const { return m_odStruct.code; }
    inline uint32_t tradingdate() const { return m_odStruct.trading_date; }
    inline uint32_t actiondate() const { return m_odStruct.action_date; }
    inline uint32_t actiontime() const { return m_odStruct.action_time; }

    inline void setCode(const char* code) { qt_strcpy(m_odStruct.code, code); }

    inline void setContractInfo(WTSContractInfo* cInfo) { m_pContract = cInfo; }
    inline WTSContractInfo* getContractInfo() const { return m_pContract; }

   private:
    QTSOrdertruct m_odStruct;
    WTSContractInfo* m_pContract;
};

class WTSTransData {
   public:
    WTSTransData() : m_pContract(NULL) {}
    explicit WTSTransData(const char* code) : m_pContract(NULL) { qt_strcpy(m_tsStruct.code, code); }
    explicit WTSTransData(const QTTransStruct& transData) : m_tsStruct(transData), m_pContract(NULL) {}

    static inline WTSTransData create(const char* code) { return WTSTransData(code); }
    static inline WTSTransData create(const QTTransStruct& transData) { return WTSTransData(transData); }

    inline const char* exchg() const { return m_tsStruct.exchg; }
    inline const char* code() const { return m_tsStruct.code; }
    inline uint32_t tradingdate() const { return m_tsStruct.trading_date; }
    inline uint32_t actiondate() const { return m_tsStruct.action_date; }
    inline uint32_t actiontime() const { return m_tsStruct.action_time; }

    inline QTTransStruct& getTransStruct() { return m_tsStruct; }

    inline void setCode(const char* code) { qt_strcpy(m_tsStruct.code, code); }

    inline void setContractInfo(WTSContractInfo* cInfo) { m_pContract = cInfo; }
    inline WTSContractInfo* getContractInfo() const { return m_pContract; }

   private:
    QTTransStruct m_tsStruct;
    WTSContractInfo* m_pContract;
};

/*
 *	@brief Tick数据切片,从连续的tick缓存中做的切片
 *	@details 切片并没有真实的复制内存,而只是取了开始和结尾的下标
 *	这样使用虽然更快,但是使用场景要非常小心,因为他依赖于基础数据对象
 */
class WTSTickSlice {
   private:
    char _code[MAX_INSTRUMENT_LENGTH];
    typedef std::pair<QTTickStruct*, uint32_t> TickBlock;
    std::vector<TickBlock> _blocks;
    uint32_t _count;

   protected:
    WTSTickSlice() { _blocks.clear(); }
    inline int32_t translateIdx(int32_t idx) const {
        if (idx < 0) {
            return max(0, (int32_t)_count + idx);
        }

        return idx;
    }

   public:
    static inline std::unique_ptr<WTSTickSlice> create(const char* code, QTTickStruct* ticks = NULL,
                                                       uint32_t count = 0) {
        auto slice = std::unique_ptr<WTSTickSlice>(new WTSTickSlice());
        qt_strcpy(slice->_code, code);
        if (ticks != NULL) {
            slice->_blocks.emplace_back(TickBlock(ticks, count));
            slice->_count = count;
        }

        return slice;
    }

    inline bool appendBlock(QTTickStruct* ticks, uint32_t count) {
        if (ticks == NULL || count == 0) return false;

        _count += count;
        _blocks.emplace_back(TickBlock(ticks, count));
        return true;
    }

    inline bool insertBlock(std::size_t idx, QTTickStruct* ticks, uint32_t count) {
        if (ticks == NULL || count == 0) return false;

        _count += count;
        _blocks.insert(_blocks.begin() + idx, TickBlock(ticks, count));
        return true;
    }

    inline std::size_t get_block_counts() const { return _blocks.size(); }

    inline QTTickStruct* get_block_addr(std::size_t blkIdx) {
        if (blkIdx >= _blocks.size()) return NULL;

        return _blocks[blkIdx].first;
    }

    inline uint32_t get_block_size(std::size_t blkIdx) {
        if (blkIdx >= _blocks.size()) return INVALID_UINT32;

        return _blocks[blkIdx].second;
    }

    inline uint32_t size() const { return _count; }

    inline bool empty() const { return (_count == 0); }

    inline const QTTickStruct* at(int32_t idx) {
        if (_count == 0) return NULL;

        idx = translateIdx(idx);
        do {
            for (auto& item : _blocks) {
                if ((uint32_t)idx >= item.second)
                    idx -= item.second;
                else
                    return item.first + idx;
            }
        } while (false);
        return NULL;
    }
};

//////////////////////////////////////////////////////////////////////////
/*
 *	@brief 逐笔委托数据切片,从连续的逐笔委托缓存中做的切片
 *	@details 切片并没有真实的复制内存,而只是取了开始和结尾的下标
 *	这样使用虽然更快,但是使用场景要非常小心,因为他依赖于基础数据对象
 */
class WTSOrdDtlSlice {
   private:
    char m_strCode[MAX_INSTRUMENT_LENGTH];
    QTSOrdertruct* m_ptrBegin;
    uint32_t m_uCount;

   protected:
    WTSOrdDtlSlice() : m_ptrBegin(NULL), m_uCount(0) {}
    inline int32_t translateIdx(int32_t idx) const {
        if (idx < 0) {
            return max(0, (int32_t)m_uCount + idx);
        }

        return idx;
    }

   public:
    static inline std::unique_ptr<WTSOrdDtlSlice> create(const char* code, QTSOrdertruct* firstItem, uint32_t count) {
        if (count == 0 || firstItem == NULL) return nullptr;

        auto slice = std::unique_ptr<WTSOrdDtlSlice>(new WTSOrdDtlSlice());
        qt_strcpy(slice->m_strCode, code);
        slice->m_ptrBegin = firstItem;
        slice->m_uCount = count;

        return slice;
    }

    inline uint32_t size() const { return m_uCount; }

    inline bool empty() const { return (m_uCount == 0) || (m_ptrBegin == NULL); }

    inline const QTSOrdertruct* at(int32_t idx) {
        if (m_ptrBegin == NULL) return NULL;
        idx = translateIdx(idx);
        return m_ptrBegin + idx;
    }
};

//////////////////////////////////////////////////////////////////////////
/*
 *	@brief 委托队列数据切片,从连续的委托队列缓存中做的切片
 *	@details 切片并没有真实的复制内存,而只是取了开始和结尾的下标
 *	这样使用虽然更快,但是使用场景要非常小心,因为他依赖于基础数据对象
 */
class WTSOrdQueSlice {
   private:
    char m_strCode[MAX_INSTRUMENT_LENGTH];
    QTOrdQueStruct* m_ptrBegin;
    uint32_t m_uCount;

   protected:
    WTSOrdQueSlice() : m_ptrBegin(NULL), m_uCount(0) {}
    inline int32_t translateIdx(int32_t idx) const {
        if (idx < 0) {
            return max(0, (int32_t)m_uCount + idx);
        }

        return idx;
    }

   public:
    static inline std::unique_ptr<WTSOrdQueSlice> create(const char* code, QTOrdQueStruct* firstItem, uint32_t count) {
        if (count == 0 || firstItem == NULL) return nullptr;

        auto slice = std::unique_ptr<WTSOrdQueSlice>(new WTSOrdQueSlice());
        qt_strcpy(slice->m_strCode, code);
        slice->m_ptrBegin = firstItem;
        slice->m_uCount = count;

        return slice;
    }

    inline uint32_t size() const { return m_uCount; }

    inline bool empty() const { return (m_uCount == 0) || (m_ptrBegin == NULL); }

    inline const QTOrdQueStruct* at(int32_t idx) {
        if (m_ptrBegin == NULL) return NULL;
        idx = translateIdx(idx);
        return m_ptrBegin + idx;
    }
};

//////////////////////////////////////////////////////////////////////////
/*
 *	@brief 逐笔成交数据切片,从连续的逐笔成交缓存中做的切片
 *	@details 切片并没有真实的复制内存,而只是取了开始和结尾的下标
 *	这样使用虽然更快,但是使用场景要非常小心,因为他依赖于基础数据对象
 */
class WTSTransSlice {
   private:
    char m_strCode[MAX_INSTRUMENT_LENGTH];
    QTTransStruct* m_ptrBegin;
    uint32_t m_uCount;

   protected:
    WTSTransSlice() : m_ptrBegin(NULL), m_uCount(0) {}
    inline int32_t translateIdx(int32_t idx) const {
        if (idx < 0) {
            return max(0, (int32_t)m_uCount + idx);
        }

        return idx;
    }

   public:
    static inline std::unique_ptr<WTSTransSlice> create(const char* code, QTTransStruct* firstItem, uint32_t count) {
        if (count == 0 || firstItem == NULL) return nullptr;

        auto slice = std::unique_ptr<WTSTransSlice>(new WTSTransSlice());
        qt_strcpy(slice->m_strCode, code);
        slice->m_ptrBegin = firstItem;
        slice->m_uCount = count;

        return slice;
    }

    inline uint32_t size() const { return m_uCount; }

    inline bool empty() const { return (m_uCount == 0) || (m_ptrBegin == NULL); }

    inline const QTTransStruct* at(int32_t idx) {
        if (m_ptrBegin == NULL) return NULL;
        idx = translateIdx(idx);
        return m_ptrBegin + idx;
    }
};

NS_QT_END