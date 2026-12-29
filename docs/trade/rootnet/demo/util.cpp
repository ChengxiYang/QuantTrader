#include "util.h"
#include <string>
#include <fstream>
#include <sstream>

using namespace std;

//string getMapValue(map<string, string> orderMap, const string &key, const string &defaultValue)
//{
//    string _key = key;
//    transform(_key.begin(), _key.end(), _key.begin(), ::toupper);
//
//    map<string, string>::iterator iter;
//
//    iter = orderMap.find(_key);
//    if (iter != orderMap.end())
//    {
//        return iter->second;
//    }
//    else 
//    {
//        return defaultValue;
//    }
//}

string GetSplit2(const std::string &value, const char* separator, int iNo)
{
    size_t pos1 = 0;
    size_t pos2 = 0;
    string temp = value;

    for (int idx = 1; ; ++idx)
    {
        pos2 = value.find(separator, pos1);
        if (string::npos == pos2)
        {
            if (idx == iNo)
                return value.substr(pos1);
        }
        if (idx == iNo)
            return value.substr(pos1, pos2 - pos1);
        pos1 = pos2 + strlen(separator);
    }
    return "";
}

string  trim_formate(string &str, const char* delstr)
{
    int iPos = 0;
    while (str.find(delstr) != string::npos)
    {
        str.erase(iPos, 1);
    }
    return str;
}
