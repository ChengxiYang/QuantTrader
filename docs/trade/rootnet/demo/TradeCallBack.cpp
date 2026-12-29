#include "TradeCallBack.h"
#include "util.h"

#include "UAPIClientApi.h"
#include "UAPIGenericStructure.h"

#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <iostream>

using namespace std;

void TradeCallBack::OnError()
{
    printf("Connect Failed，wait......\n");
}
void TradeCallBack::OnReconnected()
{
    printf("ReConnecd Successed!\n");
}

void TradeCallBack::OnSubscriptTrade(RspSubscriptTrade &subTradeReturn)
{
    printf("OnSubscriptTrade\n");
    //printf("sessionId:%s,requestId:%lld\n", subTradeReturn.getSessionId().c_str(), subTradeReturn.getRequestId());
    if (subTradeReturn.getSuccessFlag() == 0)
    {
        for (int i = 0; i < subTradeReturn.Rsponse.m_results.size(); i++)
        {
            printf("----Serial Number[%d]:OnSubscriptTrade Successed,Rsponse:%s\n", i, subTradeReturn.Rsponse.m_results[i].Data.c_str());
        }

        for (int i = 0; i < subTradeReturn.RspMessage.size(); i++)
        {
            map<string, string> MapReturn = subTradeReturn.RspMessage[i];
            for (map<string, string>::iterator it = MapReturn.begin(); it != MapReturn.end(); it++)
            {
                string key = it->first;
                printf("OnSubscriptTrade Number[%d]:key:%s,value:%s\n", i, key.c_str(), subTradeReturn.getStringValue(i, key.c_str()).c_str());
            }
        }

        if (subTradeReturn.getLastFlag() == true)
        {
            printf("OnSubscriptTrade Finished!\n");
        }
    }
    else
    {
        printf("OnSubscriptTrade Failed:errorCode:%s,failInfo:%s,englishFailInfo:%s\n", subTradeReturn.getErrorCode().c_str(), subTradeReturn.getFailInfo().c_str(), subTradeReturn.getEnglishFailInfo().c_str());
    }
}

void TradeCallBack::OnExchangeMessage(DataPackage &DataPackageReturn)
{
    //printf("OnExchangeMessage\n");
    ////printf("sessionId:%s,requestId:%lld\n", DataPackageReturn.getSessionId().c_str(), DataPackageReturn.getRequestId());
    //for (int i = 0; i < DataPackageReturn.RspMessage.size(); i++)
    //{
    //    for (int i = 0; i < DataPackageReturn.Rsponse.m_results.size(); i++)
    //    {
    //        printf("----Serial Number[%d]:OnExchangeMessage Successed,Rsponse:%s\n", i, DataPackageReturn.Rsponse.m_results[i].Data.c_str());
    //    }
    //    for (int i = 0; i < DataPackageReturn.RspMessage.size(); i++)
    //    {
    //        map<string, string> MapReturn = DataPackageReturn.RspMessage[i];
    //        for (map<string, string>::iterator it = MapReturn.begin(); it != MapReturn.end(); it++)
    //        {
    //            string key = it->first;
    //            printf("OnExchangeMessage Number[%d]:key:%s,value:%s\n", i, key.c_str(), DataPackageReturn.getStringValue(i, key.c_str()).c_str());
    //        }
    //    }
    //}
}