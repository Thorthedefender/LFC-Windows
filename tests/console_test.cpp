#include "api/console.hpp"
#include <cassert>
#include <fstream>
#include <sstream>

std::string file(const char* path){std::ifstream s(path);std::ostringstream b;b<<s.rdbuf();return b.str();}
int main(int argc,char** argv){
    assert(argc==10);
    lfc::api::CurlTransport transport(argv[1],argv[4]);
    lfc::api::ConsoleClient client(transport,file(argv[5]));
    lfc::api::Scope scope{argv[2],argv[3]};
    auto staff=file(argv[6]),reg=file(argv[7]),wrong=file(argv[8]);
    auto context=lfc::api::fetch_session(transport,scope,staff,1800000000);
    assert(context.active(1800000000)&&context.hints.contains("reg.attendee.lookup"));
    auto directory=client.invoke(scope,"directory",{},staff).as<lfc::api::Object>();
    assert(!directory.at("items").as<lfc::api::Array>().empty());
    auto lookup=client.desk(scope,"lookup",argv[9],{},"aabbccdd-1234-4321-a123-abcde1234567",staff,reg).as<lfc::api::Object>();
    assert(lookup.at("delivery").as<std::string>()=="responded");
    assert(lookup.at("result").as<lfc::api::Object>().at("attendee_id").as<std::string>()==argv[9]);
    auto report=client.invoke(scope,"finance",{},staff,reg).as<lfc::api::Object>();
    assert(report.at("report").as<lfc::api::Object>().at("net_minor").as<std::int64_t>()==1000);
    auto privacy=client.desk(scope,"privacy-queue",scope.event,{},"aabbccdd-1234-4321-a123-abcde1234568",staff,reg).as<lfc::api::Object>();
    assert(privacy.at("delivery").as<std::string>()=="responded");
    bool denied=false;try{client.invoke(scope,"finance",{},staff,wrong);}catch(const std::exception&){denied=true;}assert(denied);
    bool invalid=false;try{client.invoke(scope,"directory",{{"extra",lfc::api::Json{true}}},staff);}catch(const std::invalid_argument&){invalid=true;}assert(invalid);
    auto raw=lfc::api::encode_json(lfc::api::Json{lfc::api::Object{{"example",lfc::api::Json{std::string("quote \" slash \\ line\n")}}}});
    assert(lfc::api::parse_json(raw).as<lfc::api::Object>().at("example").as<std::string>()=="quote \" slash \\ line\n");
}
