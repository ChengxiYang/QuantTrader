#ifndef _MARKETDATACALLBACK_H
#define _MARKETDATACALLBACK_H

#include "UAPITrade.h"
#include "UAPIMarketData.h"
#include "UAPIGenericStructure.h"
#include "UAPIStruct.h"

class MarketDataCallBack : public UAPIMarketDataSpi, public UAPIGeneralMethods
{
public:
    void OnSubscriptStkMarket(RspSubscriptStkMarket &subQuotaReturn);

    void OnSubscriptFixedIncomeQuotation(RspSubscriptFixedIncomeQuotation& subscriptFixedIncomeQuotationReturn);
};



#endif
