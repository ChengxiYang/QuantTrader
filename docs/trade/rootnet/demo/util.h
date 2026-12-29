#include <stdio.h>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <signal.h>
#include <map>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include <fstream>
#include <chrono>
#include <thread>
#include <vector>
#include <string>
#include <cstring>

using namespace std;

/// 获取 map 属性值
//string getMapValue(map<string, string> orderMap, const string &key, const string &defaultValue);

/// 字符分割
string GetSplit2(const std::string &value, const char* separator, int iNo);

///去除某个字符
string  trim_formate(string &str, const char* delstr);
