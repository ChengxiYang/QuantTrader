//---------------------------------------------------------------------
// 部分业务请求使用的结构体
// 
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef _UAPIRootNetStruct_H
#define _UAPIRootNetStruct_H

#include "UAPIEnumInfo.h"
#include <string>
#include <vector>
using namespace std;
using namespace RootNet;

#ifdef WIN32
typedef void __stdcall RTSubscAPIEventHandlerFunc(void* param);
typedef RTSubscAPIEventHandlerFunc* RTSubscAPIEventHandler;
typedef void* RTSubscAPIHandle;

struct RTSubscAPIEventDelegate
{
    RTSubscAPIEventHandler handler;
    void* param;
};
#endif

/// <summary>
/// 行情订阅
/// </summary>
struct SubQuotaContent_u
{
    /// 订阅标志
    string subFlag;
    /// 市场
    string exchId;
    /// 证券代码
    string stkId;
    /// 订阅类型
    string businessType;
    SubQuotaContent_u()
    {
        subFlag = "";
        exchId = "";
        stkId = "";
        businessType = "";
    }
};

/// <summary>
/// 成交订阅
/// </summary>
struct SubscribeTradeContent
{
    //订阅\退订,订阅-101
    string subType;
    //订阅标志-0
    string subFlag;
    //资金账号
    string acctId;
    //默认ALL 订阅全部客户端成交，接收自身报单的成交（报单时送入）
    string clientId;
    //订阅唯一ID
    string senderSubId;
    //来源ID，标记什么地方的订阅,默认当前程序APITYPE
    string routerId;
    //密码，登陆后无需密码
    string tradePwd;
	string APIName;
    string optId;
    string optPwd;
    string optMode;
    SubscribeTradeContent()
    {
        subType = "";
        subFlag = "";
        acctId = "";
        clientId = "";
        senderSubId = "";
        routerId = "";
        tradePwd = "";
		APIName = "";
    }
};

/// <summary>
/// 心跳信息
/// </summary>
struct HeartBeatInfo
{
    // 当前时间
    string currentTime;
    // 版本号
    string beatInfo;
    HeartBeatInfo()
    {
        currentTime = "";
        beatInfo = "";
    }
};

//////////////////////////////////////////////////////////////////////////////////////////////////
// 以下为RNAPI特殊定制化接口，非UAPI_C++常规对外公开接口，非RNAPI特殊定制化用户不要调用

/// 股票查询
struct QueryStkInfoCondition
{
    /// 交易市场(必送)
    ExchID exchId;
    /// 证券代码(必送)
    string stkId;
    QueryStkInfoCondition()
    {
        exchId = ExchID::ExchIDNotSet;
        stkId = "";
    }
};

/// 下单
struct OrderNewInfo
{
    /// 资金帐号
    string acctId;
    /// 资金代码(期货必送)
    CurrencyID currencyId;
    /// 交易市场(必送)
    ExchID exchId;
    /// 证券代码(必送)
    string stkId;
    /// 买卖方向
    OrderType orderType;
    /// 委托价格(必送)
    double orderPrice;
    /// 委托数量(必送)
    int orderQty;
    /// 合同序号(可选)
    string contractNum;
    /// 股东代码(可选,默认报单市场的第一个股东)
    string regId;
    /// 委托批号(可选)
    int batchNum;
    /// 客户端编号(可选)
    string clientId;
    /// 开平标记（OPEN-开仓，CLOSE-平仓）(期货必送)
    OffSetFlag f_offSetFlag;
    /// 委托类型（B-多头，S-空头）(期货必送)
    BSFlag bsFlag;
    /// 价格类型（ANY-任意价，LIMIT-限价）(期货必送)
    OrderPriceType f_orderPriceType;
    /// 投保标记 (可选)
    HedgeFlag f_hedgeFlag;
    /// 兑标签(可选)(0-非备兑,1-备兑)
    CoveredFlag coveredFlag;
    /// 交易业务类型(可选)(OTO-期权订单，OTU-证券冻结与解冻，OTE-行权, ORD-普通委托)
    BusinessMark businessMark;
    OrderNewInfo()
    {
        acctId = "";
        currencyId.Value = "";
        exchId = ExchID::ExchIDNotSet;
        stkId = "";
        orderType.Value = "";
        orderPrice = -1.0f;
        orderQty = -1;
        contractNum = "";
        regId = "";
        batchNum = -1;
        clientId = "";
        f_offSetFlag.Value = "";
        bsFlag = BSFlag::BSFlagNotSet;
        f_orderPriceType.Value = "";
        f_hedgeFlag.Value = "";
        coveredFlag = CoveredFlag::CoveredFlagNotSet;
        businessMark.Value = "";
    }
};

/// 撤单
struct OrderCancelInfo
{
    /// 资金帐号(必送)
    string acctId;
    /// 交易市场(必送)
    ExchID exchId;
    /// 合同序号(必送)
    string contractNum;
    OrderCancelInfo()
    {
        acctId = "";
        exchId = ExchID::ExchIDNotSet;
        contractNum = "";
    }
};

/// 报单查询
struct QueryOrderCondition
{
    /// 资金帐号(必送)
    string acctId;
    /// 市场代码(可选)
    ExchID exchId;
    /// 批号(可选)
    int batchNum;
    /// 合同号(可选)
    string contractNum;
    /// 证券代码(可选)
    string stkId;
    /// 撤单标志(可选, N-报单, Y-撤单)
    WithdrawFlag withdrawFlag;
    /// 是否可撤单标志(可选)
    string isCancellable;
    /// 起始时间(可选, hh:mm:ss)
    string beginTime;
    /// 结束时间(可选, hh:mm:ss)
    string endTime;
    QueryOrderCondition()
    {
        acctId = "";
        exchId = ExchID::ExchIDNotSet;
        batchNum = -1;
        contractNum = "";
        stkId = "";
        withdrawFlag = WithdrawFlag::WithdrawFlagNotSet;
        isCancellable = "";
        beginTime = "";
        endTime = "";
    }
};

///期货合约查询
struct QueryFutureInfoCondition
{
    /// 市场代码(可选)
    ExchID exchId;
    /// 品种
    string f_productId;
    /// 标的市场代码(可选)
    ExchID basicExchId;
    /// 标的证券
    string basicStkId;
    QueryFutureInfoCondition()
    {
        exchId = ExchID::ExchIDNotSet;
        f_productId = "";
        basicExchId = ExchID::ExchIDNotSet;
        basicStkId = "";
    }
};

///持仓查询
struct QueryPositionCondition
{
    /// 资金帐号(必传)
    string acctId;
    /// 交易市场
    ExchID exchId;
    /// 证券代码
    string stkId;
    /// 股东代码
    string regId;
    /// 合约方向(期货，期权可选)(B-多头，S-空头)
    BSFlag bsFlag;
    /// 投保标记(期货，期权可选)(HEDGE-套保，SPEC-投机)
    HedgeFlag f_hedgeFlag;
    /// 备兑标签(期货，期权可选)(0-备兑,1-非备兑)
    CoveredFlag coveredFlag;
    QueryPositionCondition()
    {
        acctId = "";
        exchId = ExchID::ExchIDNotSet;
        stkId = "";
        regId = "";
        bsFlag = BSFlag::BSFlagNotSet;
        f_hedgeFlag.Value = "";
        coveredFlag = CoveredFlag::CoveredFlagNotSet;
    }
};

/// 成交查询
struct QueryNockCondition
{
    /// 资金帐号(必送)
    string acctId;
    /// 合同号(可选)
    string contractNum;
    /// 证券代码(可选)
    string stkId;
    /// 起始时间(可选, hh:mm:ss)
    string beginTime;
    /// 结束时间(可选, hh:mm:ss)
    string endTime;
    /// 
    string orderflag;
    QueryNockCondition()
    {
        acctId = "";
        contractNum = "";
        stkId = "";
        beginTime = "";
        endTime = "";
    }
};

///查询可用于卖出、申购、赎回数量
struct QueryNumCondition
{
    /// 资金帐号
    string acctId;
    /// 交易市场
    ExchID exchId;
    /// 证券代码
    string stkId;
    /// 股东代码
    string regId;
    //证券类型
    string stkType;
    QueryNumCondition()
    {
        acctId = "";
        exchId = ExchID::ExchIDNotSet;
        stkId = "";
        regId = "";
        stkType = "";
    }
};

///查询可用于卖出、申购、赎回数量
struct QuerYNumInfo
{
    //可卖数量
    long sellqty;
    //申购/赎回数量 
    int fundAddUsableQty;
    //即可卖出又可申赎数量 
    int minOrderQty;
    //获取到后台的Json数据
    string json;
    QuerYNumInfo()
    {
        sellqty = -1;
        fundAddUsableQty = -1;
        minOrderQty = -1;
        json = "";
    }
};

/// 双边报单
struct QuotaOrderNewInfo
{
    ///资金帐号
    string acctId;
    ///货币代码
    CurrencyID currencyId;
    ///交易市场
    ExchID exchId;
    ///证券代码
    string stkId;
    ///委托类型、回购方向、买卖方向(深圳称为业务类型)
    OrderType orderType;
    ///委托数量
    int orderQty;
    ///委托价格(精确到小数点后3位)
    double orderPrice;
    ///股东代码(可选,默认报单市场的第一个股东)
    string regId;
    /// 委托批号(可选)
    int batchNum;
    ///开平标志
    OffSetFlag f_offSetFlag;
    ///买卖标志
    BSFlag bsFlag;
    ///交易业务类型
    BusinessMark businessMark;
    ///
    string orderLocalID;
    ///报单价格条件
    OrderPriceType f_orderPriceType;
    ///投保标记
    HedgeFlag f_hedgeFlag;
    ///备兑标签(0-备兑,1-非备兑)
    CoveredFlag coveredFlag;
    ///订单来源
    string orderSource;
    ///客户ID
    string clientId;
    ///合同序号
    string contractNum;
    QuotaOrderNewInfo()
    {
        acctId = "";
        currencyId.Value = "";
        exchId = ExchID::ExchIDNotSet;
        stkId = "";
        orderType.Value = "";
        orderQty = -1;
        orderPrice = -1.0f;
        f_offSetFlag.Value = "";
        bsFlag = BSFlag::BSFlagNotSet;
        businessMark.Value = "";
        f_orderPriceType.Value = "";
        f_hedgeFlag.Value = "";
        coveredFlag = CoveredFlag::CoveredFlagNotSet;
        orderSource = "";
        clientId = "";
        contractNum = "";
        batchNum = -1;
        orderLocalID = "";
    }
};

/// 双边报单取消
struct QuotaOrderCancelInfo
{
    //资金帐号(必送)
    string acctId;
    //交易市场(必送)
    ExchID exchId;
    //合同序号(可选)
    string contractNum;
    //批号(可选)
    int batchNum;
    QuotaOrderCancelInfo()
    {
        acctId = "";
        exchId = ExchID::ExchIDNotSet;
        contractNum = "";
        batchNum = -1;
    }
};

/// 行情订阅
struct SubQuotaContent
{
    /// 市场
    ExchID exchId;
    /// 证券代码
    string stkId;
    SubQuotaContent()
    {
        exchId = ExchID::ExchIDNotSet;
        stkId = "";
    }
};

/// 查询可买数量
struct QueryBuyQty
{
    // 资金帐号(必送)
    string acctId;
    // 股东代码(选送)
    string regId;
    // 交易所代码(必送)
    string exchId;
    // 证券代码(必送)
    string stkId;
    // 委托类型(必送)
    OrderType orderType;
    // 委托价格
    double orderPrice;
    // 如果是市价委托，同时委托价格为0，则价格策略入参必送
    string priceStrategy;
    // 信用交易类型(选送)
    //CreditTradeType creditTradeType;
};

/// 查询可卖数量
struct QuerySellQty
{
    // 资金帐号(必送)
    string acctId;
    // 股东代码(选送)
    string regId;
    // 交易所代码(必送)
    string exchId;
    // 证券代码(必送)
    string stkId;
    // 委托类型(必送)
    OrderType orderType;
};

struct MsgConnectInfo
{
public:
    /// 系统时间
    string sysDate;
    /// 系统版本号
    string sysVersion;
    /// 客户名称
    string customer;
    /// 服务器名称
    string serverName;
    /// 过期日期
    string expireDate;
    /// 心跳异常处理周期
    int heartbeatCycle;
    /// 心跳间隔
    int heartbeatInterval;
    /// json
    string json;
};
struct MsgDisConnectInfo
{
    // 系统时间
    string sysDate;
    // json
    string json;
};

struct MsgQuotaOrderNew
{
    // 委托批号
    int batchNum;
    // 买卖标志
    string bsFlag;
    // 存取流水号
    string contractNum;
    // 开平标志
    string f_offSetFlag;
    //
    string orderLocalID;
    // 委托数量
    int orderQty;
    // 开平标志
    string f_offsetFlag;
    // 市场代码
    string exchId;
    // 合约代码 
    string stkId;
    // 备兑标志
    string coveredflag;
    // 业务类型
    string businessMark;
    // 委托价格
    double orderPrice;
    // 内部开平标志
    string internalOffsetFlag;
    // 内部备兑标志
    string internalCoveredFlag;
    // json
    string json;
};

struct MsgQuotaOrderCancel
{
    // 合同序号
    string contractNum;
    // 成功笔数
    int completeNum;
    // 委托时间
    string orderTime;
    // 错误信息
    string failInfo;
    // 错误代码
    int errorCode;
    // json
    string json;
};

struct MsgOrderNew
{
    // 合同序号
    string contractNum;
    // 委托金额
    double orderAmt;
    // 可用金额
    double usableAmt;
    // 委托批号(可选)
    int batchNum;
    // clientId
    string clientId;
    // 资金帐号
    string acctId;
    // 证券代码
    string stkId;
    // 委托类型
    string orderType;
    // 股东代码
    string regId;
    // 委托类型（B-多头，S-空头）
    string bsFlag;
    // 
    int flag;
    // 本次请求ID号
    string requestId;
    // 委托数量
    int orderQty;
    // 开平标志
    string f_offsetFlag;
    // 市场代码
    string exchId;
    // 备兑标志
    string coveredflag;
    // 业务类型
    string businessMark;
    // 委托价格
    double orderPrice;
    // 内部开平标志
    string internalOffsetFlag;
    // 内部备兑标志
    string internalCoveredFlag;
    // json
    string json;
};

struct MsgOrderCancel
{
    // 合同序号
    string contractNum;
    // 成功标志
    int successFlag;
    // 错误代码
    string errorCode;
    // 错误信息
    string failInfo;
    // 成功笔数
    int completeNum;
    // 委托时间
    string orderTime;
    // 资金帐号
    string acctId;
    // 交易市场
    string exchId;
    // 本次请求ID号
    string requestId;
    // json
    string json;
};

struct MsgAccountInfo
{
    // 资金帐号
    string acctId;
    // 币种
    string currencyId;
    // 货币名称
    string currencyName;
    // 客户帐号
    string custId;
    // 客户姓名
    string custName;
    // 余额
    double currentAmt;
    // 可用数
    double usableAmt;
    // 证券市值
    double stkValue;
    // 交易冻结
    double tradeFrozenAmt;
    // 异常冻结
    double exceptFrozenAmt;
    // 参考市值
    double currentStkValue;
    // 信用资金标志
    string creditFundFlag;
    // 帐户风险承受等级
    string acctAtRiskLevel;
    // 本次请求ID号
    string requestId;
    // json
    string json;
};

struct MsgFutureInfo
{
    //市场
    string exchId;
    //品种
    string f_productId;
    //合约代码
    string stkId;
    //合约名称
    string stkName;
    //合约状态
    string stkStatus;
    //标的证券所在市场
    string basicExchId;
    //标的证券代码
    string basicStkId;
    //合约乘数
    int contractTimes;
    //交割方式
    string deliveryType;
    //交割年份
    string deliveryYear;
    //交割月份
    string deliveryMonth;
    //交割日
    string deliveryDate;
    //上市日
    string listDate;
    //首交易日
    string firstTrdDate;
    //最后交易日
    string lastTrdDate;
    //到期日
    string matureDate;
    //最后结算日
    string lastSettleDate;
    //合约交易状态
    string stkOrderStatus;
    //合约交易状态描述
    string stkOrderStatusDesc;
    //价格档位
    double orderPriceUnit;
    //限价委托上限数量(每笔最大限量)
    int maxLimitOrderQty;
    //市价委托上限数量(每笔最大限量)
    int maxMarketOrderQty;
    //限价委托下限数量(每单最小数量单位)
    int minLimitOrderQty;
    //市价委托下限数量(每单最小数量单位)
    int minMarketOrderQty;
    //委托价格上限、上限价(涨停价格)
    double maxOrderPrice;
    //委托价格下限、下限价(跌停价格)
    double minOrderPrice;
    //涨幅比例
    double upPercent;
    //跌幅比例
    double downPercent;
    //昨日结算价
    double preSettlementPrice;
    //昨收盘
    double preClosePrice;
    //市场昨持仓量
    int preOpenPosition;
    //开盘价
    double openPrice;
    //最高价
    double highestPrice;
    //最低价
    double lowestPrice;
    //当天交易所总成交数量
    int exchTotalKnockQty;
    //当天交易所总成交金额
    double exchTotalKnockAmt;
    //市场持仓量
    int openPosition;
    //收盘价
    double closePrice;
    //结算价(全价)
    double settlementPrice;
    //昨虚实度
    double preDelta;
    //今虚实度
    double delta;
    //标的证券类型
    string basicStkType;
    //标的证券昨收盘
    double basicPreClosePrice;
    //行权方式
    string strikeStyle;
    //行权-行权日
    string exerciseDate;
    //当前保证金总额
    double currMargin;
    //证券类型
    string stkType;
    //权证代码
    string optionStkId;
    //最新价
    double newPrice;
    //行权价格
    double strikePrice;
    //权证类型
    string optionType;
    //期权执行方式(0欧式，1 美式)
    int optExecType;
    //保证金比率1
    double marginRate1;
    //保证金比率2
    double marginRate2;
    //合约到期月份类型
    string optionMonth;
    //是否调整标志(Y-是,N-否)
    string adjustedFlag;
    //上一交易日合约乘数
    int preContractTimes;
    //过期类型
    string expireType;
    //最后修改日期
    string lastUpdateDate;
    // json
    string json;
};

struct MsgFutAccountInfo
{
    // 资金帐号
    string acctId;
    // 币种
    string currencyId;
    // 客户类别
    string custType;
    // 客户帐号
    string custId;
    // 客户姓名
    string custName;
    // 余额
    double currentAmt;
    // 可用数
    double usableAmt;
    // 权益
    double realtimeAmt;
    // 平仓盈亏
    double closePNL;
    // 实时盈亏
    double realtimePNL;
    // 昨日保证金占用
    double ydMarginUsedAmt;
    // 当日保证金占用
    double marginUsedAmt;
    // 交易冻结金额
    double tradeFrozenAmt;
    // 当日出入金
    double cashMovementAmt;
    // 手续费用
    double commision;
    // 实时保证金占用
    double marginAmt;
    // json
    string json;
};

struct MsgAccountLogin
{
    // 资金帐号
    string acctId;
    // 帐户姓名
    string acctName;
    // 币种代码
    string currencyId;
    // 资金余额
    double currentAmt;
    // 可用金额
    double usableAmt;
    // 帐户类型（0-现货帐户 9-期货帐户）
    string creditFundFlag;
    // 系统时间
    string sysDate;
    // Vendor
    string appVendor;
    // Terminalid
    string f_TerminalId;
    // json
    string json;
};

struct MsgOrderInfo
{
    // 市场代码
    string exchId;
    // 合同序号
    string contractNum;
    // 资金帐号
    string acctId;
    // 股东代码
    string regId;
    // 股东姓名
    string regName;
    // 委托类型
    string orderType;
    // 证券代码
    string stkId;
    // 证券名称
    string stkName;
    // 委托价格
    double orderPrice;
    // 委托数量
    int orderQty;
    // 成交数量
    int knockQty;
    // 撤单数量
    int withdrawQty;
    // 委托时间
    string orderTime;
    // 申报时间
    string offerTime;
    // 申报数量
    int orderPuttingQty;
    // 合法标志
    int validFlag;
    // 合法标志描述
    string validFlagDesc;
    // 报送标志
    int sendFlag;
    // 报送标志描述
    string sendFlagDesc;
    // 撤单标志
    string withdrawFlag;
    // 撤单标志描述
    string withdrawFlagDesc;
    // 已下撤单委托标志
    int withdrawOrderFlag;
    // 备注
    string memo;
    // 委托批号
    int batchNum;
    // 证券类别
    string stkType;
    // 交易类型
    string tradeType;
    // 委托金额
    double orderAmt;
    // 委托状态
    string statusId;
    // 交易所的委托确认码
    string exchErrorCode;
    // 交易状态
    string orderStatus;
    // 可撤单标志
    string isCancellable;
    // 发生时间
    string occurTime;
    // 委托主机MAC地址
    string operationMAC;
    // 篮子代码
    string basketId;
    // 报单状态
    string f_orderStatus;
    // 交易的订单编号
    string orderId;
    // 流水号，作为交易所的requestId使用
    int serialNum;
    // 报单的操作类型(NEW-报单, DELETE-撤单)
    string actionFlag;
    // 投保标记
    string f_hedgeFlag;
    // 开平标志
    string f_offSetFlag;
    // 合约方向(B-多头，S-空头)
    string bsFlag;
    // 报单价格条件
    string f_orderPriceType;
    // 委托价格(精确到小数点后4位)
    double futureOrderPrice;
    // 有效期类型
    string f_MatchCondition;
    // GTS日期
    string GTDDate;
    // 成交量类型
    string filledQtyCondition;
    // 最小成交量
    int minimalVolume;
    // 触发条件
    string queuedCondition;
    // 止损价格
    double stopPrice;
    // 自动挂起标志
    string autoSuspend;
    // 强平原因
    string f_forceCloseReason;
    // 错误信息
    string exchErrorMsg;
    // 今开占用保证金
    double openUsedMarginAmt;
    // 平仓损益
    double closePNL;
    // 平仓释放保证金
    double offsetMarginAmt;
    // 开仓冻结保证金
    double openFrozMargin;
    // 备兑标签(0-非备兑,1-备兑)
    string coveredFlag;
    // 本次请求ID号
    string requestId;
    // 业务类型
    string businessMark;
    // 客户订单ID
    string clientId;
    // 内部开平标志
    string internalOffsetFlag;
    // 内部备兑标志
    string internalCoveredFlag;
    // json
    string json;
};

struct MsgPositionInfo
{
    // 交易市场
    string exchId;
    // 市场简称
    string exchAbbr;
    // 证券代码
    string stkId;
    // 证券名称
    string stkName;
    // 交易单位
    int orderUnit;
    // 委托单位描述
    string orderUnitDesc;
    // 异常冻结数量
    int exceptFrozenQty;
    // 卖出冻结数量
    int sellFrozenQty;
    // 买入冻结数量
    int buyFrozenQty;
    // 最新价
    double newPrice;
    // 股东代码
    string regId;
    // 昨日余额
    double previousQty;
    // 昨日买入成本金额
    double previousCost;
    // 昨日收益
    double previousIncome;
    // 资金帐号
    string acctId;
    // 当前证券市值
    double currentStkValue;
    // 计算资产用的股份余额
    double currentQtyForAsset;
    // 实时成本
    double realtimeCost;
    // 实时收入
    double realtimeIncome;
    // 可用数量(单位为委托单位)
    int usableQty;
    // 非流通余额非流通股份（股票）
    int unsaleableQty;
    // 权益数量
    int rightsQty;
    // 冻结权益数量
    int frozenQty;
    // 证券市值
    double stkValue;
    // 实时股份余额（考虑实时买卖）
    int currentQty;
    // 回报买入金额
    double expectedbuyamt;
    // 回报卖出金额
    double expectedsellamt;
    // 回报卖出数量
    int maxSellStkQty;
    // 委托单位
    int qtyPerHand;
    // 合约方向(B-多头，S-空头)
    string bsFlag;
    // 投保标记
    string f_hedgeFlag;
    // 当前持仓数量
    int currentPositionQty;
    // 实时持仓数（实时计算）
    int realTimePositionQty;
    // 昨日持仓可平仓数
    int ydPositionUsableQty;
    // 今日持仓可平仓数
    int todayPositionUsableQty;
    // 今开持仓均价
    double todayPositionCost;
    // 昨日结算价
    double preSettlementPrice;
    // 平仓盈亏
    double closePNL;
    // 实时盈亏（实时计算）
    double realtimePNL;
    // 开仓冻结数量
    int openFrozPositionQty;
    // 平今冻结
    int todayOffsFrozPositionQty;
    // 平昨冻结数
    int ydOffsFrozPositionQty;
    // 保证金冻结金额
    double marginFrozenAmt;
    // 当日保证金占用（实时计算）
    double marginUsedAmt;
    // 今日合约金额
    double todayContractAmt;
    // 昨日持仓合约金额
    double ydContractAmt;
    // 备兑标签(可选)(0-备兑,1-非备兑)
    string coveredFlag;
    // 证券类型（CS-现货，FUT-期货）
    string securityType;
    // 本次请求ID号
    string requestId;
    // json
    string json;
};

struct MsgStkInfo
{
    // 交易市场
    string exchId;
    // 证券代码
    string stkId;
    // 证券名称
    string stkName;
    // 最新价格
    double newPrice;
    // 开盘价格
    double openPrice;
    // 昨收盘价
    double closePrice;
    // 买盘价格
    vector<double> buyPrice;
    // 卖盘价格
    vector<double> sellPrice;
    // 买盘数量
    vector<double> buyAmt;
    // 卖盘数量
    vector<double> sellAmt;
    // 停牌标记
    string closeFlag;
    // 今日最高
    double highPrice;
    // 今日最低
    double lowPrice;
    // 价格上限
    double maxOrderPrice;
    // 价格下限
    double minOrderPrice;
    // 成交数量
    int knockQty;
    // 成交金额
    double knockAmt;
    // 昨收盘价格
    double preClosePrice;
    // 昨日结算价
    double preSettlementPrice;
    // 产品内部编码
    string F_productId;
    // 标的证券所在市场
    string basicExchId;
    // 标的证券代码
    string basicStkId;
    // 挂牌基准价
    double F_BasisPrice;
    // 结算组
    string settleGrp;
    // 结算编号
    int settleID;
    // 合约交易状态
    string stkOrderStatus;
    // 市场昨持仓量
    int preOpenPosition;
    // 最高价
    double highestPrice;
    // 最低价
    double lowestPrice;
    // 当天交易所总成交数量
    int exchTotalKnockQty;
    // 当天交易所总成交金额
    double exchTotalKnockAmt;
    // 市场持仓量
    int openPosition;
    // 结算价
    double settlementPrice;
    // 昨虚实度
    double preDelta;
    // 今虚实度
    double delta;
    // 最后修改时间
    string lastModifyTime;
    // 最后修改毫秒
    int mseconds;
    // 合约乘数
    int contractTimes;
    // 交割日
    string deliveryDate;
    // 计息截止天
    int endDays;
    // 约用资金
    double estimate;
    // 开始价格
    double beginPrice;
    // 结束价格
    double endPrice;
    // 证券类别
    string stkType;
    // 最后交易日
    string lastTrdDate;
    // 价格单位
    double orderPriceUnit;
    // 每手数量
    int qtyPerHand;
    // 行权价格
    double strikePrice;
    // 期权类型(P-看涨期权，C-看跌期权)
    string optionType;
    // 期权执行方式(0-欧式，1-美式)
    string optExecType;
    // 期权证券代码
    string optionStkId;
    // 合约状态
    string stkStatus;
    // 合约状态描述
    string stkStatusDesc;
    // 交割方式
    string deliveryType;
    // 交割年份
    int deliveryYear;
    // 交割月
    int deliveryMonth;
    // 上市日
    string listDate;
    // 首交易日
    string firstTrdDate;
    // 到期日
    string matureDate;
    // 最后结算日
    string lastSettleDate;
    // 合约交易状态描述
    string stkOrderStatusDesc;
    // 限价委托上限数量
    int maxLimitOrderQty;
    // 市价委托上限数量
    int maxMarketOrderQty;
    // 涨幅比例
    double upPercent;
    // 跌幅比例
    double downPercent;
    // 交易单位
    int tradeUnit;
    // 标的证券类型(EBS-ETF，ASH-A股,IDX-指数)
    string basicStkType;
    // 标的证券昨收盘
    double basicPreClosePrice;
    // 行权方式欧式美式(欧式-E,美式-A)
    string strikeStyle;
    // 行权日(T+1)
    string exerciseDate;
    // 个股期权持空仓单位保证金
    double currMargin;
    // 参考价格
    double referencePrice;
    //公司类型
    string companyType;
    // json
    string json;
};

struct MsgKnockInfo
{
    // 资金帐号
    string acctId;
    // 市场
    string exchId;
    // 证券名称
    string stkName;
    // 发生时间
    string occurTime;
    // 证券代码
    string stkId;
    // 总撤单数量
    int totalWithdrawQty;
    // 委托数量
    int orderQty;
    // 股东名称
    string regName;
    // 本次可用股份
    int postQty;
    // 委托价格
    double orderPrice;
    // 合同号
    string contractNum;
    // 买卖方向
    string orderType;
    // 成交数量
    int knockQty;
    // 成交价格
    double knockPrice;
    // 成交金额
    double knockAmt;
    // 全价成交金额
    double fullKnockAmt;
    // 清算金额
    double reckoningAmt;
    // 应计利息金额
    double accuredInterestAmt;
    // 应计利息
    double accuredInterest;
    // 交易所成交时间
    string knockTime;
    // 交易所成交编号
    string knockCode;
    // 根网内部成交编号
    int serialNum;
    // 交易所错误编码
    string exchErrorCode;
    // 交易所错误编码描述
    string memo;
    // 证券类别
    string stkType;
    // 交易类型
    string tradeType;
    // 席位代码
    string deskId;
    // 操作柜员
    string optId;
    // 委托方式
    string optMode;
    // 营业部
    string branchId;
    // 客户类别
    string custType;
    // 经纪人
    string brokerId;
    // 客户代码
    string custId;
    // 成交类别说明
    string tradingResultTypeDesc;
    // 摘要代码
    string briefId;
    // 业务交易类型
    string internalBizMark;
    // 内部委托类型
    string internalOrderType;
    // 产品集编码
    string productGrp;
    // 产品集成交序号
    string knockNum;
    // 委托主机MAC地址
    string operationMAC;
    // 篮子代码
    string basketId;
    // 交易的订单编号
    string orderId;
    // 投保标记
    string f_hedgeFlag;
    // 开平标志
    string f_offSetFlag;
    // 合约方向(B-多头，S-空头)
    string bsFlag;
    // 报单价格
    double futureOrderPrice;
    // 执行状态
    string execType;
    // 累计成交数量
    int cumQty;
    // 剩余数量
    int leavesQty;
    // 按时间排队的序号
    int orderSerial;
    // 今开占用保证金
    double openUsedMarginAmt;
    // 平仓盈亏
    double closePNL;
    // 平仓释放保证金
    double offsetMarginAmt;
    // 错误信息
    string exchErrorMsg;
    // 手续费
    double commision;
    // 备兑标签(0-非备兑,1-备兑)
    string coveredFlag;
    // 本次请求ID号
    string requestId;
    // 成交类别
    string tradingResultType;
    // 业务类型
    string businessMark;
    // 内部开平标志
    string internalOffsetFlag;
    // 内部备兑标志
    string internalCoveredFlag;
    // json
    string json;
};

struct MsgSubQuotaReturn
{
    // 市场
    string exchId;
    // 证券代码
    string stkId;
    // 最新价
    double newPrice;
    // 今日最高价
    double highPrice;
    // 今日最低价
    double lowPrice;
    // 昨收盘
    double closePrice;
    // 买盘价
    vector<double> buy;
    // 买盘量
    vector<int> buyAmt;
    // 卖盘价
    vector<double> sell;
    // 卖盘量
    vector<int> sellAmt;
    // 参考价格
    double referencePrice;
    // 持仓量
    int openPosition;
    // 成交量
    double exchTotalKnockQty;
    // 成交金额
    double exchTotalKnockAmt;
    // 行情时间
    string lastModifyTime;
    // json
    string json;
};

struct MsgSubTradeReturn
{
    // 资金帐号
    string acctId;
    // 市场
    string exchId;
    // 证券代码
    string stkId;
    // 委托数量
    int orderQty;
    // 委托价格
    double orderPrice;
    // 合同号
    string contractNum;
    // 买卖方向
    string orderType;
    // 回报类型
    int returnType;
    // 成交类型
    string tradingResultType;
    // 成交数量
    int knockQty;
    // 成交价格
    double knockPrice;
    // 成交金额
    double knockAmt;
    // 全价成交金额
    double fullKnockAmt;
    // 清算金额
    double reckoningAmt;
    // 应计利息金额
    double accuredInterestAmt;
    // 应计利息
    double accuredInterest;
    // 交易所成交时间
    string knockTime;
    // 交易所成交编号
    string knockCode;
    // 根网内部成交编号
    int serialNum;
    // 交易所错误编码
    string exchErrorCode;
    // 交易所错误编码描述
    string memo;
    // 市场股东代码
    string regId;
    // 证券类别
    string stkType;
    // 交易类型
    string tradeType;
    // 开平标记
    string f_offSetFlag;
    // 平仓盈亏
    double closePNL;
    // 今开占用保证金
    double openUsedMarginAmt;
    // 平仓释放保证金
    double offsetMarginAmt;
    // 买卖标志
    string bsFlag;
    // 委托批号
    int batchNum;
    // 订单所有类型
    string ownerType;
    // 委托时间
    string orderTime;
    // 投保标记
    string f_hedgeFlag;
    // 客户端编号(可选)
    string clientId;
    // 
    string orderLocalID;
    // 业务类型
    string businessMark;
    // 交易手续费
    double commision;
    // 备兑标志
    string coveredFlag;
    // 内部开平标志
    string internalOffsetFlag;
    // 内部备兑标志
    string internalCoveredFlag;
    // json
    string json;
};

struct MsgBatchOrderInfo
{
    // 下单个数
    int recordCnt;
    // 委托批号
    int batchNum;
    // 成功个数
    int completeNum;
    // 失败个数
    int failNum;
    // 本次请求ID号
    string requestId;
};

struct MsgBatchCancelInfo
{
    // 委托总笔数
    int orderSum;
    // 交易成功笔数
    int completeNum;
    // 发生时间
    string orderTime;
    // 本次请求ID号
    string requestId;
};

struct MsgBuyQty
{
    // 可买数量
    long buyQty;
    // 资金可用数
    double usableAmt;
    // 最大委托数量
    int maxOrderQty;
    // 委托单位
    string orderUnit;
    // 每手股数
    int qtyPerhand;
    // 本次请求ID号
    string requestId;
    // json
    string json;
};

struct MsgSellQty
{
    // 可卖数量
    long usableQty;
    // 最大委托数量
    int maxOrderQty;
    // 委托单位
    string orderUnit;
    // 每手股数
    int qtyPerhand;
    // 本次请求ID号
    string requestId;
    // json
    string json;
};
//////////////////////////////////////////////////////////////////////////////////////////////////


#endif
