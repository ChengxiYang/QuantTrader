//---------------------------------------------------------------------
// 应答数据完整结构
//
// Version：UAPI_26.4.0.0
//---------------------------------------------------------------------

#ifndef _UAPIResultData_H
#define _UAPIResultData_H

#include <string>
#include <vector>

#include "UAPIPackHead.h"
#include "UAPIRespondInfo.h"
using namespace std;

class UAPIResult {
   public:
    UAPIPackHead Header;
    UAPIRespondInfo Respond;
    string Data;
    UAPIResult() {}
    UAPIResult(const UAPIResult& other) {
        this->Header = other.Header;
        this->Respond = other.Respond;
        this->Data = other.Data;
    }
    UAPIResult& operator=(const UAPIResult& other) {
        this->Header = other.Header;
        this->Respond = other.Respond;
        this->Data = other.Data;
        return *this;
    }
    ~UAPIResult() {}
};

class ResultList {
   public:
    vector<UAPIResult> m_results;
};

class Result {
   public:
    PackHead Header;
    RespondInfo Respond;
    int flag;
    string Data;
    string HeaderStr;
    Result() {}
    Result(const Result& other) {
        this->Header = other.Header;
        this->Respond = other.Respond;
        this->flag = other.flag;
        this->Data = other.Data;
        this->HeaderStr = other.HeaderStr;
    }
    Result& operator=(const Result& other) {
        this->Header = other.Header;
        this->Respond = other.Respond;
        this->flag = other.flag;
        this->Data = other.Data;
        this->HeaderStr = other.HeaderStr;
        return *this;
    }
    ~Result() {}
};

#endif
