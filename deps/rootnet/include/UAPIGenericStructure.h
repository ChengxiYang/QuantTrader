//---------------------------------------------------------------------
// 按照每个业务封装的请求Req、应答Rsp方法，用户在使用具体的业务接口时，
// 请求Req调用封装的Set方法进行入参，应答Rsp调用具体数据类型Get方法获取
// 指定域和key的值
// 
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef _UAPIGenericStructure_H
#define _UAPIGenericStructure_H

#include"UAPIGeneralMethods.h"

class ReqOptLogin : public UAPIGeneralMethods
{
public:
	void SetOptId(const string& value);
	void SetOptPwd(const string& value);
	void SetOptMode(const string& value);
};

class RspOptLogin : public UAPIGeneralMethods
{
public:
	RspOptLogin();
	~RspOptLogin();
};

class ReqAcctLogin : public UAPIGeneralMethods
{
public:
	void SetAcctId(const string& value);
	void SetTradePwd(const string& value);
	void SetTerminalInfo(const string& value);
};

class RspAcctLogin : public UAPIGeneralMethods
{
public:
	RspAcctLogin();
	~RspAcctLogin();
};

class ReqSubscriptTrade : public UAPIGeneralMethods
{
public:
	void SetSubType(const string& value);
	void SetSubFlag(const string& value);
	void SetAcctId(const string& value);
	void SetClientId(const string& value);
	void SetSenderSubId(const string& value);
	void SetRouterId(const string& value);
	void SetTradePwd(const string& value);
	void SetOptId(const string& value);
	void SetOptPwd(const string& value);
	void SetOptMode(const string& value);
};

class RspSubscriptTrade : public UAPIGeneralMethods
{
public:
	RspSubscriptTrade();
	~RspSubscriptTrade();
};

class ReqSubscriptStkMarket : public UAPIGeneralMethods
{
public:
	void SetSubFlag(const string& value);
	void SetBusinessType(const string& value);
	void SetExchId(int mark, const string& value);
	void SetStkId(int mark, const string& value);
};

class RspSubscriptStkMarket : public UAPIGeneralMethods
{
public:
	RspSubscriptStkMarket();
	~RspSubscriptStkMarket();
};

class DataPackage : public UAPIGeneralMethods
{
public:
	DataPackage();
	~DataPackage();
};

//期货终端信息上报
class ReqReportTerminalInfo : public UAPIGeneralMethods
{
public:
	void SetAcctId(const string& value);
	void SetTradePwd(const string& value);
	void SetAppType(const string& value);
	void SetAppId(const string& value);
	void SetRelayAppID(const string& value);
	void SetF_TerminalOut(const string& value);
	void SetClientIIP(const string& value);
	void SetClientIPort(const string& value);
	void SetLoginTime(const string& value);
	void SetOperationMAC(const string& value);
	void SetF_Terminal(const string& value);
};

//期货终端信息上报
class RspReportTerminalInfo : public UAPIGeneralMethods
{
public:
	RspReportTerminalInfo();
	~RspReportTerminalInfo();
};

//上海固收询价行情订阅请求
class ReqSubscriptFixedIncomeQuotation : public UAPIGeneralMethods
{
public:
	void SetSubFlag(const string& value);
};

//上海固收询价行情订阅应答
class RspSubscriptFixedIncomeQuotation : public UAPIGeneralMethods
{
public:
	RspSubscriptFixedIncomeQuotation();
	~RspSubscriptFixedIncomeQuotation();
};

#endif