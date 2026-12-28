//---------------------------------------------------------------------
// 组包、解包的基类，
//
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef _UAPIGeneralMethods_H
#define _UAPIGeneralMethods_H

#include <map>
#include <string>
#include <vector>

#include "UAPIResultData.h"
using namespace std;

class UAPIGeneralMethods {
   public:
    UAPIGeneralMethods();
    ~UAPIGeneralMethods();

    // 设置功能号
    void setFunctionCode(const char* functioncode);

    /// <summary>
    /// 设置请求信息
    /// </summary>
    /// <param name="mark">域号</param>
    /// <param name="name">入参名称</param>
    /// <param name="value">入参值</param>
    void setRequestValue(int mark, const char* name, const string& value);

    /// <summary>
    /// 获取应答数据
    /// </summary>
    /// <param name="mark">域号</param>
    /// <param name="name">出参变量名称</param>
    /// <returns></returns>
    string getStringValue(int mark, const char* name);

    /// <summary>
    /// 获取int类型应答数据
    /// </summary>
    /// <param name="mark">域号</param>
    /// <param name="name">出参变量名称</param>
    /// <returns></returns>
    int getIntValue(int mark, const char* name);

    /// <summary>
    /// 获取double类型应答数据
    /// </summary>
    /// <param name="mark">域号</param>
    /// <param name="name">出参变量名称</param>
    /// <returns></returns>
    double getDoubleValue(int mark, const char* name);

    /// <summary>
    /// 获取long类型应答数据
    /// </summary>
    /// <param name="mark">域号</param>
    /// <param name="name">出参变量名称</param>
    /// <returns></returns>
    long getLongValue(int mark, const char* name);

    /// <summary>
    /// 获取bool类型应答数据
    /// </summary>
    bool getBoolValue(int mark, const char* name);

    /// <summary>
    /// 获取应答错误码
    /// </summary>
    /// <returns></returns>
    string getErrorCode();

    /// <summary>
    /// 获取应答错误信息
    /// </summary>
    /// <returns></returns>
    string getFailInfo();

    /// <summary>
    /// 获取应答英文错误信息
    /// </summary>
    /// <returns></returns>
    string getEnglishFailInfo();

    /// <summary>
    /// 获取应答成功标志
    /// </summary>
    /// <returns></returns>
    int getSuccessFlag();

    /// <summary>
    /// 获取应答最后一条数据标志
    /// </summary>
    /// <returns></returns>
    bool getLastFlag();

    /// <summary>
    /// 获取消息流水号
    /// </summary>
    /// <returns></returns>
    int64_t getRequestId();

    /// <summary>
    /// 获取连接ID
    /// </summary>
    /// <returns></returns>
    string getSessionId();

    /// 初始化Rsponse
    void IntRsponse(const string& sessionId, int64_t requestId);

    /// 设置错误信息
    void SetErrorInfo(const string& failInfo, const string& englishFailInfo, const string& errorcode,
                      const string& sessionId, int64_t requestId);

    /// <summary>
    /// 清空请求map
    /// </summary>
    void CleartReqMessage();

    /// <summary>
    /// 清空接收缓存
    /// </summary>
    void ClearRsponseInfos();

    // 功能号
    string MsgType;
    // 请求信息
    map<int, map<string, string>> ReqMessage;
    // 应答数据
    ResultList Rsponse;
    // 解析后的应答数据
    vector<map<string, string>> RspMessage;
};
#endif
