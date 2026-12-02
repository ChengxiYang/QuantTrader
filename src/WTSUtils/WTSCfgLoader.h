#pragma once
#include <string>

#include "../Includes/WTSMarcos.h"

NS_WTP_BEGIN
class QTVariant;
NS_WTP_END

USING_NS_WTP;

class WTSCfgLoader {
    static QTVariant* load_from_json(const char* content);
    static QTVariant* load_from_yaml(const char* content);

   public:
    static QTVariant* load_from_file(const char* filename);
    static QTVariant* load_from_content(const std::string& content, bool isYaml = false);

    static QTVariant* load_from_file(const std::string& filename) { return load_from_file(filename.c_str()); }
};
