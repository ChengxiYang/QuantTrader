#ifndef _TRADECALLBACK_H
#define _TRADECALLBACK_H

#include "UAPITrade.h"
#include "UAPIMarketData.h"
#include "UAPIStruct.h"


class TradeCallBack : public UAPITradeSpi, public UAPIGeneralMethods
{
public:
    ///成交订阅回调
    void OnSubscriptTrade(RspSubscriptTrade &subTradeReturn);

    void OnExchangeMessage(DataPackage &DataPackageReturn);

    ///网络故障回调
    void OnError();

    ///网络恢复回调
    void OnReconnected();
};

#endif
