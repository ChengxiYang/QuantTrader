#include "MarketDataCallBack.h"
#include "UAPIClientApi.h"
#include "util.h"
#include "UAPIGenericStructure.h"

#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <iostream>

using namespace std;

void MarketDataCallBack::OnSubscriptStkMarket(RspSubscriptStkMarket &subQuotaReturn)
{
    printf("OnSubQuotaReturn\n");
    //printf("sessionId:%s,requestId:%lld\n", subQuotaReturn.getSessionId().c_str(), subQuotaReturn.getRequestId());
    if (subQuotaReturn.getSuccessFlag() == 0)
    {
        for (int i = 0; i < subQuotaReturn.Rsponse.m_results.size(); i++)
        {
            printf("----Serial Number[%d]:OnSubscriptStkMarket Successed,Rsponse:%s\n", i, subQuotaReturn.Rsponse.m_results[i].Data.c_str());
        }
 
        for (int i = 0; i < subQuotaReturn.RspMessage.size(); i++)
        {
            map<string, string> MapReturn = subQuotaReturn.RspMessage[i];
            for (map<string, string>::iterator it = MapReturn.begin(); it != MapReturn.end(); it++)
            {
                string key = it->first;
                printf("OnSubQuotaReturn Number[%d]:key=%s,value=%s\n", i, it->first.c_str(), subQuotaReturn.getStringValue(i, key.c_str()).c_str());
            }
        }

        if (subQuotaReturn.getLastFlag() == true)
        {
            printf("OnSubQuotaReturn Finished!\n");
        }
    }
    else
    {
        printf("OnSubQuotaReturn Failed:errorCode:%s,failInfo:%s,englishFailInfo:%s\n", subQuotaReturn.getErrorCode().c_str(), subQuotaReturn.getFailInfo().c_str(), subQuotaReturn.getEnglishFailInfo().c_str());
    }
}

void MarketDataCallBack::OnSubscriptFixedIncomeQuotation(RspSubscriptFixedIncomeQuotation& subscriptFixedIncomeQuotationReturn)
{
    printf("OnSubscriptFixedIncomeQuotation\n");
    //printf("sessionId:%s,requestId:%lld\n", subscriptFixedIncomeQuotationReturn.getSessionId().c_str(), subscriptFixedIncomeQuotationReturn.getRequestId());
    if (subscriptFixedIncomeQuotationReturn.getSuccessFlag() == 0)
    {
        for (int i = 0; i < subscriptFixedIncomeQuotationReturn.Rsponse.m_results.size(); i++)
        {
            printf("----Serial Number[%d]:OnSubscriptFixedIncomeQuotation Successed,Rsponse:%s\n", i, subscriptFixedIncomeQuotationReturn.Rsponse.m_results[i].Data.c_str());
        }

        for (int i = 0; i < subscriptFixedIncomeQuotationReturn.RspMessage.size(); i++)
        {
            map<string, string> MapReturn = subscriptFixedIncomeQuotationReturn.RspMessage[i];
            for (map<string, string>::iterator it = MapReturn.begin(); it != MapReturn.end(); it++)
            {
                string key = it->first;
                printf("OnSubscriptFixedIncomeQuotation Number[%d]:key=%s,value=%s\n", i, it->first.c_str(), subscriptFixedIncomeQuotationReturn.getStringValue(i, key.c_str()).c_str());
            }
        }

        if (subscriptFixedIncomeQuotationReturn.getLastFlag() == true)
        {
            printf("OnSubscriptFixedIncomeQuotation Finished!\n");
        }
    }
    else
    {
        printf("OnSubscriptFixedIncomeQuotation Failed:errorCode:%s,failInfo:%s,englishFailInfo:%s\n", subscriptFixedIncomeQuotationReturn.getErrorCode().c_str(), subscriptFixedIncomeQuotationReturn.getFailInfo().c_str(), subscriptFixedIncomeQuotationReturn.getEnglishFailInfo().c_str());
    }
}
