#include "Config.h"

#include <string>
#include <fstream>
#include <sstream>
using namespace std;

Config::Config()
{ }

void Config::Init(const string &configFileName)
{
    configName = configFileName;
    cout << "ConfigFileName=" << configName << endl;
    string strData;
    string strConnect;
    string SetKey;
    string Setbuffer;
    ifstream getconnect(configName);
    while (getline(getconnect, strConnect))
    {
        //空白行
        if (strConnect == "")
        {
            continue;
        }
        //去除空格和空行
        strData = trim_formate(strConnect, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "Connect")
        {
            serverHost = GetSplit2(Setbuffer, ",", 1);
            vector<string> listhost = split1(serverHost, ":");
            serverIP = listhost[0];
            serverPort = atoi(listhost[1].c_str());
            break;
        }
    }
}

vector<string> Config::split1(const string& str, const string& pattern)
{
    vector<string> res;
    if (str == "")
        return res;
    //在字符串末尾也加入分隔符，方便截取最后一段
    std::string strs = str + pattern;
    size_t pos = strs.find(pattern);

    while (pos != strs.npos)
    {
        string temp = strs.substr(0, pos);
        res.push_back(temp);
        //去掉已分割的字符串,在剩下的字符串中进行分割
        strs = strs.substr(pos + 1, strs.size());
        pos = strs.find(pattern);
    }

    return res;
}

map<string, string> Config::parseMap(const string& data)
{
    map<string, string> orderMap;
    vector<string> orderData = split1(data, " ");

    for (vector<string>::iterator it = orderData.begin(); it != orderData.end(); it++)
    {
        string key = string(*it).substr(0, string(*it).find('='));
        transform(key.begin(), key.end(), key.begin(), ::toupper);

        string value = string(*it).substr(string(*it).find('=') + 1);

        // cout << " order info: key=" << key << ", value=" << value << endl;
        orderMap.insert(pair<string, string>(key, value));
    }

    return orderMap;
}

string Config::getMapValue(map<string, string> orderMap, const string& key, const string& defaultValue)
{
    string _key = key;
    transform(_key.begin(), _key.end(), _key.begin(), ::toupper);

    map<string, string>::iterator iter;

    iter = orderMap.find(_key);
    if (iter != orderMap.end())
    {
        return iter->second;
    }
    else
    {
        return defaultValue;
    }
}

//读取日志文件设置路径信息
void Config::getLogPath()
{
    cout << "\ngetLogPath:" << endl;
    string strData;
    string strgetLogPath;
    string SetKey;
    string Setbuffer;
    ifstream getLogPath(configName);
    while (getline(getLogPath, strgetLogPath))
    {
        //去除空格和空行
        strData = trim_formate(strgetLogPath, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData == "" || strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "LogPath")
        {
            logPath.islogpath = GetSplit2(Setbuffer, ",", 1);
            logPath.logpath = GetSplit2(Setbuffer, ",", 2);
        }
    }
}

//读取日志级别设置信息
void Config::getLogLevel()
{
    cout << "\ngetLogLevel:" << endl;
    string strData;
    string strgetLogLevel;
    string SetKey;
    string Setbuffer;
    ifstream getLogLevel(configName);
    while (getline(getLogLevel, strgetLogLevel))
    {
        //空白行
        if (strgetLogLevel == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strgetLogLevel, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "LogLevel")
        {
            logLevel.isloglevel = GetSplit2(Setbuffer, ",", 1);
            logLevel.loglevel = GetSplit2(Setbuffer, ",", 2);
        }
    }
}

//读取设置ClientNumber信息
void Config::getClientNumber()
{
    cout << "\ngetClientNumber:" << endl;
    string strData;
    string strgetClientNumber;
    string SetKey;
    string Setbuffer;
    ifstream getClientNumber(configName);
    while (getline(getClientNumber, strgetClientNumber))
    {
        //空白行
        if (strgetClientNumber == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strgetClientNumber, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "clientNumber")
        {
            clientNumber = GetSplit2(Setbuffer, ",", 1);
        }
        if (SetKey == "DLLPATHS")
        {
            dllpaths = GetSplit2(Setbuffer, ",", 1);
        }
    }
}

//warn和error日志记录方式
void Config::getLogLanguage()
{
    cout << "\ngetLogLanguage:" << endl;
    string strData;
    string strgetLogLanguage;
    string SetKey;
    string Setbuffer;
    ifstream getLogLanguage(configName);
    while (getline(getLogLanguage, strgetLogLanguage))
    {
        //空白行
        if (strgetLogLanguage == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strgetLogLanguage, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "LogLanguage")
        {
            LogLanguage = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
        }
    }
}


//获取终端采集控件位置信息
void Config::getDLLPATHS()
{
    cout << "\ngetDLLPATHS:" << endl;
    string strData;
    string strgetDLLPATHS;
    string SetKey;
    string Setbuffer;
    ifstream getDLLPATHS(configName);
    while (getline(getDLLPATHS, strgetDLLPATHS))
    {
        //空白行
        if (strgetDLLPATHS == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strgetDLLPATHS, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "DLLPATHS")
        {
            dllpaths = GetSplit2(Setbuffer, ",", 1);
        }
    }
}


//设置行情日志监控代码
void Config::getQuotationMonitor()
{
    cout << "\ngetQuotationMonitor:" << endl;
    string strData;
    string strgetQuotationMonitor;
    string SetKey;
    string Setbuffer;
    ifstream getQuotationMonitor(configName);
    while (getline(getQuotationMonitor, strgetQuotationMonitor))
    {
        //空白行
        if (strgetQuotationMonitor == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strgetQuotationMonitor, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "appendQuotationMonitor")
        {
            SubscriptStkMarket req;
            req.exchId = GetSplit2(Setbuffer, ",", 1);
            req.stkId = GetSplit2(Setbuffer, ",", 2);
            QuotationMonitor.push_back(req);
        }
    }
}

//读取柜员登录信息
void Config::getOptLogin()
{
    cout << "\ngetOptLogin:" << endl;
    string strData;
    string strOptLogin;
    string SetKey;
    string Setbuffer;
	ifstream getoptLogin(configName);
    while (getline(getoptLogin, strOptLogin))
    {
        //空白行
        if (strOptLogin == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strOptLogin, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "ReqOptLogin")
        {
            optLoginReq.OptId = GetSplit2(Setbuffer, ",", 1);
            optLoginReq.OptPwd = GetSplit2(Setbuffer, ",", 2);
            optLoginReq.OptMode = GetSplit2(Setbuffer, ",", 3);
        }
    }
}

//读取资金账号登录信息
void Config::getacctLogin()
{
    cout << "\ngetacctLogin:" << endl;
    string strData;
    string strAcctLogin;
    string SetKey;
    string Setbuffer;
    ifstream getacctLogin(configName);
    while (getline(getacctLogin, strAcctLogin))
    {    
        //空白行
        if (strAcctLogin == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strAcctLogin, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "ReqAcctLogin")
        {
            ReqAcctLoginField req;
            req.acctId = GetSplit2(Setbuffer, ",", 1);
            req.tradepwd = GetSplit2(Setbuffer, ",", 2);
            req.terminalInfo = GetSplit2(Setbuffer, ",", 3);
            acctLoginReq.push_back(req);
        }
    }
}

//读取通用接口实现委托信息
void Config::getorderInsert()
{
    cout << "\ngetorderInsert:" << endl;
    string strData;
    string strorderInsert;
    string SetKey;
    string Setbuffer;
    ifstream getacctLogin(configName);
    while (getline(getacctLogin, strorderInsert))
    {
        //空白行
        if (strorderInsert == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strorderInsert, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "ReqOrderInsert")
        {
            orderInsert.acctId = GetSplit2(Setbuffer, ",", 1);
            orderInsert.tradepwd = GetSplit2(Setbuffer, ",", 2);
            orderInsert.regId = GetSplit2(Setbuffer, ",", 3);
            orderInsert.exchId = GetSplit2(Setbuffer, ",", 4);
            orderInsert.stkId = GetSplit2(Setbuffer, ",", 5);
            orderInsert.orderPrice = GetSplit2(Setbuffer, ",", 6);
            orderInsert.orderQty = GetSplit2(Setbuffer, ",", 7);
            orderInsert.orderType = GetSplit2(Setbuffer, ",", 8);
            break;
        }
    }
}

//读取行情订阅信息
void Config::getsubstkMarket()
{
    cout << "\ngetstkMarket:" << endl;
    string strData;
    string strsubstkMarket;
    string SetKey;
    string Setbuffer;
    ifstream getacctLogin(configName);
    while (getline(getacctLogin, strsubstkMarket))
    {
        //空白行
        if (strsubstkMarket == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strsubstkMarket, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "SubscriptStkMarket")
        {
            SubscriptStkMarket req;
            req.SubFlag = GetSplit2(Setbuffer, ",", 1);
            req.exchId = GetSplit2(Setbuffer, ",", 2);
            req.stkId = GetSplit2(Setbuffer, ",", 3);
            req.businessType = GetSplit2(Setbuffer, ",", 4);
            subscriptstkmarket.push_back(req);
        }
    }
}

//读取成交订阅信息
void Config::getsubtrade()
{
    cout << "\ngetsubtrade:" << endl;
    string strData;
    string strsubtrade;
    string SetKey;
    string Setbuffer;
    ifstream getacctLogin(configName);
    while (getline(getacctLogin, strsubtrade))
    {
        //空白行
        if (strsubtrade == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strsubtrade, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData == "" || strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "SubscriptTrade")
        {
            SubscriptTrade req;
            req.SubType = GetSplit2(Setbuffer, ",", 1);
            req.SubFlag = GetSplit2(Setbuffer, ",", 2);
            req.acctId = GetSplit2(Setbuffer, ",", 3);
            req.clientId = GetSplit2(Setbuffer, ",", 4);
            req.senderSubId = GetSplit2(Setbuffer, ",", 5);
            req.routerId = GetSplit2(Setbuffer, ",", 6);
            req.tradePwd = GetSplit2(Setbuffer, ",", 7);
            req.optId = GetSplit2(Setbuffer, ",", 8);
            req.optPwd = GetSplit2(Setbuffer, ",", 9);
            req.optMode = GetSplit2(Setbuffer, ",", 10);
            subscripttrade.push_back(req);
        }
    }
}

//读取终端信息采集信息
void Config::getreportTerminalInfo()
{
    cout << "\ngetreportTerminalInfo:" << endl;
    string strData;
    string strInfo;
    string SetKey;
    string Setbuffer;
    ifstream getInfo(configName);
    while (getline(getInfo, strInfo))
    {
        //空白行
        if (strInfo == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strInfo, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "ReportTerminalInfo")
        {
            ReportTerminalInfo req;
            req.acctId = GetSplit2(Setbuffer, ",", 1);
            req.tradePwd = GetSplit2(Setbuffer, ",", 2);
            req.AppType = GetSplit2(Setbuffer, ",", 3);
            req.AppId = GetSplit2(Setbuffer, ",", 4);
            req.RelayAppID = GetSplit2(Setbuffer, ",", 5);
            req.F_TerminalOut = GetSplit2(Setbuffer, ",", 6);
            req.ClientIIP = GetSplit2(Setbuffer, ",", 7);
            req.ClientIPort = GetSplit2(Setbuffer, ",", 8);
            req.LoginTime = GetSplit2(Setbuffer, ",", 9);
            req.OperationMAC = GetSplit2(Setbuffer, ",", 10);
            ReportTerminalInfoReq.push_back(req);
        }
    }
}

//读取上海固收询价行情订阅
void Config::getsubscriptFixedIncomeQuotation()
{
    cout << "\ngetsubscriptFixedIncomeQuotation:" << endl;
    string strData;
    string strInfo;
    string SetKey;
    string Setbuffer;
    ifstream getInfo(configName);
    while (getline(getInfo, strInfo))
    {
        //空白行
        if (strInfo == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strInfo, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "SubscriptFixedIncomeQuotation")
        {
            fixedIncomeQuotation = GetSplit2(Setbuffer, ",", 1);
        }
    }
}


//读取通用接口配置信息
void Config::getDataPackInfo()
{
    cout << "\ngetDataPackInfo:" << configName << endl;
    string strData;
    string strConfigData;
    string SetKey;
    string Setbuffer;
    ifstream getconfigperf(configName);
    int count = 0;
    while (getline(getconfigperf, strConfigData))
    {
        //空白行
        if (strConfigData == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strConfigData, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "DataPackage_msgtype")
        {
            dp_msgtype = GetSplit2(Setbuffer, ",", 1);
            cout << "msgtype=" << dp_msgtype << endl;
            dp_syncFlag = GetSplit2(Setbuffer, ",", 2);
            cout << "syncFlag=" << dp_syncFlag << endl;
            continue;
        }
        if (SetKey == "DataPackage_Req")
        {
            cout << "Req:" << endl;
            map<string, string> queryMap;
            vector<string> buffer = split1(Setbuffer, ",");
            for (int i = 0; i < buffer.size(); i++)
            {
                vector<string> item = split1(buffer[i], ":");
                queryMap.insert(pair<string, string>(item[0], item[1]));
                cout << "key=" << item[0].c_str() << ",value=" << item[1].c_str() << endl;
            }
            dp_listReq.push_back(queryMap);
        }
    }
}

//读取兼容GWDPAPI接口配置信息
void Config::getGWDPAPIInfo()
{
    cout << "\ngetGWDPAPIInfo:" << configName << endl;
    string strData;
    string strConfigData;
    string SetKey;
    string Setbuffer;
    ifstream getconfigperf(configName);
    int count = 0;
    while (getline(getconfigperf, strConfigData))
    {
        //空白行
        if (strConfigData == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strConfigData, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "GWDPAPI_FunctionCode")
        {
            GWDPAPI_FunctionCode = GetSplit2(Setbuffer, ",", 1);
            printf("functioncode:%s\n", GWDPAPI_FunctionCode.c_str());
        }
        if (SetKey == "GWDPAPI_Req")
        {
            cout << "Req:" << endl;
            map<string, string> queryMap;
            vector<string> buffer = split1(Setbuffer, ",");
            for (int i = 0; i < buffer.size(); i++)
            {
                vector<string> item = split1(buffer[i], ":");
                queryMap.insert(pair<string, string>(item[0], item[1]));
                cout << "key=" << item[0].c_str() << ",value=" << item[1].c_str() << endl;
            }
            GWDPAPI_listReq.push_back(queryMap);
        }
    }
}

//读取兼容GWDPAPI接口配置信息
void Config::getGWStockInfo()
{
    cout << "\ngetGWStockInfo:" << configName << endl;
    string strData;
    string strConfigData;
    string SetKey;
    string Setbuffer;
    ifstream getconfigperf(configName);
    int count = 0;
    while (getline(getconfigperf, strConfigData))
    {
        //空白行
        if (strConfigData == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strConfigData, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');
        if (SetKey == "GWStock_FunctionCode")
        {
            GWStock_FunctionCode = GetSplit2(Setbuffer, ",", 1);
            printf("functioncode:%s\n", GWStock_FunctionCode.c_str());
        }
        if (SetKey == "GWStock_Req")
        {
            cout << "Req:" << endl;
            map<string, string> queryMap;
            vector<string> buffer = split1(Setbuffer, ",");
            for (int i = 0; i < buffer.size(); i++)
            {
                vector<string> item = split1(buffer[i], ":");
                queryMap.insert(pair<string, string>(item[0], item[1]));
                cout << "key=" << item[0].c_str() << ",value=" << item[1].c_str() << endl;
            }
            GWStock_listReq.push_back(queryMap);
        }
    }
}

void Config::getRTSubInfo()
{
    cout << "\ngetRTSubInfo:" << configName << endl;
    string strData;
    string strConfigData;
    string SetKey;
    string Setbuffer;
    ifstream getconfigperf(configName);
    int count = 0;
    while (getline(getconfigperf, strConfigData))
    {
        //空白行
        if (strConfigData == "")
        {
            continue;
        }

        //去除空格和空行
        strData = trim_formate(strConfigData, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "RTSubscAPI_OptInfo")
        {
            RTSub_optId = GetSplit2(Setbuffer, ",", 1);
            RTSub_optPwd = GetSplit2(Setbuffer, ",", 2);
            RTSub_optMode = GetSplit2(Setbuffer, ",", 3);
        }
        if (SetKey == "RTSubscAPI_AcctInfo")
        {
            AcctInfo acctinfo;
            acctinfo.acctId = GetSplit2(Setbuffer, ",", 1);
            acctinfo.tradepwd = GetSplit2(Setbuffer, ",", 2);
            acctinfo.subType = GetSplit2(Setbuffer, ",", 3);
            acctinfo.clientId = GetSplit2(Setbuffer, ",", 4);
            acctinfo.sendsubId = GetSplit2(Setbuffer, ",", 5);
            RTSub__listAcctInfos.push_back(acctinfo);
        }
    }
}

