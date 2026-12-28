//---------------------------------------------------------------------
// UAPIClientApi对象头文件,UAPI_C++对外的入口
// 用户需要实例化UAPIClientApi后，就可以调用UAPI_C++对外公开的方法
// 
// Version：UAPI_26.4.0.0
// 调用者
//  __________________________________________________________________________________________________________
// |版本号   | 内容                                                                                           |
// |_________|________________________________________________________________________________________________| 
// |24.6.0.0 | UAPIPackHead.h文件中，UAPIPackHead类中requestId的数据类型由int类型改为int64_t类型。            |
// |_________|________________________________________________________________________________________________|
// |24.9.0.0 | UAPIClient.h文件中，UAPIClient类中增加方法appendQuotationMonitor(string exchid, string stkCode)|
// |_________|________________________________________________________________________________________________|
// |25.2.0.0 | UAPIClient.h文件中，UAPIClient类中增加变量LogLanguage，设置warn和error日志记录语种             |
// |_________|________________________________________________________________________________________________|
// |26.4.0.0 | UAPIClient.h文件中，UAPIClient类中增加上海固收询价行情订阅功能                                 |
// |_________|________________________________________________________________________________________________|

#ifndef _UAPIClientApi_H
#define _UAPIClientApi_H

#include "UAPIMarketData.h"
#include "UAPITrade.h"
#include "UAPIGenericStructure.h"
#include "UAPIStruct.h"
#include "UAPIEnumInfo.h"

#include "string.h"
#include <vector>
#include <map>
using namespace std;
using namespace RootNet;

class UAPIClientApi
{
public:
	///构造函数
	UAPIClientApi();

	///析构函数
	~UAPIClientApi();

private:
	void* handler;

public:
	string host;	//连接UGW地址，格式样例：172.20.1.74:9900|172.20.1.73:9900
	bool IsRecordPerformaceLog;	//是否记录性能日志
	int QUERYTIMEOUT;	//兼容GWStock使用的配置项，查询TIMEOUT时间，单位毫秒
	string clientNumber;	//管控的number值
	int LogLanguage;	//warn和error日志记录语种，默认值1，1-中文记录warn和error日志，2-英文记录warn和error日志，3-中文和英文记录warn和error日志

	///连接
	bool Connect();

	/// <summary>
	/// 带返回连接信息的连接方法
	/// </summary>
	/// <returns>连接成功时返回空，连接失败时返回失败信息</returns>
	string Connect_Ex();

	//得到连接状态
	bool IsConnected();

	//断开连接
	void DisConnect();

	/// <summary>
	/// 获取加密密文
	/// </summary>
	/// <param name="pwd">密码明文</param>
	/// <returns>加密后的密码密文</returns>
	string GetEncryptPwd(const string& pwd);

	/// <summary>
	/// 获取连接失败
	/// </summary>
	/// <returns>配合Connect使用，获取连接失败信息</returns>
	string GetConnectFailInfo();

	/// <summary>
	/// 设置日志路径
	/// </summary>
	/// <param name="logpaths">日志记录路径</param>
	void SetLogPaths(const string& logpaths);

	/// <summary>
	///	设置日志级别
	/// </summary>
	/// <param name="level">level：日志级别，1-Debug,2-Info,3-Warn,4-Error</param>
	void SetLogLevel(int level);

	/// <summary>
	/// 设置TerminalInfoAPI.dll路径
	/// </summary>
	/// <param name="dllpaths"></param>
	void SetDLLPaths(const string& dllpaths);

	/// <summary>
	/// 获取期货终端信息方法
	/// </summary>
	/// <param name="appvendor">appvendor</param>
	/// <returns>Terminal</returns>
	string GetTerminalByAppvendor(const string& appvendor);

	/// <summary>
	/// 设置行情日志监控代码
	/// </summary>
	/// <param name="exchId">监控市场</param>
	/// <param name="stkCode">监控代码</param>
	void appendQuotationMonitor(string exchId, string stkCode);

	/// <summary>
	/// 期货终端信息上报
	/// </summary>
	/// <param name="queryCond">期货终端信息上报请求对象</param>
	/// <returns>期货终端信息上报应答对象</returns>
	RspReportTerminalInfo ReportTerminalInfo(ReqReportTerminalInfo& queryCond);

	/// <summary>
	/// 柜员登录
	/// </summary>
	/// <param name="queryCond">柜员登录请求对象</param>
	/// <returns>柜员登录应答对象</returns>
	RspOptLogin OptLogin(ReqOptLogin& queryCond);

	/// <summary>
	/// 资金账户登录
	/// </summary>
	/// <param name="queryCond">资金账户登录请求对象</param>
	/// <returns>资金账户登录应答对象</returns>
	RspAcctLogin AcctLogin(ReqAcctLogin& queryCond);

	/// <summary>
	/// 注册行情回调处理对象指针
	/// </summary>
	/// <param name="MDSpi">行情回调处理对象</param>
	void RegisterMarketDataSpi(UAPIMarketDataSpi* MDSpi);

	/// <summary>
	/// 行情订阅
	/// </summary>
	/// <param name="queryConde">行情订阅请求对象</param>
	/// <returns>行情订阅应答对象</returns>
	RspSubscriptStkMarket SubscriptStkMarket(ReqSubscriptStkMarket& queryConde);

	/// <summary>
	/// 注册交易接口回调处理对象指针
	/// </summary>
	/// <param name="TSpi">交易接口回调处理对象</param>
	void RegisterTradeSpi(UAPITradeSpi* TSpi);

	/// <summary>
	/// 成交订阅
	/// </summary>
	/// <param name="queryCond">成交订阅请求对象</param>
	/// <returns>成交订阅应答对象</returns>
	RspSubscriptTrade SubscriptTrade(ReqSubscriptTrade& queryCond);

	/// <summary>
	/// 通用接口
	/// </summary>
	/// <param name="queryCond">通用接口请求对象</param>
	/// <param name="syncFlag">同步/异步标志，true-同步，false-异步</param>
	void ExchangeMessage(DataPackage& queryCond, bool syncFlag);

	/// <summary>
	/// 上海固收询价行情订阅
	/// </summary>
	/// <param name="queryCond">上海固收询价行情订阅请求对象</param>
	/// <returns>上海固收询价行情订阅应答对象</returns>
	RspSubscriptFixedIncomeQuotation SubscriptFixedIncomeQuotation(ReqSubscriptFixedIncomeQuotation& queryCond);

#ifdef WIN32
	//（成交订阅API使用的私有方法,不被可调用）
	bool RTSubInitalize(string host);

	//（成交订阅API使用的私有方法,不被可调用）
	void RTSubUninitialize();

	//（成交订阅API使用的私有方法,不被可调用）
	int RTSubscAPISetOptInfo(char const* optId, char const* optPwd, char const* optMode);

	//（成交订阅API使用的私有方法,不被可调用）
	void RTSubscAPIAddSubscribeAcctInfos(char const* acctId, char const* tradePwd, char const* subType, char const* clientId, char const* sendersubId);

	//（成交订阅API使用的私用方法，不被可调用）
	bool RTSubscAPISubscribe();

	//（成交订阅API使用的私用方法，不被可调用）
	bool RTSubscAPIUnsubscribe();

	//（成交订阅API使用的私用方法，不被可调用）
	int RTSubscAPIGetFirstMessage();

	//（成交订阅API使用的私用方法，不被可调用）
	int RTSubscAPIGetRecord();

	//（成交订阅API使用的私用方法，不被可调用）
	int RTSubscAPIGetValue(short sRecNo, char const* strFieldName, char* outBuffer);

	//（成交订阅API使用的私用方法，不被可调用）
	int RTSubscAPIRebuild();

	//（成交订阅API使用的私用方法，不被可调用）
	int RTSubscAPIGetRebuildFirstMessage();

	//（成交订阅API使用的私用方法，不被可调用）
	int  RTSubscAPIGetRebuildRecord();

	//（成交订阅API使用的私用方法，不被可调用）
	int RTSubscAPIGetRebuildValue(short sRecNo, char const* strFieldName, char* outBuffer);

	//（成交订阅API使用的私用方法，不被可调用）
	void SetHandler(int types, RTSubscAPIEventHandler h, void* p);

	//（成交订阅API使用的私用方法，不被可调用）
	int RTSubscAPIGetAccountSubscStatusHandler(char const* acctId, char* outBuffer);
#endif
	//////////////////////////////////////////////////////////////////////////////////////////////////
	// 以下为RNAPI特殊定制化接口，非UAPI_C++常规对外公开接口，非RNAPI特殊定制化用户不要调用

		//获得版本信息
	string GetVersion();

	//获得最近错误信息
	string GetLastError();

	/// <summary>
	/// 连接
	/// </summary>
	/// <param name="connectInfo">连接应答结构体</param>
	/// <param name="ip">UGW地址</param>
	/// <param name="port">UGW端口</param>
	/// <param name="recvtimeout">接收超时时间（暂时未使用）</param>
	/// <returns>0成功，其他表示失败</returns>
	int Connect(MsgConnectInfo& connectInfo, const string& ip, int port, int recvtimeout = 30);

	/// <summary>
	/// 重新连接
	/// </summary>
	/// <param name="connectInfo">连接应答结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int ReConnect(MsgConnectInfo& connectInfo);

	/// <summary>
	/// 柜员登录
	/// </summary>
	/// <param name="userId">柜员账号</param>
	/// <param name="password">柜员密码</param>
	/// <returns>0成功，其他表示失败</returns>
	int OptLogin(const string& userId, const string& password);

	/// <summary>
	/// 资金账户登录
	/// </summary>
	/// <param name="acctId">资金账号</param>
	/// <param name="password">资金账号密码</param>
	/// <param name="msgAccountLoginInfo">应答结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int AccountLogin(const string& acctId, const string& password, MsgAccountLogin& msgAccountLoginInfo);

	/// <summary>
	/// 同步期权合约查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="futureInfos">应答结构体</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryFuture(const QueryFutureInfoCondition& queryCond, vector<MsgFutureInfo>& futureInfos, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 同步证券信息查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="stkInfo">应答结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryStkInfo(const QueryStkInfoCondition& queryCond, MsgStkInfo& stkInfo);

	/// <summary>
	/// 异步证券信息查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryStkInfo(const QueryStkInfoCondition& queryCond);

	/// <summary>
	/// 行情订阅
	/// </summary>
	/// <param name="subQutaList">请求入参List</param>
	/// <param name="subType">订阅/退订</param>
	/// <returns>0成功，其他表示失败</returns>
	int SubscriptQuota(const vector<SubQuotaContent>& subQutaList, SubType subType = Subscribe);

	/// <summary>
	/// 同步资金账户查询
	/// </summary>
	/// <param name="acctId">资金账号</param>
	/// <param name="accountInfo">应答结构体</param>
	/// <param name="currencyId">币种</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryAccountInfo(const string& acctId, MsgAccountInfo& accountInfo, const string& currencyId = CurrencyID::RMB);

	/// <summary>
	/// 异步资金账户查询
	/// </summary>
	/// <param name="acctId">资金账号</param>
	/// <param name="currencyId">币种</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryAccountInfo(const string& acctId, const string& currencyId = CurrencyID::RMB);

	/// <summary>
	/// 异步资金账户查询
	/// </summary>
	/// <param name="acctId">资金账号</param>
	/// <param name="requestId">请求ID</param>
	/// <param name="currencyId">币种</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryAccountInfo(const string& acctId, string& requestId, const string& currencyId = CurrencyID::RMB);

	/// <summary>
	/// 同步期货资金账户查询
	/// </summary>
	/// <param name="acctId">资金账号</param>
	/// <param name="futAccountInfo">应答结构体</param>
	/// <param name="currencyId">币种</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryFutureAccountInfo(const string& acctId, MsgFutAccountInfo& futAccountInfo, const string& currencyId = CurrencyID::RMB);

	/// <summary>
	/// 异步期货资金账户查询
	/// </summary>
	/// <param name="acctId">资金账号</param>
	/// <param name="currencyId">币种</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryFutureAccountInfo(const string& acctId, const string& currencyId = CurrencyID::RMB);

	/// <summary>
	/// 同步持仓查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="positionInfos">应答结构体</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryPosition(const QueryPositionCondition& queryCond, vector<MsgPositionInfo>& positionInfos, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 异步持仓查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryPosition(const QueryPositionCondition& queryCond, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 异步持仓查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryPosition(const QueryPositionCondition& queryCond, string& requestId, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 同步报单查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="orderInfos">应答结构体</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryOrder(const QueryOrderCondition& queryCond, vector<MsgOrderInfo>& orderInfos, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 异步报单查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryOrder(const QueryOrderCondition& queryCond, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 异步报单查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryOrder(const QueryOrderCondition& queryCond, string& requestId, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 同步成交查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="knockInfos">应答结构体</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryTrade(const QueryNockCondition& queryCond, vector<MsgKnockInfo>& knockInfos, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 异步成交查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryTrade(const QueryNockCondition& queryCond, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 异步成交查询
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <param name="maxRowNum">每次返回的最大记录数</param>
	/// <param name="pageNum">查询序号</param>
	/// <returns>0成功，其他表示失败</returns>
	int QueryTrade(const QueryNockCondition& queryCond, string& requestId, int maxRowNum = 100, int pageNum = 1);

	/// <summary>
	/// 同步查询可用于卖出、申购、赎回数量
	/// </summary>
	/// <param name="queryCond">请求入参结构体</param>
	/// <param name="qryNumInfo">应答结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncQueryNum(const QueryNumCondition& queryCond, QuerYNumInfo& qryNumInfo);

	/// <summary>
	/// 同步报单
	/// </summary>
	/// <param name="orderNewInfo">请求入参结构体</param>
	/// <param name="newOrderMsg">应答结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncOrderNew(const OrderNewInfo& orderNewInfo, MsgOrderNew& newOrderMsg);

	/// <summary>
	/// 异步报单
	/// </summary>
	/// <param name="orderNewInfo">请求入参结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderNew(const OrderNewInfo& orderNewInfo);

	/// <summary>
	/// 异步报单
	/// </summary>
	/// <param name="orderNewInfo">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderNew(const OrderNewInfo& orderNewInfo, string& requestId);

	/// <summary>
	/// 同步撤单
	/// </summary>
	/// <param name="orderCancelInfo">请求入参结构体</param>
	/// <param name="cancelOrderMsg">应答结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int SyncOrderCancel(const OrderCancelInfo& orderCancelInfo, MsgOrderCancel& cancelOrderMsg);

	/// <summary>
	/// 异步撤单
	/// </summary>
	/// <param name="orderCancelInfo">请求入参结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderCancel(const OrderCancelInfo& orderCancelInfo);

	/// <summary>
	/// 异步撤单
	/// </summary>
	/// <param name="orderCancelInfo">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderCancel(const OrderCancelInfo& orderCancelInfo, string& requestId);

	/// <summary>
	/// 成交订阅
	/// </summary>
	/// <param name="acctId">资金账号</param>
	/// <param name="pwd">资金账号密码</param>
	/// <param name="subType">订阅标志</param>
	/// <param name="clientId">默认ALL 订阅全部客户端成交，接收自身报单的成交（报单时送入）</param>
	/// <param name="SenderSubId">订阅唯一标识</param>
	/// <returns>0成功，其他表示失败</returns>
	int SubscriptTrade(const string& acctId, const string& pwd, SubType subType = Subscribe, const string& clientId = "ALL", const string& SenderSubId = "RNAPICPP");

	/// <summary>
	/// Quota异步报单
	/// </summary>
	/// <param name="orderNewInfo1">请求入参结构体</param>
	/// <param name="orderNewInfo2">请求入参结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int QuotaOrderNew(const QuotaOrderNewInfo& orderNewInfo1, const QuotaOrderNewInfo& orderNewInfo2);

	/// <summary>
	/// Quota异步撤单
	/// </summary>
	/// <param name="orderCancelInfo1">请求入参结构体</param>
	/// <param name="orderCancelInfo2">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <returns>0成功，其他表示失败</returns>
	int QuotaOrderCancel(const QuotaOrderCancelInfo& orderCancelInfo1, const QuotaOrderCancelInfo& orderCancelInfo2, string& requestId);

	/// <summary>
	/// 批量委托
	/// </summary>
	/// <param name="orderNewInfoList">请求入参结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderListNew(const vector<OrderNewInfo>& orderNewInfoList);

	/// <summary>
	/// 批量委托
	/// </summary>
	/// <param name="orderNewInfoList">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderListNew(const vector<OrderNewInfo>& orderNewInfoList, string& requestId);

	/// <summary>
	/// 批量撤单
	/// </summary>
	/// <param name="orderCancelInfoList">请求入参结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderListCancel(const vector<OrderCancelInfo>& orderCancelInfoList);

	/// <summary>
	///  批量撤单
	/// </summary>
	/// <param name="orderCancelInfoList">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <returns>0成功，其他表示失败</returns>
	int OrderListCancel(const vector<OrderCancelInfo>& orderCancelInfoList, string& requestId);

	/// <summary>
	/// 查询可买数量
	/// </summary>
	/// <param name="queryBuyQty">请求入参结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int GetBuyQtyForSelf(const QueryBuyQty& queryBuyQty);

	/// <summary>
	/// 查询可买数量
	/// </summary>
	/// <param name="queryBuyQty">请求入参结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <returns>0成功，其他表示失败</returns>
	int GetBuyQtyForSelf(const QueryBuyQty& queryBuyQty, string& requestId);

	/// <summary>
	/// 查询可卖数量
	/// </summary>
	/// <param name="querySellQty">请求结构体</param>
	/// <returns>0成功，其他表示失败</returns>
	int GetSellQtyForSelf(const QuerySellQty& querySellQty);

	/// <summary>
	/// 查询可卖数量
	/// </summary>
	/// <param name="querySellQty">请求结构体</param>
	/// <param name="requestId">请求ID</param>
	/// <returns>0成功，其他表示失败</returns>
	int GetSellQtyForSelf(const QuerySellQty& querySellQty, string& requestId);
	//////////////////////////////////////////////////////////////////////////////////////////////////

};

//兼容GWStock类
class IPackage
{
public:
	///构造函数
	IPackage();

	///析构函数
	~IPackage();

	/// <summary>
	/// 初始化IPackage对象
	/// </summary>
	/// <param name="clientAPI">uapi对象</param>
	/// <returns></returns>
	bool createDispatch(UAPIClientApi* clientAPI);

	/// <summary>
	/// 设置调用功能代码
	/// 调用设置功能号接口时，清空入参内存
	/// </summary>
	/// <param name="strFunctionCode">功能号</param>
	/// <returns></returns>
	bool SetFunctionCode(string strFunctionCode);

	/// <summary>
	/// 设置请求域总数
	/// </summary>
	/// <param name="lRcdCnt"></param>
	/// <returns></returns>
	bool SetRecordCount(long lRcdCnt);

	/// <summary>
	/// 设置记录字段
	/// </summary>
	/// <param name="RecordNo">记录号，以1为基数的正整数</param>
	/// <param name="DataName">字段名称</param>
	/// <param name="NewValue">为该字段设置的新值</param>
	/// <returns></returns>
	bool SetValue(short RecordNo, string DataName, string NewValue);

	/// <summary>
	/// 读取记录数
	/// </summary>
	/// <returns></returns>
	long GetRecordCount();

	/// <summary>
	/// 读取记录字段
	/// </summary>
	/// <param name="RecordNo">记录号，从1开始</param>
	/// <param name="DataName">字段名称</param>
	/// <returns></returns>
	string GetValue(short RecordNo, string DataName);

	/// <summary>
	/// 取回应的成功标志
	/// </summary>
	/// <returns></returns>
	bool GetSuccessFlg();

	/// <summary>
	/// 获取错误代码
	/// </summary>
	/// <returns></returns>
	string GetErrId();

	/// <summary>
	/// 获取错误信息
	/// </summary>
	/// <returns></returns>
	string GetErrMsg();

	/// <summary>
	/// 取证券代码结束标志
	/// </summary>
	/// <returns></returns>
	bool GetEndFlg();

	/// <summary>
	/// 数据发送与接收
	/// </summary>
	/// <returns></returns>
	bool ExchangeMessage();

public:
	DataPackage ipackage;
	int RecordCount = 0;
	void* uapihandler;
};

//兼容GWDPAPI
class CPackage
{
public:
	//构造
	CPackage();
	//析构
	~CPackage();

	/// <summary>
	///  初始化,生成输出类CPackage的实例后，必须调用初始化方法Init(),Init()失败后请不要继续后续操作
	/// </summary>
	/// <returns></returns>
	bool Init(UAPIClientApi* clientAPI);

	/// <summary>
	/// 清理运行环境，释放API运行过程中申请的环境
	/// </summary>
	/// <returns></returns>
	bool UnInit();

	/// <summary>
	/// 清空发送包数据，清空上一次发送时设置的相关请求参数
	/// 清空请求包和应答包
	/// </summary>
	void ClearSendPackage();

	/// <summary>
	/// 设置请求功能号，在组一个新的请求包时，先调用此方法
	/// </summary>
	void SetFunctionCode(const char* strFunctionCode);

	/// <summary>
	/// 设置包头flag
	/// </summary>
	/// <param name="nNewValue">flags=0,在首次查询或者其他操作;flags=2,表示连续请求的后续请求（请求时使用），一般用于查询请求的“下一页”时使用</param>
	void SetFlags(short nNewValue);

	/// <summary>
	/// 设置请求参数
	/// </summary>
	/// <param name="iRecNo">域号（0，1，2，3，....），通常在0域设置，请求的记录条数（recordCnt）,其他域放置请求相关参数</param>
	/// <param name="sFieldName">参数字典项，具体定义参见外围业务接口文档《RootNetTradeInterface_V2.0.xlsx》</param>
	/// <param name="sFieldValue">参数值，密码字段直接送明文，API会自动加密后组包</param>
	/// <returns></returns>
	bool SetValue(int iRecNo, const char* sFieldName, const char* sFieldValue);

	/// <summary>
	/// 交互，返回true表示通讯交互成功，可以取0域返回的successFlg来判断业务是否成功
	/// 如果successFlg=0表示业务处理成功，可以取0域返回的记录数（recordCnt），还可以取业务接口文档中定义的每一域的返回参数。
	/// 如果successFlg不等于0表示业务处理失败，可以获取0域返回的错误代码（errorCode）和错误信息（failInfo）
	/// </summary>
	/// <returns></returns>
	bool ExchangeMessage();

	/// <summary>
	/// 获取应答数据：从应答包获取应答数据，需要在ExchangeMessage()后调用
	/// </summary>
	/// <param name="iRecNo">域号（0，1，2，3，....），在0域获取recordCnt、successFlg、errorCode、failInfo，其他域放置请求相关参数</param>
	/// <param name="sFieldName">参数字典项，具体定义参见外围业务接口文档《RootNetTradeInterface_V2.0.xlsx》</param>
	/// <returns></returns>
	string  GetValue(int iRecNo, const char* sFieldName);

public:
	DataPackage ipackage;
	int RecordCount = 0;
	string memo;
	void* uapihandler;
};

//兼容RTSubscAPIHadle
#ifdef WIN32
/// <summary>
/// 创建API对象
/// </summary>
/// <param name="ip">UGW地址</param>
/// <param name="port">UGW端口</param>
/// <returns></returns>
extern "C" __declspec(dllexport) RTSubscAPIHandle __stdcall RTSubscAPICreate(const string & ip, int port, string clientNumber = "00001");

/// <summary>
/// 销毁API对象
/// </summary>
/// <param name="handle"></param>
/// <returns></returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIDispose(RTSubscAPIHandle handle);

/// <summary>
/// 初始化
/// </summary>
/// <returns></returns>
extern "C" __declspec(dllexport) bool __stdcall RTSubscAPIInitialize();

/// <summary>
/// 设置柜员信息
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="optId">柜员账户，不能传入空指针</param>
/// <param name="optPwd">柜员密码，不能传入空指针</param>
/// <param name="optInfo">柜员信息，不能传入空指针</param>
/// <returns></returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPISetOptInfo(RTSubscAPIHandle handle, char const* optId, char const* optPwd, char const* optInfo);

/// <summary>
/// 向API对象中增加订阅账户，使用者只能在订阅或重制前或在退订后、下次订阅或重制前调用此函数
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="acctId">订阅账户的ID，不能传入空指针</param>
/// <param name="tradePwd">订阅账户的交易密码，不能传入空指针</param>
/// <param name="subType"></param>
/// <param name="clientId">客户端标识</param>
/// <param name="sendersubId"></param>
/// <returns></returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIAddSubscribeAcct(RTSubscAPIHandle handle, char const* acctId, char const* tradePwd, char const* subType, char const* clientId, char const* sendersubId);

/// <summary>
/// 令指定的API开始成交订阅
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <returns></returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPISubscribe(RTSubscAPIHandle handle);

/// <summary>
/// 令指定的API开始退订成交订阅
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <returns></returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIUnsubscribe(RTSubscAPIHandle handle);

/// <summary>
/// 令指定的API对象中的“当前消息”变为未读消息队列中的第一条消息
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <returns></returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIGetFirstMessage(RTSubscAPIHandle handle);

/// <summary>
/// 获取指定API对象中“当前消息”的域数目（编号为1至域数目）
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <returns>当前重制消息”的域数目</returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIGetRecord(RTSubscAPIHandle handle);

/// <summary>
/// 获取指定API对象中“当前消息”的指定域中的指定字段
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="sRecNo">域编号，有效范围是1至GetRecord的返回值</param>
/// <param name="strFieldName">字段名称</param>
/// <param name="outBuffer">足够大的一块内存缓冲区，用于接收字段值，或者是空指针</param>
/// <returns>如果outBuffer是空指针，则返回字段值的长度;果outBuffer不是空指针，则返回0</returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIGetValue(RTSubscAPIHandle handle, short sRecNo, char const* strFieldName, char* outBuffer);

/// <summary>
/// 获取指定API对象中“当前消息”的功能号
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="outBuffer">接收功能号</param>
/// <returns></returns>
extern "C" __declspec(dllexport) void __stdcall RTSubscAPIGetFunctionCode(RTSubscAPIHandle handle, char* outBuffer);

/// <summary>
/// 令指定的API开始重制。重制时会自动开始订阅，不应再调用Subscribe函数
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <returns>0表示成功，其他值表示失败</returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIRebuild(RTSubscAPIHandle handle);

/// <summary>
/// 令指定的API对象中的“当前重制消息”变为未读重制消息队列中的第一条消息
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <returns>0表示成功，其他值表示失败</returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIGetRebuildFirstMessage(RTSubscAPIHandle handle);

/// <summary>
/// 获取指定API对象中“当前重制消息”的域数目（编号为1至域数目）
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <returns>当前重制消息”的域数目</returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIGetRebuildRecord(RTSubscAPIHandle handle);

/// <summary>
/// 获取指定API对象中“当前重制消息”的指定域中的指定字段
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="sRecNo">域编号，有效范围是1至GetRebuildRecord的返回值</param>
/// <param name="strFieldName">字段名称</param>
/// <param name="outBuffer">足够大的一块内存缓冲区，用于接收字段值，或者是空指针</param>
/// <returns>如果outBuffer是空指针，则返回字段值的长度;果outBuffer不是空指针，则返回0</returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIGetRebuildValue(RTSubscAPIHandle handle, short sRecNo, char const* strFieldName, char* outBuffer);

/// <summary>
/// NewMessage事件
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="handler">事件处理指针</param>
/// <param name="param"></param>
/// <returns></returns>
extern "C" __declspec(dllexport) void __stdcall RTSubscAPISetMessageHandler(RTSubscAPIHandle handle, RTSubscAPIEventHandler handler, void* param);

/// <summary>
/// MQException事件
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="handler">事件处理指针</param>
/// <param name="param"></param>
/// <returns></returns>
extern "C" __declspec(dllexport) void __stdcall RTSubscAPISetMQExceptionHandler(RTSubscAPIHandle handle, RTSubscAPIEventHandler handler, void* param);

/// <summary>
/// HeartbeatTimeout事件
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="handler">事件处理指针</param>
/// <param name="param"></param>
/// <returns></returns>
extern "C" __declspec(dllexport) void __stdcall RTSubscAPISetHeartbeatTimeoutHandler(RTSubscAPIHandle handle, RTSubscAPIEventHandler handler, void* param);

/// <summary>
/// RebuildMessage事件
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="handler">事件处理指针</param>
/// <param name="param"></param>
/// <returns></returns>
extern "C" __declspec(dllexport) void __stdcall RTSubscAPISetRebuildMessageHandler(RTSubscAPIHandle handle, RTSubscAPIEventHandler handler, void* param);

/// <summary>
/// 资金账号订阅状态
/// </summary>
/// <param name="handle">RTSubscAPICreate返回的API对象，不能传入无效句柄</param>
/// <param name="acctId">资金账号</param>
/// <param name="outBuffer">订阅状态</param>
/// <returns></returns>
extern "C" __declspec(dllexport) int __stdcall RTSubscAPIGetAccountSubscStatusHandler(RTSubscAPIHandle handle, char const* acctId, char* outBuffer);

#endif // !WIN32

#endif
