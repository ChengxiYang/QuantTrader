//---------------------------------------------------------------------
// 除行情订阅外，其余所有业务的
// 
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef UAPI_TRADE_H
#define UAPI_TRADE_H

#include "UAPIGenericStructure.h"
#include "UAPIGeneralMethods.h"
#include "UAPIPackHead.h"
#include "UAPIStruct.h"
#include "UAPIEnumInfo.h"
#include <vector>

using namespace std;
using namespace RootNet;

///交易接口回调处理
class UAPITradeSpi
{
public:
    /// <summary>
    /// 网络故障回调
    /// </summary>
    inline virtual void OnError(string errCode, string failInfo, string englishFailInfo) {}

    /// <summary>
    /// 成交订阅回调
    /// </summary>
    /// <param name="subTradeReturn">成交订阅应答对象</param>
    inline virtual void OnSubscriptTrade(RspSubscriptTrade& subTradeReturn) {}

    /// <summary>
    /// 通用接口异步回调
    /// </summary>
    /// <param name="DataPackageReturn">通用接口应答对象</param>
    inline virtual void OnExchangeMessage(DataPackage& DataPackageReturn) {}

    //////////////////////////////////////////////////////////////////////////////////////////////////
    // 以下为RNAPI特殊定制化接口，非UAPI_C++常规对外公开接口，非RNAPI特殊定制化用户不要调用
public:
    /// <summary>
    /// 网络故障回调
    /// </summary>
    inline virtual void OnError() {}

    /// <summary>
    /// 网络恢复回调
    /// </summary>
    inline virtual void OnReconnected() {}

    ///资金账户查询回调
    inline virtual void OnQueryAcctInfo(const MsgAccountInfo& accountInfo, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///期货资金账户查询回调
    inline virtual void OnQueryFutAcctInfo(const MsgFutAccountInfo& futAccountInfo, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///持仓查询回调
    inline virtual void OnQueryPosition(const MsgPositionInfo& positionInfo, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///报单查询回调
    inline virtual void OnQueryOrder(const MsgOrderInfo& orderInfo, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///成交查询回调
    inline virtual void OnQueryTrade(const MsgKnockInfo& knockInfo, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///报单回调
    inline virtual void OnOrderNew(const MsgOrderNew& newOrderMsg, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///撤单回调
    inline virtual void OnOrderCancel(const MsgOrderCancel& cancelOrderMsg, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///成交订阅回调
    inline virtual void OnTradeEvent(const MsgSubTradeReturn& subTradeReturn, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///双边报单回调
    inline virtual void OnQuotaOrderNew(const MsgQuotaOrderNew& newOrderMsg1, const MsgQuotaOrderNew& newOrderMsg2, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    //双边撤单回调
    inline virtual void OnQuotaOrderCancel(const MsgQuotaOrderCancel& cancelOrderMsg1, const MsgQuotaOrderCancel& cancelOrderMsg2, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///批量报单回调
    inline virtual void OnOrderListNew(const MsgBatchOrderInfo& batchOrderInfo, const vector<MsgOrderNew>& newOrderMsgList, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///批量撤单回调
    inline virtual void OnOrderListCancel(const MsgBatchCancelInfo& batchCancelInfo, const vector<MsgOrderCancel>& newCancelMsgList, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///可买数量查询回调
    inline virtual void OnQueryBuyQtyForSelf(const MsgBuyQty& buyQty, const PackHead& msgHead, const RespondInfo& msgRespond) {}

    ///可卖数量查询回调
    inline virtual void OnQuerySellQtyForSelf(const MsgSellQty& sellQty, const PackHead& msgHead, const RespondInfo& msgRespond) {}
    //////////////////////////////////////////////////////////////////////////////////////////////////
};

#endif
