//---------------------------------------------------------------------
// UAPI_C++支持功能号的枚举
// 
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef _ENUMINFO_H
#define _ENUMINFO_H

#include <cstdio>
#include <string>
using namespace std;

namespace RootNet
{
class MessageType
{
public:
    // 系统连接服务
    static const string MSG_TYPE_SYS_CONNECT;

public:
    // 加密
    static const string MSG_TYPE_ENCRYPT;

public:
    /// 账户登录
    static const string MSG_TYPE_ACCT_LOGIN;

public:
    // 柜员登录
    static const string MSG_TYPE_USER_LOGIN;

public:
    // 行情订阅
    static const string MSG_TYPE_SUB_QUOTE_RESP;

public:
    // 成交订阅
    static const string MSG_TYPE_SUB_TRADE_RESP;

public:
    // 行情订阅应答
    static const string MSG_TYPE_SUB_QUOTE_RETURN;

public:
    // 成交订阅应答
    static const string MSG_TYPE_SUB_TRADE_RETURN;

public:
    // 网络故障
    static const string MSG_TYPE_NET_DISCONNECT;

public:
    //交易日发生变化
    static const string MSG_TYPE_NET_TRADEDATE;

public:
    // 心跳
    static const string MSG_TYPE_HEART_BEAT;

public:
    // 期货终端采集
    static const string MSG_TYPE_TERMINALINFO;

public:
    // 上海固收询价行情订阅请求
    static const string MSG_TYPE_SUB_FIXED_QUOTA_REQ;

public:
    // 上海固收询价行情订阅应答
    static const string MSG_TYPE_SUB_FIXED_QUOTA_RETURN;


public:
    MessageType()
    {
    }

public:
    MessageType(string value)
    {
        this->Value = value;
    }

public:
    string Value;

};

//////////////////////////////////////////////////////////////////////////////////////////////////
// 以下为RNAPI特殊定制化接口，非UAPI_C++常规对外公开接口，非RNAPI特殊定制化用户不要调用

/// 委托类型、回购方向、买卖方向
class OrderType
{

public:
    static const string Buy;

public:
    static const string Sell;

public:
    static const string YB;

public:
    static const string YS;

public:
    static const string XB;

public:
    static const string XS;

public:
    static const string VB;

public:
    static const string VS;

public:
    static const string WB;

public:
    static const string WS;

public:
    static const string KB;

public:
    static const string KS;

public:
    OrderType()
    {
    }

public:
    OrderType(string value)
    {
        this->Value = value;
    }

public:
    string Value;
};

/// 期货买卖
enum BSFlag
{
    BSFlagNotSet = -1,

    Buy = (int)'B',

    Sell = (int)'S'
};

/// 开平仓
class OffSetFlag
{
public:
    static const string OPEN;

public:
    static const string CLOSE;

public:
    static const string FCLOSE;

public:
    static const string CLOSETD;

public:
    static const string CLOSEYD;

public:
    static const string AUTO;

public:
    OffSetFlag()
    {
    }

public:
    OffSetFlag(string value)
    {
        this->Value = value;
    }

public:
    string Value;
};

/// 投保标记
class HedgeFlag
{
public:
    static const string HEDGE;

public:
    static const string SPEC;

public:
    static const string ARB;

public:
    static const string COV;

public:
    HedgeFlag()
    {
    }

public:
    HedgeFlag(string value)
    {
        this->Value = value;
    }

public:
    string Value;
};

/// 备兑标志
enum CoveredFlag
{
    CoveredFlagNotSet = -1,

    /// 非备兑
    UnCovered = 0,

    /// 备兑
    Covered
};

/// 币种
class CurrencyID
{

public:
    static const string RMB;

public:
    static const string USD;

public:
    static const string HKD;

public:
    static const string CHF;

public:
    static const string BBZ;

public:
    CurrencyID()
    {
    }

public:
    CurrencyID(string value)
    {
        this->Value = value;
    }

public:
    string Value;
};

class OrderPriceType
{
public:
    static const string ANY;

public:
    static const string LIMIT;

public:
    OrderPriceType()
    {
    }

public:
    OrderPriceType(string value)
    {
        this->Value = value;
    }

public:
    string Value;
};

/// 交易业务类型
class BusinessMark
{
public:
    static const string OTO;

public:
    static const string OTU;

public:
    static const string OTE;

public:
    static const string ORD;

public:
    BusinessMark()
    {
    }

public:
    BusinessMark(string value)
    {
        this->Value = value;
    }

public:
    string Value;
};

/// 市场
enum ExchID
{
    ExchIDNotSet = -1,

    SH_STOCK = 0, //0

    SH_HONGKONG_STOCK = 5, //5

    SZ_STOCK = 1, //1

    SZ_HONGKONG_STOCK = 4, //4

    SH_OPTION = (int)'X', //X

    SZ_OPTION = (int)'Y', //Y

    CFFEX = (int)'F', //F

    SHFE = (int)'S', //S

    DCE = (int)'D', //D

    CZCE = (int)'Z', //Z

    SHIEE = (int)'N' //N
};

/// 订阅
enum SubType
{
    SubTypeNotSet = -1,

    Subscribe = 0,

    UnSubscribe
};

/// 撤单标志
enum WithdrawFlag
{
    WithdrawFlagNotSet = -1,

    N = 0,

    Y
};
//////////////////////////////////////////////////////////////////////////////////////////////////

} // namespace RootNet

#endif