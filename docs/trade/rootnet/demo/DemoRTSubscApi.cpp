#include"DemoRTSubscApi.h"

#ifdef WIN32
#include"windows.h"
#include<conio.h>
#include <fstream>
#endif

extern UAPIClientApi api;

using namespace std;

#ifdef WIN32
RTSubscAPIHandle handle;
CRITICAL_SECTION csAPI; // 用于线程安全的临界区，所有事件处理都要进入临界区

void __stdcall SimpleOnMessage(void*)
{
    // 进入临界区
    EnterCriticalSection(&csAPI);
    // 获取第一条未读消息
    int temp = RTSubscAPIGetFirstMessage(handle);
    if (temp != 0)
    {
        printf(">>>>>>>>>>>>>>>>>>>>>>>>>>GetFirstMessage failed\n");
    }
    else
    {
        printf(">>>>>>>>>>>>>>>>>>>>>>>>>>GetFirstMessage success\n");
    }
    // 获取域数目
    int recordCount = RTSubscAPIGetRecord(handle);
    printf("RTSubscAPIGetRecord:%d\n", recordCount);
    for (short i = 1; i <= recordCount; ++i)
    {
        // 获取acctId
        int acctIdLen = RTSubscAPIGetValue(handle, i, "acctId", NULL) + 1;
        char* acctId = (char*)malloc(acctIdLen);
        if (acctId == NULL)
        {
            printf("malloc for acctId failed\n");
        }
        if (RTSubscAPIGetValue(handle, i, "acctId", acctId) != 0)
        {
            printf("GetValue of AcctId failed.\n");
        }
        else
        {
            printf("acctId:%s,", acctId);
        }
  
        // 获取stdId
        int stkIdLen = RTSubscAPIGetValue(handle, i, "stkId", NULL) + 1;
        char* stkId = (char*)malloc(stkIdLen);
        if (stkId == NULL)
        {
            printf("malloc for stkId failed\n");
        }
        if (RTSubscAPIGetValue(handle, i, "stkId", stkId) != 0)
        {
            printf("GetValue of stkId failed.\n");
        }
        else
        {
            printf("stkId:%s,", stkId);
        }

        //获取contractNum
        int contractNumLen = RTSubscAPIGetValue(handle, i, "contractNum", NULL) + 1;
        char* contractNum = (char*)malloc(contractNumLen);
        if (contractNum == NULL)
        {
            printf("malloc for contractNum failed\n");
        }
        if (RTSubscAPIGetValue(handle, i, "contractNum", contractNum) != 0)
        {
            printf("GetValue of contractNum failed.\n");
        }
        else
        {
            printf("contractNum:%s,", contractNum);
        }

        //获取knockCode
        int knockCodeLen = RTSubscAPIGetValue(handle, i, "knockCode", NULL) + 1;
        char* knockCode = (char*)malloc(knockCodeLen);
        if (knockCode == NULL)
        {
            printf("malloc for knockCode failed\n");
        }
        if (RTSubscAPIGetValue(handle, i, "knockCode", knockCode) != 0)
        {
            printf("GetValue of knockCode failed.\n");
        }
        else
        {
            printf("knockCode:%s,", knockCode);
        }
        
        //获取orderType
        int orderTypeLen = RTSubscAPIGetValue(handle, i, "orderType", NULL) + 1;
        char* orderType = (char*)malloc(orderTypeLen);
        if (orderType == NULL)
        {
            printf("malloc for orderType failed\n");
        }
        if (RTSubscAPIGetValue(handle, i, "orderType", orderType) != 0)
        {
            printf("GetValue of orderType failed.\n");
        }
        else
        {
            printf("orderType:%s,", orderType);
        }

        //获取tradingResultType
        int tradingResultTypeLen = RTSubscAPIGetValue(handle, i, "tradingResultType", NULL) + 1;
        char* tradingResultType = (char*)malloc(tradingResultTypeLen);
        if (tradingResultType == NULL)
        {
            printf("malloc for tradingResultType failed\n");
        }
        if (RTSubscAPIGetValue(handle, i, "tradingResultType", tradingResultType) != 0)
        {
            printf("GetValue of tradingResultType failed.\n");
        }
        else
        {
            printf("tradingResultType:%s,", tradingResultType);
        }

        //获取knockQty
        int knockQtyLen = RTSubscAPIGetValue(handle, i, "knockQty", NULL) + 1;
        char* knockQty = (char*)malloc(knockQtyLen);
        if (knockQty == NULL)
        {
            printf("malloc for knockQty failed\n");
        }
        if (RTSubscAPIGetValue(handle, i, "knockQty", knockQty) != 0)
        {
            printf("GetValue of knockQty failed.\n");
        }
        else
        {
            printf("knockQty:%s", knockQty);
        }

        int knockPriceLen = RTSubscAPIGetRebuildValue(handle, i, "knockPrice", NULL) + 1;
        char* knockPrice = (char*)malloc(knockPriceLen);
        if (knockPrice == NULL)
        {
            printf("malloc for knockPrice failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "knockPrice", knockPrice) != 0)
        {
            printf("GetValue of knockPrice failed.\n");
        }
        else
        {
            printf("knockPrice:%s", knockPrice);
        }

        int orderPriceLen = RTSubscAPIGetRebuildValue(handle, i, "orderPrice", NULL) + 1;
        char* orderPrice = (char*)malloc(orderPriceLen);
        if (orderPrice == NULL)
        {
            printf("malloc for orderPrice failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "orderPrice", orderPrice) != 0)
        {
            printf("GetValue of orderPrice failed.\n");
        }
        else
        {
            printf("orderPrice:%s\n", orderPrice);
        }

        free(acctId);
        free(stkId);
        free(contractNum);
        free(knockCode);
        free(orderType);
        free(tradingResultType);
        free(knockQty);
        free(knockPrice);
        free(orderPrice);
    }

    LeaveCriticalSection(&csAPI);
}

void __stdcall SimpleOnRebuildMessage(void*)
{
    EnterCriticalSection(&csAPI);
    // 获取第一条未读消息
    int temp = RTSubscAPIGetRebuildFirstMessage(handle);
    if (temp != 0)
    {
        printf(">>>>>>>>>>>>>>>>>>>>>>>>>>GetRebuildFirstMessage failed\n");
    }
    else
    {
        printf(">>>>>>>>>>>>>>>>>>>>>>>>>>GetRebuildFirstMessage success\n");
    }
    // 获取域数目
    int recordCount = RTSubscAPIGetRebuildRecord(handle);
    printf("RTSubscAPIGetRebuildRecord:%d\n", recordCount);
    for (short i = 1; i <= recordCount; ++i)
    {
        // 获取acctId
        int acctIdLen = RTSubscAPIGetRebuildValue(handle, i, "acctid", NULL) + 1;
        char* acctId = (char*)malloc(acctIdLen);
        if (acctId == NULL)
        {
            printf("malloc for acctId failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "acctid", acctId) != 0)
        {
            printf("GetValue of AcctId failed.\n");
        }
        else
        {
            printf("acctId:%s,", acctId);
        }

        // 获取stdId
        int stkIdLen = RTSubscAPIGetRebuildValue(handle, i, "stkid", NULL) + 1;
        char* stkId = (char*)malloc(stkIdLen);
        if (stkId == NULL)
        {
            printf("malloc for stkId failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "stkid", stkId) != 0)
        {
            printf("GetValue of stkId failed.\n");
        }
        else
        {
            printf("stkId:%s,", stkId);
        }

        //获取contractNum
        int contractNumLen = RTSubscAPIGetRebuildValue(handle, i, "contractnum", NULL) + 1;
        char* contractNum = (char*)malloc(contractNumLen);
        if (contractNum == NULL)
        {
            printf("malloc for contractNum failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "contractnum", contractNum) != 0)
        {
            printf("GetValue of contractNum failed.\n");
        }
        else
        {
            printf("contractNum:%s,", contractNum);
        }

        //获取knockCode
        int knockCodeLen = RTSubscAPIGetRebuildValue(handle, i, "knockcode", NULL) + 1;
        char* knockCode = (char*)malloc(knockCodeLen);
        if (knockCode == NULL)
        {
            printf("malloc for knockCode failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "knockcode", knockCode) != 0)
        {
            printf("GetValue of knockCode failed.\n");
        }
        else
        {
            printf("knockCode:%s,", knockCode);
        }

        //获取orderType
        int orderTypeLen = RTSubscAPIGetRebuildValue(handle, i, "ordertype", NULL) + 1;
        char* orderType = (char*)malloc(orderTypeLen);
        if (orderType == NULL)
        {
            printf("malloc for orderType failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "ordertype", orderType) != 0)
        {
            printf("GetValue of orderType failed.\n");
        }
        else
        {
            printf("orderType:%s,", orderType);
        }

        //获取tradingResultType
        int tradingResultTypeLen = RTSubscAPIGetRebuildValue(handle, i, "tradingresulttype", NULL) + 1;
        char* tradingResultType = (char*)malloc(tradingResultTypeLen);
        if (tradingResultType == NULL)
        {
            printf("malloc for tradingResultType failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "tradingresulttype", tradingResultType) != 0)
        {
            printf("GetValue of tradingResultType failed.\n");
        }
        else
        {
            printf("tradingResultType:%s,", tradingResultType);
        }

        //获取knockQty
        int knockQtyLen = RTSubscAPIGetRebuildValue(handle, i, "knockqty", NULL) + 1;
        char* knockQty = (char*)malloc(knockQtyLen);
        if (knockQty == NULL)
        {
            printf("malloc for knockQty failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "knockqty", knockQty) != 0)
        {
            printf("GetValue of knockQty failed.\n");
        }
        else
        {
            printf("knockQty:%s", knockQty);
        }


        int knockPriceLen = RTSubscAPIGetRebuildValue(handle, i, "knockPrice", NULL) + 1;
        char* knockPrice = (char*)malloc(knockPriceLen);
        if (knockPrice == NULL)
        {
            printf("malloc for knockPrice failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "knockPrice", knockPrice) != 0)
        {
            printf("GetValue of knockPrice failed.\n");
        }
        else
        {
            printf("knockPrice:%s", knockPrice);
        }

        int orderPriceLen = RTSubscAPIGetRebuildValue(handle, i, "orderPrice", NULL) + 1;
        char* orderPrice = (char*)malloc(orderPriceLen);
        if (orderPrice == NULL)
        {
            printf("malloc for orderPrice failed\n");
        }
        if (RTSubscAPIGetRebuildValue(handle, i, "orderPrice", orderPrice) != 0)
        {
            printf("GetValue of orderPrice failed.\n");
        }
        else
        {
            printf("orderPrice:%s\n", orderPrice);
        }

        free(acctId);
        free(stkId);
        free(contractNum);
        free(knockCode);
        free(orderType);
        free(tradingResultType);
        free(knockQty);
        free(knockPrice);
        free(orderPrice);
    }
    LeaveCriticalSection(&csAPI);
}
#endif


void DemoRTSubscApi::Run()
{
    this->config.Init("config.conf");

    this->config.RTSub_optId = "";
    this->config.RTSub_optPwd = "";
    this->config.RTSub_optMode = "";
    this->config.RTSub__listAcctInfos.clear();
    this->config.getClientNumber();
    this->config.getRTSubInfo();

#ifdef WIN32
    // 初始化临界区
    InitializeCriticalSection(&csAPI);
	if (!RTSubscAPIInitialize())
	{
		printf("failed to initialize DLL library.\n");
        return;
	}   
    else
    {
        printf("successful to initialize DLL library.\n");
    }

    handle = RTSubscAPICreate(this->config.serverIP, this->config.serverPort, this->config.clientNumber);
    printf("RTSubscAPICreate:serverIP:%s,serverPort:%d\n", this->config.serverIP.c_str(), this->config.serverPort);
    if (handle != NULL)
    {
        printf("RTSubscAPICreate successful\n");
    }
    else
    {
        printf("RTSubscAPICreate fail\n");
        return;
    }
    int ret = RTSubscAPISetOptInfo(handle, this->config.RTSub_optId.c_str(), this->config.RTSub_optPwd.c_str(), this->config.RTSub_optMode.c_str());
    printf("RTSubscAPISetOptInfo:optId:%s,optpwd:%s,optmodel:%s\n", this->config.RTSub_optId.c_str(), this->config.RTSub_optPwd.c_str(), this->config.RTSub_optMode.c_str());
    if (ret != 0)
    {
        printf("RTSubscAPISetOptInfo fail\n");
        return;
    }
    else
    {
        printf("RTSubscAPISetOptInfo success\n");
    }
    for (int i = 0; i < this->config.RTSub__listAcctInfos.size(); i++)
    {
        ret = RTSubscAPIAddSubscribeAcct(handle, this->config.RTSub__listAcctInfos[i].acctId.c_str(), this->config.RTSub__listAcctInfos[i].tradepwd.c_str(), this->config.RTSub__listAcctInfos[i].subType.c_str(), this->config.RTSub__listAcctInfos[i].clientId.c_str(), this->config.RTSub__listAcctInfos[i].sendsubId.c_str());
        printf("RTSubscAPIAddSubscribeAcct,acctid:%s,tradepwd:%s,subType:%s,clientId:%s,sendsubId:%s\n", this->config.RTSub__listAcctInfos[i].acctId.c_str(), this->config.RTSub__listAcctInfos[i].tradepwd.c_str(), this->config.RTSub__listAcctInfos[i].subType.c_str(), this->config.RTSub__listAcctInfos[i].clientId.c_str(), this->config.RTSub__listAcctInfos[i].sendsubId.c_str());
        if (ret != 0)
        {
            printf("AcctId:%s,RTSubscAPIAddSubscribeAcct fail\n", this->config.RTSub__listAcctInfos[i].acctId.c_str());
        }
        else 
        {
            printf("AcctId:%s, RTSubscAPIAddSubscribeAcct success\n", this->config.RTSub__listAcctInfos[i].acctId.c_str());
        }
    }

    RTSubscAPISetMessageHandler(handle, SimpleOnMessage, NULL);
    RTSubscAPISetRebuildMessageHandler(handle, SimpleOnRebuildMessage, NULL);

    ret = RTSubscAPIRebuild(handle);
    //ret = RTSubscAPISubscribe(handle);
    if (ret == 0)
    {
        printf("RTSubscAPIRebuild Success!\n");
    }
    else
    {
        printf("RTSubscAPIRebuild Failed!\n");
    }

    for (int i = 0; i < this->config.RTSub__listAcctInfos.size(); i++)
    {
        int SubscStatusLen = RTSubscAPIGetAccountSubscStatusHandler(handle, this->config.RTSub__listAcctInfos[i].acctId.c_str(), NULL) + 1;
        char* cSubscStatus = (char*)malloc(SubscStatusLen);
        if (cSubscStatus == NULL)
        {
            printf("malloc for cSubscStatus failed\n");
        }
        if(RTSubscAPIGetAccountSubscStatusHandler(handle, this->config.RTSub__listAcctInfos[i].acctId.c_str(), cSubscStatus) == 0)
        {
            printf("GetValue of RTSubscAPIGetAccountSubscStatus failed.\n");
        }
        else
        {
            printf("RTSubscAPIGetAccountSubscStatus:%s\n", cSubscStatus);
        }
    }

    int iAscii = -1;
    while (1)
    {
        char put;
        cin >> put;
        if (put == 'Q' || put == 'q')
        {
            int unsubRet = RTSubscAPIUnsubscribe(handle);
            if (unsubRet == 0) 
            {
                printf("RTSubscAPIUnsubscribe success\n");
                break;
            }
            else
            {
                printf("RTSubscAPIUnsubscribe fail\n");
            }
        }
        else
        {
            continue;
        }
        Sleep(100);
    }
    RTSubscAPIDispose(handle);
    handle = 0;
    // 离开临界区并删除它
    LeaveCriticalSection(&csAPI);
    DeleteCriticalSection(&csAPI);
#endif
}