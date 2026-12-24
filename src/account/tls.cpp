#include "tls.hpp"
#include <curl/curl.h>
#include <algorithm>
#include <charconv>
#include <memory>
#include <stdexcept>

namespace lfc::account {
namespace {
[[noreturn]] void deny(){throw std::runtime_error("Verified account TLS request denied or unavailable");}
constexpr std::string_view root="/connection/v1/windows-staff/";
std::string approved_origin(std::string origin,bool loopback){
    if(!origin.starts_with("https://")||origin.size()>30)deny();
    auto hostport=std::string_view(origin).substr(8);auto colon=hostport.find(':');
    if(colon==std::string_view::npos)deny();
    auto host=hostport.substr(0,colon),port=hostport.substr(colon+1);
    unsigned n=0;auto parsed=std::from_chars(port.data(),port.data()+port.size(),n);
    if((!bench::private_ipv4(host)&&!(loopback&&host=="127.0.0.1"))||port.empty()||port.size()>5||port.front()=='0'||parsed.ec!=std::errc()||parsed.ptr!=port.data()+port.size()||n<1||n>65535)deny();
    return origin;
}
std::string pem(std::span<const unsigned char> der,std::string_view fingerprint,const bench::ProfileCrypto& crypto){
    if(der.empty()||der.size()>4096||fingerprint.size()!=64||crypto.sha256(der)!=fingerprint||
       !std::all_of(fingerprint.begin(),fingerprint.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}))deny();
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    for(std::size_t i=0;i<der.size();i+=3){
        unsigned a=der[i],b=i+1<der.size()?der[i+1]:0,c=i+2<der.size()?der[i+2]:0;
        text+=alphabet[a>>2];text+=alphabet[((a&3)<<4)|(b>>4)];text+=i+1<der.size()?alphabet[((b&15)<<2)|(c>>6)]:'=';text+=i+2<der.size()?alphabet[c&63]:'=';
    }
    std::string result="-----BEGIN CERTIFICATE-----\n";
    for(std::size_t i=0;i<text.size();i+=64)result+=text.substr(i,64)+"\n";
    return result+"-----END CERTIFICATE-----\n";
}
std::string pin(std::span<const unsigned char> der,const bench::ProfileCrypto& crypto){
    auto value=crypto.spki_pin(der);if(value.size()!=52||!value.starts_with("sha256//"))deny();return value;
}
struct Global{Global(){if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)deny();}~Global(){curl_global_cleanup();}};
struct Headers{
    curl_slist* p=nullptr;
    ~Headers(){for(auto* node=p;node;node=node->next){volatile char* s=node->data;while(*s){*s=0;++s;}}curl_slist_free_all(p);}
    void add(std::string text){auto* next=curl_slist_append(p,text.c_str());erase(text);if(!next)deny();p=next;}
};
std::size_t append(char* bytes,std::size_t size,std::size_t count,void* output){
    auto& out=*static_cast<std::string*>(output);if(size&&count>262144/size)return 0;auto n=size*count;
    if(n>262144-out.size())return 0;
    try{out.append(bytes,n);return n;}catch(...){return 0;}
}
}
PinnedWire::PinnedWire(std::string origin,std::span<const unsigned char> certificate,std::string_view fingerprint,const bench::ProfileCrypto& crypto,bool loopback_test):
    origin_(approved_origin(std::move(origin),loopback_test)),ca_(pem(certificate,fingerprint,crypto)),spki_(pin(certificate,crypto)),fingerprint_(fingerprint){}
std::string PinnedWire::request(bool get,std::string_view path,std::string_view body,std::string_view bearer){
    if(!path.starts_with(root)||path.size()>1024||path.find_first_not_of("/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")!=std::string_view::npos)deny();
    auto route=path.substr(root.size());
    const bool local=route.starts_with("local-account/");
    if(local){
        if(route=="local-account/status"){if(!get||!bearer.empty())deny();}
        else if(route=="local-account/login"){if(get||!bearer.empty())deny();}
        else if(get||!proof_format(bearer)||!(route=="local-account/account"||route=="local-account/logout"||
            route=="local-account/change-password"||route=="local-account/console/session-info"||
            route=="local-account/console/shifts"||route=="local-account/console/shift-apply"))deny();
        if(body.size()>4096)deny();
    }
    else if(route.starts_with("local-recovery/")){
        if(route=="local-recovery/status"){if(!get||!bearer.empty())deny();}
        else if(route=="local-recovery/issue"){if(get||!proof_format(bearer))deny();}
        else if(route=="local-recovery/recover"){if(get||!bearer.empty())deny();}
        else deny();
        if(body.size()>4096)deny();
    }
    else if(route=="exchange"){if(get||!bearer.empty())deny();}
    else if(!proof_format(bearer)||!((route=="profile"&&get)||(route=="logout"&&!get)||route.starts_with("provider/windows-")))deny();
    if(get?!body.empty():body.empty()||body.size()>32768)deny();
    static Global global;
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> handle(curl_easy_init(),curl_easy_cleanup);if(!handle)deny();
    auto set=[&](CURLoption option,auto value){if(curl_easy_setopt(handle.get(),option,value)!=CURLE_OK)deny();};
    const std::string url=origin_+std::string(path);std::string result;curl_blob blob{const_cast<char*>(ca_.data()),ca_.size(),CURL_BLOB_COPY};
    Headers headers;headers.add("Accept: application/json");headers.add("Connection: close");headers.add("Expect:");
    if(!bearer.empty())headers.add("Authorization: Bearer "+std::string(bearer));
    if(!get)headers.add("Content-Type: application/json");
    set(CURLOPT_URL,url.c_str());set(CURLOPT_HTTPHEADER,headers.p);set(CURLOPT_HTTP_VERSION,CURL_HTTP_VERSION_1_1);
    set(CURLOPT_CAINFO_BLOB,&blob);set(CURLOPT_CAINFO,static_cast<char*>(nullptr));
#ifndef _WIN32
    set(CURLOPT_CAPATH,static_cast<char*>(nullptr));set(CURLOPT_NETRC,static_cast<long>(CURL_NETRC_IGNORED));
#endif
    set(CURLOPT_PINNEDPUBLICKEY,spki_.c_str());set(CURLOPT_SSL_VERIFYPEER,1L);set(CURLOPT_SSL_VERIFYHOST,2L);
    set(CURLOPT_SSLVERSION,static_cast<long>(CURL_SSLVERSION_TLSv1_3|CURL_SSLVERSION_MAX_TLSv1_3));
    set(CURLOPT_SSL_OPTIONS,static_cast<long>(CURLSSLOPT_NO_PARTIALCHAIN));set(CURLOPT_PROTOCOLS_STR,"https");
    set(CURLOPT_FOLLOWLOCATION,0L);set(CURLOPT_PROXY,"");set(CURLOPT_NOPROXY,"*");set(CURLOPT_SSL_SESSIONID_CACHE,0L);
    set(CURLOPT_FRESH_CONNECT,1L);set(CURLOPT_FORBID_REUSE,1L);set(CURLOPT_CONNECTTIMEOUT_MS,3000L);set(CURLOPT_TIMEOUT_MS,8000L);set(CURLOPT_NOSIGNAL,1L);
    set(CURLOPT_WRITEFUNCTION,append);set(CURLOPT_WRITEDATA,&result);
    if(get)set(CURLOPT_HTTPGET,1L);else{set(CURLOPT_POST,1L);set(CURLOPT_POSTFIELDS,body.data());set(CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(body.size()));}
    long status=0;char* type=nullptr;
    if(curl_easy_perform(handle.get())!=CURLE_OK||curl_easy_getinfo(handle.get(),CURLINFO_RESPONSE_CODE,&status)!=CURLE_OK||
       curl_easy_getinfo(handle.get(),CURLINFO_CONTENT_TYPE,&type)!=CURLE_OK||status!=200||!type||std::string_view(type)!="application/json"||result.empty()){erase(result);deny();}
    if(route.starts_with("local-recovery/")){
        struct curl_header* header=nullptr;
        if(curl_easy_header(handle.get(),"Cache-Control",0,CURLH_HEADER,-1,&header)!=CURLHE_OK||
           !header||header->amount!=1||!header->value||std::string_view(header->value)!="no-store"){erase(result);deny();}
    }
    return result;
}
}
