#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "QtMarcos.h"

NS_QT_BEGIN
class WTSSwitchItem {
   public:
    WTSSwitchItem() : _dt(0), _factor(1.0) {}

    static std::unique_ptr<WTSSwitchItem> create(const char* exchg, const char* product, const char* from,
                                                 const char* to, uint32_t dt) {
        auto pRet = std::make_unique<WTSSwitchItem>();
        pRet->_exchg = exchg;
        pRet->_product = product;
        pRet->_from = from;
        pRet->_to = to;
        pRet->_dt = dt;
        return pRet;
    }

    const char* exchg() const { return _exchg.c_str(); }
    const char* product() const { return _product.c_str(); }
    const char* from() const { return _from.c_str(); }
    const char* to() const { return _to.c_str(); }
    uint32_t switch_date() const { return _dt; }

    void set_factor(double factor) { _factor = factor; }
    double get_factor() const { return _factor; }

   private:
    std::string _exchg;
    std::string _product;
    std::string _from;
    std::string _to;
    uint32_t _dt;
    double _factor;
};
NS_QT_END
