#include "api/console.hpp"
#include "api/operations.hpp"
#include "api/desk.hpp"
#include "hardware/badge.hpp"
#include <cassert>
#include <fstream>
#include <sstream>

std::string file(const char* path){std::ifstream s(path);std::ostringstream b;b<<s.rdbuf();return b.str();}
int main(int argc,char** argv){
    assert(argc==17);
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
    lfc::api::CurlTransport logistics(argv[10],argv[4]);
    lfc::api::Operations ops(client,logistics,scope);
    assert(ops.members(staff).size()==2);
    lfc::api::Shift shift{"aabbccdd-1234-4321-a123-abcde1234590",argv[11],"Synthetic shift","2027-01-15T01:00:00.000Z","2027-01-15T02:00:00.000Z",2};
    assert(ops.create_shift(shift,staff)=="created");
    assert(ops.assign_shift(shift.id,argv[12],staff)=="assigned");
    assert(ops.assign_shift(shift.id,argv[12],staff)=="already-assigned");
    assert(ops.shifts(staff).at(0).name=="Synthetic shift");
    std::string task="aabbccdd-1234-4321-a123-abcde1234591";
    assert(ops.create_task(task,argv[11],argv[12],"Synthetic task",staff)=="assigned");
    assert(ops.advance_task(task,0,"in-progress",staff)=="in-progress");
    assert(ops.dashboard(staff).tasks.at(0).revision==1);
    bool conflict=false;try{ops.advance_task(task,0,"completed",staff);}catch(const std::exception&){conflict=true;}assert(conflict);
    assert(ops.advance_task(task,1,"completed",staff)=="completed");
    bool isolated=false;try{lfc::api::Operations other(client,logistics,{scope.org,argv[13]});other.dashboard(staff);}catch(const std::exception&){isolated=true;}assert(isolated);
    lfc::api::RegistrationDesk desk(client,scope);lfc::api::DeskProof proofs{staff,reg};
    auto found=desk.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234601",proofs);
    assert(found.result&&found.result->name=="Synthetic attendee"&&found.result->orders.size()==1&&found.result->badges.size()==1);
    assert(desk.adjust(argv[9],"Synthetic corrected",0,"aabbccdd-1234-4321-a123-abcde1234602",proofs).result.value()=="updated");
    auto again=desk.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234603",proofs);
    assert(again.result&&again.result->name=="Synthetic corrected");
    auto badge=desk.reissue(found.result->badges[0].id,"aabbccdd-1234-4321-a123-abcde1234604","aabbccdd-1234-4321-a123-abcde1234605",proofs);
    assert(badge.result&&badge.result->revision==found.result->badges[0].revision+1);
    assert(desk.check_in("aabbccdd-1234-4321-a123-abcde1234606",file(argv[14]),"aabbccdd-1234-4321-a123-abcde1234607",proofs).result.value()=="revoked-or-unknown");
    auto layout=lfc::hardware::layout_badge(*badge.result,"Synthetic corrected");
    assert(!layout.dark(0,0)&&!layout.dark(3,3)&&layout.dark(4,4));
    auto pixels=lfc::hardware::raster(layout,5);int side=layout.modules*5;
    {std::ofstream out(argv[15],std::ios::binary);out<<"P5\n"<<side<<" "<<side<<"\n255\n";out.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));}
    {std::ofstream out(argv[16],std::ios::binary);out<<badge.result->credential;}
    lfc::hardware::ScanInput scanner;
    for(char c:badge.result->credential)assert(!scanner.feed(c));
    auto scanned=scanner.feed('\r');assert(scanned&&*scanned==badge.result->credential);
    assert(!scanner.feed('\n'));for(int i=0;i<2049;++i)assert(!scanner.feed('X'));assert(!scanner.feed('\r'));
    auto check=desk.check_in("aabbccdd-1234-4321-a123-abcde1234608",*scanned,"aabbccdd-1234-4321-a123-abcde1234609",proofs);
    assert(check.result.value()=="confirmed");
    assert(desk.check_in("aabbccdd-1234-4321-a123-abcde1234608",badge.result->credential,"aabbccdd-1234-4321-a123-abcde1234609",proofs).result.value()=="confirmed");
    assert(desk.check_in("aabbccdd-1234-4321-a123-abcde1234608",file(argv[14]),"aabbccdd-1234-4321-a123-abcde1234609",proofs).delivery=="conflict");
    bool wrong_proof=false;try{desk.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234610",{staff,wrong});}catch(const std::exception&){wrong_proof=true;}assert(wrong_proof);
    auto raw=lfc::api::encode_json(lfc::api::Json{lfc::api::Object{{"example",lfc::api::Json{std::string("quote \" slash \\ line\n")}}}});
    assert(lfc::api::parse_json(raw).as<lfc::api::Object>().at("example").as<std::string>()=="quote \" slash \\ line\n");
}
