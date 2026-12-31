// Portable read-only Staff program overview fixture, no real service.
#include "api/program_workspace.hpp"
#include <fstream>
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
struct Fixture final : Transport {
    std::string body;
    int reads=0;
    std::string get(std::string_view,std::string_view) override {throw std::runtime_error("Unexpected GET");}
    std::string post(std::string_view path,std::string_view fields,std::string_view,std::string_view) override {
        if((!path.ends_with("/console/program-admin")&&!path.ends_with("/console/vendor-admin"))||fields!="{}")throw std::runtime_error("Only fixture projection permitted");
        ++reads;return body;
    }
};
int main(int argc,char** argv){
    if(argc!=2&&argc!=4)return 2;
    std::ifstream in(argv[1]);std::ostringstream contract;contract<<in.rdbuf();
    Fixture fixture;ConsoleClient client(fixture,contract.str());
    Context context{{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"},
        "fixture","fixture","Fixture event",{"staff.program.manage","staff.vendor.manage"},200};
    ProgramWorkspace workspace(client,context);
    if(argc==4){
        auto read=[&](const char* path){std::ifstream file(path);std::ostringstream input;input<<file.rdbuf();if(!file)return std::string{};return input.str();};
        fixture.body=read(argv[2]);
        auto program=workspace.load("program-admin","fixture",[]{return 100;});
        auto panels=workspace.choices("panel-schedule",1,100);
        if(panels.size()!=2||program.find("Approved with no existing program item: 2")==std::string::npos)return 1;
        for(auto& panel:panels)if(panel.label.find(panel.value)==std::string::npos||program.find(panel.value)==std::string::npos)return 1;
        fixture.body=read(argv[3]);
        auto vendors=workspace.load("vendor-admin","fixture",[]{return 101;});
        auto review=workspace.choices("vendor-review",0,101);auto publish=workspace.choices("vendor-publish",0,101);
        if(review.size()!=1||publish.size()!=1||fixture.reads!=2)return 1;
        for(auto& row:{review.front(),publish.front()})if(row.label.find(row.value)==std::string::npos||vendors.find(row.value)==std::string::npos)return 1;
        std::cout<<"PASS actual Staff program/vendor projection identities and complete choices\n";return 0;
    }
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
    // Identically named panels, rooms and vendors must be distinguishable
    // in the actual choice labels, not only after selecting the target.
    fixture.body=make(room(31)+","+room(32),app(21)+","+app(22)+","+app(23)+","+app(24)+","+app(25),second+","+first,false);
    auto current=workspace.load("program-admin","fixture",[]{return 103;});
    auto rooms=workspace.choices("panel-schedule",2,103);
    auto unscheduled=workspace.choices("panel-schedule",1,103);
    auto publish=workspace.choices("panel-publish",0,103);
    auto exact=[&](const auto& rows){return std::all_of(rows.begin(),rows.end(),[&](const auto& r){return has(r.label,r.value);});};
    check(rooms.size()==2&&exact(rooms)&&rooms[0].label!=rooms[1].label,"same-name room picker identities");
    check(unscheduled.size()==3&&exact(unscheduled)&&unscheduled[0].label!=unscheduled[1].label,"same-title unscheduled panel picker identities");
    check(publish.size()==2&&exact(publish)&&has(publish[0].label,"2027-01-02T23:30:00.000Z")&&has(publish[0].label,"2027-01-03T00:30:00.000Z")&&has(publish[0].label,id(32)),"exact schedule item time and room reference");
    check(has(current,"Approved with no existing program item: 3")&&has(current,"Pending reviews: 0"),"complete projection actionable queue counts");
    fixture.body=make(room(31),app(21),first,true);
    auto held=workspace.load("program-admin","fixture",[]{return 104;});
    check(has(held,"Scheduling coverage incomplete")&&!has(held,"Approved with no existing program item:")&&workspace.choices("panel-schedule",1,104).empty(),"partial snapshot never infers unscheduled status or enables choices");

    auto vendor=[&](int n){return "{\"id\":\""+id(n)+"\",\"name\":\"Art table\",\"kind\":\"dealer\",\"review_state\":\"approved\",\"allocation_state\":\"allocated\",\"fee_minor\":2500}";};
    fixture.body="{\"applications\":["+vendor(41)+","+vendor(42)+"],\"truncated\":false}";
    auto vendors=workspace.load("vendor-admin","fixture",[]{return 105;});
    auto verify=workspace.choices("vendor-verify",0,105);
    check(has(vendors,"Application ref: "+id(41))&&has(vendors,"Application ref: "+id(42)),"vendor directory exact reference");
    check(verify.size()==2&&exact(verify)&&verify[0].label!=verify[1].label&&has(verify[0].label,"USD 25.00")&&has(verify[0].label,"not settlement"),"fee review picker has exact identity and allocation amount");
    fixture.body="{\"applications\":[],\"truncated\":true}";
    auto incomplete=workspace.load("vendor-admin","fixture",[]{return 106;});
    check(has(incomplete,"No vendor applications in this projection.")&&workspace.choices("vendor-verify",0,106).empty(),"limited empty vendor projection not an eligible choice");
    check(fixture.reads==7,"only seven fixture projection reads");
    return failures?1:0;
}
