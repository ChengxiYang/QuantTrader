//---------------------------------------------------------------------
// 应答数据包头PackHead结构
//
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef _UAPI_PACKHEAD_H
#define _UAPI_PACKHEAD_H

#include <string>
using namespace std;

class UAPIPackHead {
   public:
    string sessionId;   // 连线ID
    string msgType;     // 业务功能号
    int64_t requestId;  // 请求ID
    string apiName;     // API来源
    string sync;

    UAPIPackHead() {}
    UAPIPackHead(const UAPIPackHead& other) {
        this->requestId = other.requestId;
        this->sessionId = other.sessionId;
        this->msgType = other.msgType;
        this->apiName = other.apiName;
        this->sync = other.sync;
    }
    UAPIPackHead& operator=(const UAPIPackHead& other) {
        this->requestId = other.requestId;
        this->sessionId = other.sessionId;
        this->msgType = other.msgType;
        this->apiName = other.apiName;
        this->sync = other.sync;
        return *this;
    }
    ~UAPIPackHead() {}
};

class PackHead {
   public:
    string sessionId;
    int msgType;
    int requestId;

    PackHead() {}
    PackHead(const PackHead& other) {
        this->requestId = other.requestId;
        this->sessionId = other.sessionId;
        this->msgType = other.msgType;
    }
    PackHead& operator=(const PackHead& other) {
        this->requestId = other.requestId;
        this->sessionId = other.sessionId;
        this->msgType = other.msgType;
        return *this;
    }
    ~PackHead() {}
};

#endif
