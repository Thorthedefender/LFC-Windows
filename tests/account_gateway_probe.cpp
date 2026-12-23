#include "../src/account/tls.hpp"
#include "../src/api/json.hpp"
#include "../src/api/session.hpp"
#include "../src/api/finance.hpp"
#include "../src/offline/gateway.hpp"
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
        require(argc==2);auto config=file(argv[1]);auto parsed=api::parse_json(config);account::erase(config);
        auto& o=std::get<api::Object>(parsed.value);
        auto get=[&](const char* k){return o.at(k).as<std::string>();};
        auto code=std::move(std::get<std::string>(o.at("code").value));
        auto origin=get("origin"),org=get("org"),event=get("event"),actor=get("actor"),fingerprint=get("fingerprint");
        auto certificate=file(get("certificate"));Crypto crypto;
        auto bytes=[](const std::string& value){return std::span<const unsigned char>(reinterpret_cast<const unsigned char*>(value.data()),value.size());};
        auto wall=[](){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();};
        auto tick=[](){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();};
        denied([&]{account::PinnedWire wrong(origin,bytes(certificate),std::string(64,'0'),crypto,true);});
        denied([&]{account::PinnedWire wrong("https://8.8.8.8:443",bytes(certificate),fingerprint,crypto,true);});
        if(o.contains("wrong_certificate")){auto wrong_cert=file(get("wrong_certificate"));
            auto wrong=std::make_shared<account::PinnedWire>(origin,bytes(wrong_cert),get("wrong_fingerprint"),crypto,true);
            denied([&]{account::Session::pair(wrong,code,wall,tick);});}
        auto wire=std::make_shared<account::PinnedWire>(origin,bytes(certificate),fingerprint,crypto,true);
        auto session=account::Session::pair(wire,code,wall,tick);
        require(session->active()&&session->profile().actor==actor&&session->profile().scope.org==org&&session->profile().scope.event==event);
        denied([&]{account::Session::pair(wire,code,wall,tick);});account::erase(code);
        account::Transport console(session,"console"),logistics(session,"logistics");
        auto context=api::fetch_session(console,session->profile().scope,account::bound_proof,session->fixture_clock());
        require(context.actor==actor&&context.scope.event==event);
        auto route="/staff/v1/orgs/"+org+"/events/"+event;
        auto dashboard=api::parse_json(logistics.get(route+"/logistics/dashboard",account::bound_proof));
        require(dashboard.as<api::Object>().at("event_id").as<std::string>()==event);
        denied([&]{console.post(route+"/console/session-info","{}","wrong-proof");});
        denied([&]{console.post("/staff/v1/orgs/"+event+"/events/"+org+"/console/session-info","{}",account::bound_proof);});
        denied([&]{console.post("/owner/v1/windows/nope","{}",account::bound_proof);});
        if(o.contains("paired_device")){
            const auto& p=session->profile();require(p.paired_available()&&p.device==get("paired_device")&&p.trust_fingerprint==fingerprint);
            api::DeskProof proofs{account::bound_proof,account::bound_proof};
            api::ConsoleClient typed(console,file(get("console_contract")));
            if(o.contains("round2_hr")&&o.at("round2_hr").as<bool>()){
                auto roster=typed.invoke(p.scope,"hr-roster",{},account::bound_proof).as<api::Object>();
                require(roster.at("pending").as<api::Array>().empty());
                bool found=false;
                for(const auto& value:roster.at("personnel").as<api::Array>()){
                    const auto& member=value.as<api::Object>();
                    if(member.at("display_name").as<std::string>()!="Synthetic volunteer Rowan reviewed")continue;
                    const api::Object change{{"membership_id",member.at("membership_id")},{"revision",member.at("revision")},
                        {"display_name",api::Json{std::string("Synthetic volunteer Rowan native-reviewed")}}};
                    require(typed.invoke(p.scope,"hr-personnel-label",change,account::bound_proof).as<api::Object>().at("state").as<std::string>()=="updated");
                    denied([&]{typed.invoke(p.scope,"hr-personnel-label",change,account::bound_proof);});
                    found=true;
                }
                require(found);
                std::cout<<"Actual paired Windows HR revision-checked owning label and stale denial passed.\n";
            }
            api::RegistrationDesk desk(typed,p.scope);
            auto lookup=desk.lookup(get("attendee_ref"),get("lookup_operation"),proofs);
            require(lookup.delivery=="responded"&&lookup.result&&lookup.result->id==get("attendee_ref")&&lookup.result->badges.size()==2);
            api::Finance finance(typed,p.scope);auto report=finance.report(proofs);
            require(report&&report->captured==2000&&report->currency=="USD");
            account::Transport offline_transport(session,"offline");
            offline::Gateway offline_gateway(offline_transport,{p.scope,p.actor,p.device});
            require(offline_gateway.enroll(proofs)=="enrolled");
            auto payload=offline_gateway.lease(300,proofs);const auto& lease=payload.as<api::Object>().at("lease");
            const auto& rows=payload.as<api::Object>().at("badges").as<api::Array>();auto badge=get("badge_id");
            require(rows.size()==1);const auto& row=rows.front().as<api::Object>();require(row.at("badge_id").as<std::string>()==badge);
            const auto operation=api::Json{api::Object{
                {"id",api::Json{get("sync_operation")}},{"resource_id",api::Json{badge}},{"action",api::Json{std::string("reg.badge.checkin")}},
                {"expected_revision",row.at("revision")},{"created_at",lease.as<api::Object>().at("issued_at")},
                {"status",api::Json{std::string("pending")}},{"result_code",api::Json{nullptr}},{"result_revision",api::Json{nullptr}}}};
            auto ack=offline_gateway.sync(lease,operation,proofs);
            require(ack.as<api::Object>().at("status").as<std::string>()=="confirmed"&&
                api::encode_json(ack)==api::encode_json(offline_gateway.sync(lease,operation,proofs)));
            denied([&]{offline_transport.post(route+"/offline-console/"+get("other_device")+"/enroll","{}",account::bound_proof,account::bound_proof);});
            std::cout<<"Actual paired Windows typed desk, finance and exact fixed-device offline lease/replay passed.\n";
        }
        require(session->logout()&&!session->active());denied([&]{console.post(route+"/console/session-info","{}",account::bound_proof);});
        std::cout<<"Actual Windows portable TLS pairing, independent trust mismatch, scoped console/logistics, single use and logout passed.\n";
        return 0;
    }catch(...){std::cerr<<"Windows gateway probe failed; no credential output.\n";return 1;}
}
