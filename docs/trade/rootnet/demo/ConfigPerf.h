#ifndef _ConfigPerf_H
#define _ConfigPerf_H

#include "Struct.h"
#include "util.h"

#include <string>
#include <cstring>
#include <fstream>
#include <sstream>
#include<iostream>

using namespace std;

// 性能测试配置
class ConfigPerf
{
public:
    string configName;
    //是否开启性能日志
    int IsRecordPerformaceLog;
    //压力测试模式：1 - 脉冲测试，2 - 匀速测试
    int PressureTestMode;
    //1 - 同步交互，2 - 异步交互
    int syncflag;
    //压力测试并发线程数
    int ThreadCount;
    //压力测试每个线程发送的总委托数
    int NumOfEachThread;
    //匀速测试场景的sleep时间
    int iSleepTime;
    //脉冲测试单位时间（毫秒）
    int PressureTestTime;
    //脉冲测试每秒内每线程发送委托数
    int PressureTestCount;
    //设置发送时长（秒）
    int Duration;

    ConfigPerf();
    void Init(const string &configFileName);
    void LoadConfigInfo();
};

#endif