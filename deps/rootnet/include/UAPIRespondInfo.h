//---------------------------------------------------------------------
// 应答数据公共出参Respond结构
//
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef _UAPIRespondInfo_H
#define _UAPIRespondInfo_H

#include <string>
using namespace std;

class UAPIRespondInfo {
   public:
    string errorCode;        // 错误码
    string failInfo;         // 中文错误信息
    string englishFailInfo;  // 英文错误信息
    int successFlag;         // 成功标识
    bool lastFlag;           // 是否是最后数据标识

    UAPIRespondInfo() {}
    UAPIRespondInfo(const UAPIRespondInfo& other) {
        this->errorCode = other.errorCode;
        this->failInfo = other.failInfo;
        this->englishFailInfo = other.englishFailInfo;
        this->lastFlag = other.lastFlag;
        this->successFlag = other.successFlag;
    }
    UAPIRespondInfo& operator=(const UAPIRespondInfo& other) {
        this->errorCode = other.errorCode;
        this->failInfo = other.failInfo;
        this->englishFailInfo = other.englishFailInfo;
        this->lastFlag = other.lastFlag;
        this->successFlag = other.successFlag;
        return *this;
    }
    ~UAPIRespondInfo() {}
};

class RespondInfo {
   public:
    string errorCode;
    string errorMsg;
    bool lastFlag;
    int successFlag;
    RespondInfo() {}
    RespondInfo(const RespondInfo& other) {
        this->errorCode = other.errorCode;
        this->errorMsg = other.errorMsg;
        this->lastFlag = other.lastFlag;
        this->successFlag = other.successFlag;
    }
    RespondInfo& operator=(const RespondInfo& other) {
        this->errorCode = other.errorCode;
        this->errorMsg = other.errorMsg;
        this->lastFlag = other.lastFlag;
        this->successFlag = other.successFlag;
        return *this;
    }
    ~RespondInfo() {}
};

#endif