#include "DemoPerf.h"

using namespace std;

extern UAPIClientApi api;

void threadNewOrderInsert(void* p, void* p1, int threadNum)
{
	//资金账号登录
	Config* conf = (Config*)p1;
	conf->acctLoginReq.clear();
	conf->getacctLogin();

	for (vector<ReqAcctLoginField>::iterator it = conf->acctLoginReq.begin(); it != conf->acctLoginReq.end(); it++)
	{
		ReqAcctLogin query;
		query.SetAcctId(it->acctId);
		string pw = api.GetEncryptPwd(it->tradepwd);
		query.SetTradePwd(pw);
		query.SetTerminalInfo(it->terminalInfo);

		RspAcctLogin rsp;
		rsp = api.AcctLogin(query);
	}

	CUtilTime useTime;
	int64_t begin = useTime.elapsed_micro();
	int64_t end = useTime.elapsed_micro();;
	int sleeptime = 0;
	int subtraction = 0;
	bool syncflag = true;
	ConfigPerf* perf = (ConfigPerf*)p;
	if (perf->syncflag == 1)
	{
		syncflag = true;
	}
	else
	{
		syncflag = false;
	}

	DataPackage datapackage;
	datapackage.setRequestValue(1, "optId", conf->optLoginReq.OptId);
	string pw = api.GetEncryptPwd(conf->optLoginReq.OptPwd);
	datapackage.setRequestValue(1, "optPwd", pw);
	datapackage.setRequestValue(1, "optMode", conf->optLoginReq.OptMode);
	datapackage.setRequestValue(1, "acctId", conf->orderInsert.acctId);
	datapackage.setRequestValue(1, "exchId", conf->orderInsert.exchId);
	datapackage.setRequestValue(1, "stkId", conf->orderInsert.stkId);
	datapackage.setRequestValue(1, "orderType", conf->orderInsert.orderType);
	datapackage.setRequestValue(1, "orderPrice", conf->orderInsert.orderPrice);
	datapackage.setRequestValue(1, "orderQty", conf->orderInsert.orderQty);
	pw = api.GetEncryptPwd(conf->orderInsert.tradepwd);
	datapackage.setRequestValue(1, "tradePwd", pw);

	cout << "Create threadNewOrder success:" << threadNum << endl;

	if (perf->PressureTestMode == 1)
	{
		int StopCount = 1;
		//脉冲测试
		for (int i = 1; i <= perf->NumOfEachThread; i++)
		{
			if (StopCount == perf->PressureTestCount)
			{
				end = useTime.elapsed_micro();
				subtraction = end - begin;
				if (perf->PressureTestTime > subtraction)
				{
					sleeptime = perf->PressureTestTime - subtraction;
#ifdef WIN32
					std::this_thread::sleep_for(std::chrono::microseconds(sleeptime));
#else
					usleep(sleeptime);
#endif
				}
				StopCount = 1;
				begin = useTime.elapsed_micro();
			}
			datapackage.setFunctionCode("00100030");
			api.ExchangeMessage(datapackage, syncflag);
			datapackage.Rsponse.m_results.clear();
			StopCount++;
		}
	}
	else if (perf->PressureTestMode == 2)
	{
		//匀速测试
		for (int i = 1; i <= perf->NumOfEachThread; i++)
		{

			datapackage.setFunctionCode("00100030");
			api.ExchangeMessage(datapackage, syncflag);
			datapackage.Rsponse.m_results.clear();
#ifdef WIN32
			std::this_thread::sleep_for(std::chrono::microseconds(perf->iSleepTime));
#else
			usleep(perf->iSleepTime);
#endif	
		}
	}
	else if (perf->PressureTestMode == 3)
	{
		//无间隔压力测试
		for (int i = 1; i <= perf->NumOfEachThread; i++)
		{
			datapackage.setFunctionCode("00100030");
			api.ExchangeMessage(datapackage, syncflag);
			datapackage.Rsponse.m_results.clear();
		}
	}
	else if (perf->PressureTestMode == 4)
	{
		//按时常发送
		CUtilTime nowTime;
		while (true)
		{
			if (nowTime.elapsed_seconds() >= perf->Duration)
			{
				break;
			}
			datapackage.setFunctionCode("00100030");
			for (int i = 0; i < 1; i++)
			{
				api.ExchangeMessage(datapackage, syncflag);
				datapackage.Rsponse.m_results.clear();
			}

#ifdef WIN32
			std::this_thread::sleep_for(std::chrono::microseconds(1));
#else
			usleep(1);
#endif
		}
	}
	cout << "threadNewOrder finish:" << threadNum << endl;
}

void DemoPerf::Run()
{
	try
	{
		config.Init("config.conf");
		configPerf.Init("ConfigPerf.conf");

		configPerf.LoadConfigInfo();
		config.getOptLogin();
		config.getorderInsert();
		vector<thread> v;
		for (int n = 0; n < configPerf.ThreadCount; n++)
		{
			v.emplace_back(threadNewOrderInsert, &configPerf, &config, n);
		}

		for (auto& t : v) {
			t.join();
		}
	}
	catch (std::exception& e)
	{
		printf("!!!!exception:%s\n", e.what());
	}
}
