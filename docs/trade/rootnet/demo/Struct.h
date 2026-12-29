#ifndef _Struct_H
#define _Struct_H

#include <string>

using namespace std;

struct AcctInfo
{
    string acctId;
    string tradepwd;
    string subType;
    string clientId;
    string sendsubId;
};


//日志路径
struct LogPath
{
    string islogpath;
    string logpath;
};

//日志级别
struct LogLevel
{
    string isloglevel;
    string loglevel;
};

//柜员登录
struct ReqOptLoginField
{
    string OptId;
    string OptPwd;
    string OptMode;
};

//资金账号登录
struct ReqAcctLoginField
{
    string acctId;
    string tradepwd;
    string terminalInfo;
};

//委托
struct ReqOrderInsert
{
    string acctId;
    string tradepwd;
    string regId;
    string exchId;
    string stkId;
    string orderPrice;
    string orderQty;
    string orderType;
};

//行情订阅
struct SubscriptStkMarket
{
    string SubFlag;
    string businessType;
    string exchId;
    string stkId;
};

//成交订阅
struct SubscriptTrade
{
    string SubType;
    string SubFlag;
    string acctId; 
    string clientId;
    string senderSubId;
    string routerId;
    string tradePwd;
    string optId;
    string optPwd;
    string optMode;
};

//期货终端信息采集
struct ReportTerminalInfo
{
    string acctId;
    string tradePwd;
    string AppType;
    string AppId;
    string RelayAppID;
    string F_TerminalOut;
    string ClientIIP;
    string ClientIPort;
    string LoginTime;
    string OperationMAC;
};

//通用接口使用
struct DataPackageInfo
{
    string msgtype;
    string syncFlag;
    string rsp;
};

#endif
