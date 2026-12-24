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
        require(argc==2||argc==3);
        auto result=api::parse_json(file(argv[1]));auto& o=std::get<api::Object>(result.value);
        auto get=[&](const char* k){return o.at(k).as<std::string>();};
        auto cert=file(get("certificate"));Crypto crypto;
        auto bytes=std::span<const unsigned char>(reinterpret_cast<const unsigned char*>(cert.data()),cert.size());
        auto origin=get("origin"),fingerprint=get("fingerprint");
        auto wire=std::make_shared<account::PinnedWire>(origin,bytes,fingerprint,crypto,true);
        std::int64_t now=0;auto wall=[&]{return now;};
        auto tick=[](){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();};
        auto code=[&]{std::string otp;if(!(std::cin>>now>>otp)||otp.size()!=6)throw std::runtime_error("Missing controlled fixture code");return otp;};
        const std::string password="Synthetic-only portable Staff passphrase",replacement="Synthetic-only portable Staff changed passphrase";
        // The paired proof and local credential path are deliberately separate.
        auto paired_code=std::move(std::get<std::string>(o.at("paired_code").value));
        auto real_wall=[](){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();};
        auto paired=account::Session::pair(wire,paired_code,real_wall,tick);account::erase(paired_code);
        require(paired->profile().paired_available()&&paired->active());require(paired->logout());
        auto first=code();
        auto login=[&](const std::string& handle,const std::string& pass,const std::string& otp){return account::LocalStaff::login(wire,handle,pass,otp,wall,tick);};
        denied([&]{account::PinnedWire wrong(origin,bytes,std::string(64,'0'),crypto,true);});
        denied([&]{wire->request(false,"/connection/v1/windows-staff/local-account/enroll","{}",{});});
        if(argc==3){denied([&]{login("test-portable-volunteer",password,first);});std::cout<<"ABSENT_DENIED"<<std::endl;return 0;}
        auto staff=login("test-portable-volunteer",password,first);
        require(staff->active()&&staff->profile().role=="volunteer"&&staff->shift_access());
        denied([&]{login("test-portable-volunteer",password,first);});
        auto view=staff->shifts();require(!view.limited&&view.rows.size()==1);
        auto request=staff->apply(view.rows[0]);require(request.state=="pending"&&staff->apply(view.rows[0]).id==request.id);
        auto changed=view.rows[0];changed.name+=" stale";denied([&]{staff->apply(changed);});
        std::cout<<"READY_ROTATE"<<std::endl;
        staff->change_password(password,replacement,code());require(!staff->active());denied([&]{staff->verify();});
        std::cout<<"READY_RELOGIN"<<std::endl;
        auto fresh=code();denied([&]{login("test-portable-volunteer",password,fresh);});
        auto returned=login("test-portable-volunteer",replacement,fresh);
        require(returned->apply(returned->shifts().rows[0]).id==request.id&&returned->logout()&&!returned->active());
        std::cout<<"READY_DESK"<<std::endl;
        auto restricted=login("test-portable-desk",password,code());
        require(restricted->profile().role=="registration-desk"&&!restricted->shift_access());
        denied([&]{restricted->shifts();});restricted->verify();require(restricted->logout());
        std::cout<<"PORTABLE_STAFF_PASSED"<<std::endl;return 0;
    }catch(...){std::cerr<<"Portable Staff local account regression failed."<<std::endl;return 2;}
}
