#include"ConfigPerf.h"

#include <string>
#include <fstream>
#include <sstream>

ConfigPerf::ConfigPerf()
{}

void ConfigPerf::Init(const string& configFileName)
{
    configName = configFileName;
}

void ConfigPerf::LoadConfigInfo()
{   
    cout << "\nConfigPerfFileName=" << configName << endl;
    string strData;
    string strConfigPerf;
    string SetKey;
    string Setbuffer;
    ifstream getconfigperf(configName);
    while (getline(getconfigperf, strConfigPerf))
    {
        //去除空格和空行
        strData = trim_formate(strConfigPerf, "/r/n");
        //首字符是# 则跳过该条处理。
        if (strData.at(0) == '#')
        {
            continue;
        }
        SetKey = "";
        Setbuffer = "";
        stringstream ss(strData);
        getline(ss, SetKey, '=');
        getline(ss, Setbuffer, '\r');

        if (SetKey == "IsRecordPerformaceLog")
        {
            IsRecordPerformaceLog = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "IsRecordPerformaceLog:" << IsRecordPerformaceLog << endl;
        }
        else if (SetKey == "PressureTestMode")
        {
            PressureTestMode = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "PressureTestMode:" << PressureTestMode << endl;
        }
        else if (SetKey == "syncflag")
        {
            syncflag = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "syncflag:" << syncflag << endl;
        }
        else if (SetKey == "ThreadCount")
        {
            ThreadCount = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "ThreadCount:" << ThreadCount << endl;
        }
        else if (SetKey == "NumOfEachThread")
        {
            NumOfEachThread = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "NumOfEachThread:" << NumOfEachThread << endl;
        }
        if (SetKey == "iSleepTime")
        {
            iSleepTime = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "iSleepTime:" << iSleepTime << endl;
        }
        else if (SetKey == "PressureTestCount")
        {
            PressureTestCount = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "PressureTestCount:" << PressureTestCount << endl;
        }
        else if (SetKey == "PressureTestTime")
        {
            PressureTestTime = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "PressureTestTime:" << PressureTestTime << endl;
        }
        else if (SetKey == "Duration")
        {
            Duration = atoi(GetSplit2(Setbuffer, ",", 1).c_str());
            cout << "Duration:" << Duration << "\n" << endl;
        }
    }
}