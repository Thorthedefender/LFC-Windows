// Portable read-only Staff program overview fixture, no real service.
#include "api/program_workspace.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
struct Fixture final : Transport {
    std::string body;
    int reads=0;
    std::string get(std::string_view,std::string_view) override {throw std::runtime_error("Unexpected GET");}
    std::string post(std::string_view path,std::string_view fields,std::string_view,std::string_view) override {
        if(!path.ends_with("/console/program-admin")||fields!="{}")throw std::runtime_error("Only fixture projection permitted");
        ++reads;return body;
    }
};
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream in(argv[1]);std::ostringstream contract;contract<<in.rdbuf();
    Fixture fixture;ConsoleClient client(fixture,contract.str());
    Context context{{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"},
        "fixture","fixture","Fixture event",{"staff.program.manage"},200};
    ProgramWorkspace workspace(client,context);
    auto id=[](int n){return "00000000-0000-4000-8000-1000000000"+std::to_string(n);};
    auto room=[&](int n){return "{\"id\":\""+id(n)+"\",\"name\":\"Main Hall\",\"capacity\":100}";};
    auto app=[&](int n){return "{\"id\":\""+id(n)+"\",\"title\":\"Art panel\",\"state\":\"approved\",\"minutes\":60}";};
    auto item=[&](int n,int a,int r,std::string start,std::string end){
        return "{\"id\":\""+id(n)+"\",\"application_id\":\""+id(a)+"\",\"room_id\":\""+id(r)+
            "\",\"starts_at\":\""+start+"\",\"ends_at\":\""+end+"\",\"state\":\"scheduled\",\"revision\":2}";
    };
    auto first=item(11,21,31,"2027-01-02T23:30:00.000Z","2027-01-03T00:30:00.000Z");
    auto second=item(12,22,32,"2027-01-02T23:30:00.000Z","2027-01-03T00:30:00.000Z");
    auto third=item(13,23,31,"2027-01-03T11:00:00.000Z","2027-01-03T12:00:00.000Z");
    auto make=[](std::string rooms,std::string apps,std::string items,bool limited){
        return "{\"rooms\":["+rooms+"],\"applications\":["+apps+"],\"items\":["+items+"],\"truncated\":"+(limited?"true":"false")+"}";
    };
    auto has=[](const std::string& s,std::string_view p){return s.find(p)!=std::string::npos;};
    int failures=0;auto check=[&](bool ok,std::string_view label){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<label<<"\n";};
    fixture.body=make(room(31)+","+room(32),app(21)+","+app(22)+","+app(23),third+","+second+","+first,false);
    auto view=workspace.load("program-admin","fixture",[]{return 100;});
    auto schedule=view.substr(view.find("SCHEDULE (3)"));
    check(has(schedule,"2027-01-02 (UTC)")&&has(schedule,"2027-01-03 (UTC)")&&has(schedule,"2027-01-03T00:30:00.000Z"),"UTC day groups and cross-midnight end");
    check(has(schedule,id(11))&&has(schedule,id(12))&&has(schedule,id(13))&&schedule.find(id(11))<schedule.find(id(12))&&schedule.find(id(12))<schedule.find(id(13)),"chronological item order and stable ties");
    check(has(view,"Room ref: "+id(31))&&has(view,"Room ref: "+id(32))&&has(view,"Application ref: "+id(21))&&has(view,"Application ref: "+id(22)),"exact references distinguish same-name records");
    check(has(schedule,"revision 2")&&has(schedule,"scheduled"),"state and revision preserved");
    fixture.body=make("","","",false);auto empty=workspace.load("program-admin","fixture",[]{return 101;});
    check(has(empty,"No rooms in this projection.")&&has(empty,"No panel applications in this projection.")&&has(empty,"No scheduled items in this projection."),"explicit empty sections");
    fixture.body=make("","",second,true);auto limited=workspace.load("program-admin","fixture",[]{return 102;});
    check(has(limited,"Limited owning program projection")&&has(limited,id(22))&&has(limited,id(32))&&has(limited,id(12)),"limited projection with missing labels retains references");
    check(fixture.reads==3,"only three fixture projection reads");
    return failures?1:0;
}
