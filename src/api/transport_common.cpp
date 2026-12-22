#include "transport.hpp"
#include <regex>

namespace lfc::api {
bool safe_proof(std::string_view s){
    if(s.empty()||s.size()>4096)return false;
    for(unsigned char c:s)if(c<33||c>126)return false;
    return true;
}
bool safe_path(std::string_view s){
    if(s.empty()||s.size()>2048||s.front()!='/'||s.starts_with("//"))return false;
    for(unsigned char c:s)if(c<33||c>126||c=='#'||c=='\\')return false;
    return true;
}
bool local_origin(std::string_view s){
    static const std::regex re(R"(https://127\.0\.0\.1:([0-9]{1,5}))");
    std::cmatch m;
    if(!std::regex_match(s.data(),s.data()+s.size(),m,re))return false;
    int port=std::stoi(m[1].str());return port>=1&&port<=65535;
}
}
