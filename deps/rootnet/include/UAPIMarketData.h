//---------------------------------------------------------------------
// 行情订阅异步应答
// 
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef UAPI_MARKET_DATA_H
#define UAPI_MARKET_DATA_H

#include "UAPIGenericStructure.h"
#include "UAPIGeneralMethods.h"
#include "UAPIPackHead.h"
#include "UAPIStruct.h"

///行情接口回调处理
class UAPIMarketDataSpi
{
public:
	/// <summary>
	/// 行情订阅回调
	/// </summary>
	/// <param name="subQuotaReturn">行情订阅应答对象</param>
	inline virtual void OnSubscriptStkMarket(RspSubscriptStkMarket &subQuotaReturn) {}

	/// <summary>
	/// 上海固收询价行情订阅回调
	/// </summary>
	/// <param name="subFixedIncomeQuotationReturn">上海固收询价行情订阅应答对象</param>
	inline virtual void OnSubscriptFixedIncomeQuotation(RspSubscriptFixedIncomeQuotation& subscriptFixedIncomeQuotationReturn) {}

//////////////////////////////////////////////////////////////////////////////////////////////////
// 以下为RNAPI特殊定制化接口，非UAPI_C++常规对外公开接口，非RNAPI特殊定制化用户不要调用
	///证券信息查询回调
	inline virtual void OnQueryStkInfo(const MsgStkInfo &stkInfo, const PackHead &msgHead, const RespondInfo &msgRespond) {}

	///行情订阅回调
	inline virtual void OnSubQuotaReturn(const MsgSubQuotaReturn &subQuotaReturn, const PackHead &msgHead, const RespondInfo &msgRespond) {}
//////////////////////////////////////////////////////////////////////////////////////////////////
};

#endif
