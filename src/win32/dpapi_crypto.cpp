#include "window.hpp"
#include "../offline/crypto.hpp"
#include <wincrypt.h>
#include <bcrypt.h>
#include <stdexcept>

namespace lfc::offline {
namespace {
DATA_BLOB blob(std::string_view s){return {static_cast<DWORD>(s.size()),reinterpret_cast<BYTE*>(const_cast<char*>(s.data()))};}
struct Free {DATA_BLOB value{};~Free(){if(value.pbData){SecureZeroMemory(value.pbData,value.cbData);LocalFree(value.pbData);}}};
void require(bool result){if(!result)throw std::runtime_error("Windows protected device storage unavailable");}
}
std::string DpapiCrypto::seal(std::string_view plain,std::string_view context){
    if(plain.empty()||plain.size()>262144||context.empty()||context.size()>512)throw std::invalid_argument("Invalid cache scope");
    auto value=blob(plain),entropy=blob(context);Free out;
    require(CryptProtectData(&value,L"LFC staff test device cache",&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.value)!=FALSE);
    return std::string(reinterpret_cast<char*>(out.value.pbData),out.value.cbData);
}
std::string DpapiCrypto::open(std::string_view sealed,std::string_view context){
    if(sealed.empty()||sealed.size()>300000||context.empty()||context.size()>512)throw std::invalid_argument("Invalid cache scope");
    auto value=blob(sealed),entropy=blob(context);Free out;
    require(CryptUnprotectData(&value,nullptr,&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.value)!=FALSE);
    if(out.value.cbData>262144)throw std::runtime_error("Cache too large");
    return std::string(reinterpret_cast<char*>(out.value.pbData),out.value.cbData);
}
std::string DpapiCrypto::digest(std::string_view value){
    struct Algorithm {BCRYPT_ALG_HANDLE value{};~Algorithm(){if(value)BCryptCloseAlgorithmProvider(value,0);}} algorithm;
    require(BCryptOpenAlgorithmProvider(&algorithm.value,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0);
    DWORD object_size=0,returned=0;
    require(BCryptGetProperty(algorithm.value,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&object_size),sizeof(object_size),&returned,0)>=0&&object_size>0&&object_size<65536);
    std::vector<unsigned char> buffer(object_size);struct Hash {BCRYPT_HASH_HANDLE value{};~Hash(){if(value)BCryptDestroyHash(value);}} hash;
    require(BCryptCreateHash(algorithm.value,&hash.value,buffer.data(),static_cast<ULONG>(buffer.size()),nullptr,0,0)>=0);
    unsigned char digest[32]{};
    require(BCryptHashData(hash.value,reinterpret_cast<PUCHAR>(const_cast<char*>(value.data())),static_cast<ULONG>(value.size()),0)>=0);
    require(BCryptFinishHash(hash.value,digest,sizeof(digest),0)>=0);
    BCryptDestroyHash(hash.value);hash.value=nullptr;SecureZeroMemory(buffer.data(),buffer.size());
    static const char hex[]="0123456789abcdef";std::string result;for(auto b:digest){result+=hex[b>>4];result+=hex[b&15];}return result;
}
}
