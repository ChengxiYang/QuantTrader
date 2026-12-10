#pragma once
#include <string>

#include "QtMarcos.h"
#include "QtTypes.h"

NS_QT_BEGIN

class WTSError {
   public:
    WTSError(QTErroCode ec = WEC_NONE, const char* errmsg = "")
        : m_errCode(ec), m_strMsg(errmsg ? errmsg : "") {}

    static WTSError create(QTErroCode ec, const char* errmsg) {
        return WTSError(ec, errmsg);
    }

    const char* getMessage() const { return m_strMsg.c_str(); }
    QTErroCode getErrorCode() const { return m_errCode; }

   protected:
    QTErroCode m_errCode;
    std::string m_strMsg;
};

NS_QT_END
