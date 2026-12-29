#ifndef _UAPIConfig_H
#define _UAPIConfig_H

#include "Struct.h"
#include "util.h"

#include <string>
#include <cstring>
#include <fstream>
#include <sstream>
#include<iostream>

using namespace std;

class Config
{
public :
    Config();
    void Init(const string & configFileName);
    vector<string> split1(const string& str, const string& pattern);
    map<string, string> parseMap(const string& data);
    string getMapValue(map<string, string> orderMap, const string& key, const string& defaultValue);

    //读取日志文件设置路径信息
    LogPath logPath;
    void getLogPath();  
    
    //读取日志级别设置信息
    LogLevel logLevel;
    void getLogLevel();
  
    //读取设置ClientNumber信息
    string clientNumber;
    void getClientNumber();

    //warn和error日志记录方式
    int LogLanguage = -1;
    void getLogLanguage();
    
    //获取终端采集控件位置信息
    string dllpaths;
    void getDLLPATHS();

    //设置行情日志监控代码
    vector<SubscriptStkMarket> QuotationMonitor;
    void getQuotationMonitor();

    //读取柜员登录信息
    ReqOptLoginField optLoginReq;
    void getOptLogin();
    
    //读取资金账号登录信息
    vector<ReqAcctLoginField> acctLoginReq;
    void getacctLogin();
    
    //读取通用接口实现委托信息
    ReqOrderInsert orderInsert;
    void getorderInsert();
   
    //读取行情订阅信息
    vector<SubscriptStkMarket> subscriptstkmarket;
    void getsubstkMarket();
   
    //读取成交订阅信息
    vector<SubscriptTrade> subscripttrade;
    void getsubtrade(); 
   
    //读取终端信息采集信息
    vector<ReportTerminalInfo> ReportTerminalInfoReq;
    void getreportTerminalInfo();
       
    //读取上海固收询价行情订阅
    string fixedIncomeQuotation;
    void getsubscriptFixedIncomeQuotation();

    //读取通用接口配置信息
    string dp_msgtype;
    string dp_syncFlag;
    vector<map<string, string>> dp_listReq;
    void getDataPackInfo();

    //读取兼容GWDPAPI接口配置信息
    string GWDPAPI_FunctionCode;
    vector<map<string, string>> GWDPAPI_listReq;
    void getGWDPAPIInfo();

    //读取兼容GWStock接口配置信息
    string GWStock_FunctionCode;
    vector<map<string, string>> GWStock_listReq;
    void getGWStockInfo();

    //读取兼容RTSubscApi接口配置信息
    string RTSub_optId;
    string RTSub_optPwd;
    string RTSub_optMode;
    vector<AcctInfo> RTSub__listAcctInfos;
    void getRTSubInfo();

public:
    string configName;  //文件名称
    string serverHost;  //连接地址IP:port
    string serverIP;    //连接IP
    int serverPort;     //连接port
};

#endif
