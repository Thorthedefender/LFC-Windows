// Synthetic transport only: observe reads and record attempted commands.
#include "api/program_workspace.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
struct Fixture final:Transport{
    std::string body;int reads=0,writes=0;std::int64_t* clock=nullptr;bool expire_on_read=false;
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected GET");}
    std::string post(std::string_view path,std::string_view fields,std::string_view,std::string_view)override{
        if(path.ends_with("/program-admin")||path.ends_with("/vendor-admin")){if(fields!="{}")throw std::runtime_error("Read fields");++reads;if(expire_on_read)*clock=130;return body;}
        ++writes;return R"({"state":"fixture-accepted"})";
    }
};
int main(int argc,char** argv){
    if(argc!=2&&argc!=7)return 2;
    std::ifstream in(argv[1]);std::ostringstream con;con<<in.rdbuf();
    const std::string app="00000000-0000-4000-8000-000000000011",room="00000000-0000-4000-8000-000000000012",item="00000000-0000-4000-8000-000000000013";
    auto program=[&](std::string title,int minutes,int capacity,std::string state,bool scheduled,std::string end="2027-01-01T11:00:00.000Z",bool limited=false){
        std::string row=scheduled?"{\"id\":\""+item+"\",\"application_id\":\""+app+"\",\"room_id\":\""+room+"\",\"starts_at\":\"2027-01-01T10:00:00.000Z\",\"ends_at\":\""+end+"\",\"state\":\"scheduled\",\"revision\":2}":"";
        return "{\"rooms\":[{\"id\":\""+room+"\",\"name\":\"Fixture room\",\"capacity\":"+std::to_string(capacity)+"}],\"applications\":[{\"id\":\""+app+"\",\"title\":\""+title+"\",\"state\":\""+state+"\",\"minutes\":"+std::to_string(minutes)+"}],\"items\":["+row+"],\"truncated\":"+(limited?"true":"false")+"}";
    };
    auto vendor=[&](int fee){return "{\"applications\":[{\"id\":\""+app+"\",\"name\":\"Fixture dealer\",\"kind\":\"dealer\",\"review_state\":\"approved\",\"allocation_state\":\"allocated\",\"fee_minor\":"+std::to_string(fee)+"}],\"truncated\":false}";};
    Context ctx{{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"},"fixture","fixture","Fixture event",{"staff.program.manage","staff.vendor.manage"},200};
    int failures=0;
    auto test=[&](std::string label,std::string command,std::vector<std::string> fields,std::string before,std::string after,bool allow,bool expire=false){
        Fixture f;ConsoleClient client(f,con.str());WorkspaceActions ui(client,f,ctx.scope);ProgramWorkspace w(client,ctx);std::int64_t now=100;f.clock=&now;auto clock=[&]{return now;};
        auto action=std::find_if(actions().begin(),actions().end(),[&](const auto& a){return a.command==command;});
        if(action==actions().end())throw std::runtime_error("Missing action");
        f.body=before;w.load(command.starts_with("panel-")?"program-admin":"vendor-admin","fixture",clock);auto exact=w.prepare(*action,fields,now);w.review(*action,exact,now);
        f.body=after;f.expire_on_read=expire;bool accepted=false;try{w.execute(ui,*action,exact,{"fixture","fixture-reg"},clock);accepted=true;}catch(const std::exception&){}
        bool ok=accepted==allow&&f.writes==(allow?1:0)&&f.reads==2&&!w.fresh(command,now);
        failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<label<<"\n";
    };
    if(argc==7){
        auto read=[](const char* path){std::ifstream input(path);std::ostringstream out;out<<input.rdbuf();if(!input)throw std::runtime_error("Missing fixture projection");return out.str();};
        test("actual Staff panel projection drift","panel-review",{argv[2],"true"},read(argv[3]),read(argv[4]),false);
        auto vb=read(argv[5]),va=read(argv[6]);auto vendor_id=parse_json(vb).as<Object>().at("applications").as<Array>().at(0).as<Object>().at("id").as<std::string>();
        test("actual Staff vendor projection drift","vendor-verify",{vendor_id},vb,va,false);
        return failures?1:0;
    }
    auto pending=program("Fixture panel",60,45,"pending",false),approved=program("Fixture panel",60,45,"approved",false),scheduled=program("Fixture panel",60,45,"approved",true);
    test("changed panel duration","panel-review",{app,"true"},pending,program("Fixture panel",90,45,"pending",false),false);
    test("changed panel title","panel-review",{app,"true"},pending,program("Changed panel",60,45,"pending",false),false);
    test("changed room capacity","panel-schedule",{item,app,room,"2027-01-01T10:00:00.000Z","2027-01-01T11:00:00.000Z"},approved,program("Fixture panel",60,20,"approved",false),false);
    test("changed item span despite equal revision","panel-publish",{item,"2"},scheduled,program("Fixture panel",60,45,"approved",true,"2027-01-01T11:30:00.000Z"),false);
    test("changed allocation fee","vendor-verify",{app},vendor(2500),vendor(5000),false);
    test("incomplete fresh projection","panel-review",{app,"true"},pending,program("Fixture panel",60,45,"pending",false,"2027-01-01T11:00:00.000Z",true),false);
    test("unrelated room capacity may change","panel-review",{app,"true"},pending,program("Fixture panel",60,20,"pending",false),true);
    test("expiry during fresh read","panel-review",{app,"true"},pending,pending,false,true);
    return failures?1:0;
}
