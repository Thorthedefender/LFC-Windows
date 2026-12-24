#include "../src/account/local_staff.hpp"
#include "../src/account/tls.hpp"
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <fstream>
#include <iterator>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace lfc;
namespace {
void require(bool value){if(!value)throw std::runtime_error("Probe validation failed");}
template<class F>void denied(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Expected account request denial");}
std::string file(const std::string& path){std::ifstream stream(path,std::ios::binary);if(!stream)throw std::runtime_error("Probe file unavailable");std::string data{std::istreambuf_iterator<char>(stream),{}};if(data.empty()||data.size()>16384)throw std::runtime_error("Probe file size");return data;}
std::string sha(std::span<const unsigned char> bytes,bool hex){
    unsigned char hash[32]{};unsigned size=0;require(EVP_Digest(bytes.data(),bytes.size(),hash,&size,EVP_sha256(),nullptr)==1&&size==32);
    if(!hex){unsigned char result[45]{};require(EVP_EncodeBlock(result,hash,32)==44);return "sha256//"+std::string(reinterpret_cast<char*>(result),44);}
    std::string out;for(auto c:hash){out+="0123456789abcdef"[c>>4];out+="0123456789abcdef"[c&15];}return out;
}
struct Crypto final:bench::ProfileCrypto{
    std::string sha256(std::span<const unsigned char> v)const override{return sha(v,true);}
    std::string spki_pin(std::span<const unsigned char> data)const override{
        auto p=data.data();std::unique_ptr<X509,decltype(&X509_free)> cert(d2i_X509(nullptr,&p,data.size()),X509_free);
        require(cert&&p==data.data()+data.size());auto* pub=X509_get0_pubkey(cert.get());require(pub!=nullptr);
        int length=i2d_PUBKEY(pub,nullptr);require(length>0&&length<4096);
        std::vector<unsigned char> der(static_cast<std::size_t>(length));auto cursor=der.data();require(i2d_PUBKEY(pub,&cursor)==length);
        return sha(der,false);
    }
    bool verify(std::span<const unsigned char>,std::span<const unsigned char>,std::span<const unsigned char>,std::string_view,std::int64_t)const override{return false;}
};
}
int main(int argc,char** argv){
    try{
        require(argc==3);auto result=api::parse_json(file(argv[1]));auto& o=std::get<api::Object>(result.value);
        auto get=[&](const char* k){return o.at(k).as<std::string>();};
        auto cert=file(get("certificate"));Crypto crypto;
        auto bytes=std::span<const unsigned char>(reinterpret_cast<const unsigned char*>(cert.data()),cert.size());
        auto wire=std::make_shared<account::PinnedWire>(get("origin"),bytes,get("fingerprint"),crypto,true);
        std::int64_t now=0;auto wall=[&]{return now;};auto tick=[](){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();};
        auto otp=[&]{std::cout<<"ADVANCE"<<std::endl;std::string code;if(!(std::cin>>now>>code))throw std::runtime_error("fixture");return code;};
        const bool selected=std::string(argv[2])=="selected";
        const std::string handle=selected?get("handle"):"test-native-staff-recovery",old=selected?get("old_password"):"Synthetic native Staff original 74!",next=selected?get("new_password"):"Synthetic native Staff replacement 75!";
        if(selected)require(handle=="test-selected-witness"&&old.starts_with("Synthetic ")&&next.starts_with("Synthetic ")&&old!=next);
        auto login=[&](const std::string& pw,const std::string& code){return account::LocalStaff::login(wire,handle,pw,code,wall,tick);};
        auto a=login(old,otp());
        if(selected)require(a->profile().actor==get("actor_id")&&a->profile().role=="volunteer");
        if(std::string(argv[2])=="disabled"){
            auto code=otp();denied([&]{a->issue_recovery(old,code);});
            denied([&]{account::LocalStaff::recover(wire,handle,std::string(43,'A'),next,code,wall,tick);});a->verify();a->logout();
        }else{
            auto b=login(old,otp());auto actor=a->profile().actor;
            auto first=a->issue_recovery(old,otp()),second=a->issue_recovery(old,otp());require(first!=second&&account::proof_format(second));
            a->logout();auto fresh=otp();
            denied([&]{account::LocalStaff::recover(wire,handle,first,next,fresh,wall,tick);});
            denied([&]{account::LocalStaff::recover(wire,handle,second,next,fresh=="000000"?"111111":"000000",wall,tick);});
            account::LocalStaff::recover(wire,handle,second,next,fresh,wall,tick);
            denied([&]{account::LocalStaff::recover(wire,handle,second,next,fresh,wall,tick);});
            account::erase(first);account::erase(second);denied([&]{b->verify();});
            fresh=otp();denied([&]{login(old,fresh);});auto c=login(next,fresh);require(c->profile().actor==actor&&c->profile().role=="volunteer");c->logout();
        }
        std::cout<<"PASS"<<std::endl;return 0;
    }catch(...){std::cerr<<"Staff recovery probe denied or failed."<<std::endl;return 2;}
}
