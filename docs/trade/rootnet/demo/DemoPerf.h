#ifndef _DEMO_PERF_H
#define _DEMO_PERF_H

#include "UAPIClientApi.h"
#include "UAPITrade.h"
#include "UAPIMarketData.h"
#include "UAPIStruct.h"
#include "UAPIGenericStructure.h"

#include "Config.h"
#include "ConfigPerf.h"
#include "UtilTime.hpp"

#include <thread>
#include <vector>
#include <ctime>
#include <string>
#include <iostream>

#ifdef WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif


class DemoPerf
{
public:
    void Run();
    Config config;  //配置文件
    ConfigPerf configPerf;  //性能测试配置
};

#endif