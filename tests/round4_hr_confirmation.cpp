// Portable HR confirmation must re-observe the exact selected record before writes.
#include "../src/api/hr_workspace.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
std::string file(const char* path){std::ifstream in(path);std::ostringstream out;out<<in.rdbuf();if(!in)throw std::runtime_error("Missing fixture");return out.str();}
const WorkspaceAction& action(std::string_view cmd){for(auto& a:actions())if(a.command==cmd)return a;throw std::runtime_error("Missing operation");}
struct Fixture:Transport{
    std::string body,result=R"({"state":"approved"})";int reads=0,writes=0;bool fail_read=false;std::int64_t* expire=nullptr;
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected GET");}
    std::string post(std::string_view path,std::string_view fields,std::string_view,std::string_view)override{
        if(path.ends_with("/hr-roster")){if(fields!="{}")throw std::runtime_error("Unexpected read");++reads;if(fail_read)throw std::runtime_error("Unavailable");if(expire)*expire=130;return body;}
        ++writes;return result;
    }
};
int main(int argc,char** argv){
    if(argc!=2&&argc!=8)return 2;
    const auto contract=file(argv[1]);
    const std::string request="00000000-0000-4000-8000-000000000011",member="00000000-0000-4000-8000-000000000012";
    if(argc==8){
        Scope scope{argv[2],argv[3]};auto proof=file(argv[6]);CurlTransport transport(argv[4],argv[5]);ConsoleClient c(transport,contract);WorkspaceActions ui(c,transport,scope);
        auto ctx=fetch_session(transport,scope,proof,1000);HrWorkspace hr(c,ctx);
        auto clock=[](){return 1000;};auto view=hr.load(proof,clock);auto offered=hr.choices("hr-shift-review",1000);
        if(offered.size()!=1)return 1;
        auto fields=hr.prepare(action("hr-shift-review"),{offered[0].value,"ignored",argv[7]},1000);
        bool accepted=false;try{accepted=hr.execute(ui,action("hr-shift-review"),fields,{proof,{}},clock)=="Owning HR operation: approved";}catch(const std::exception&){}
        if(accepted!=(std::string_view(argv[7])=="true")||hr.fresh(1000))return 1;
        std::cout<<"PASS actual scoped Staff HTTPS HR confirmation\n";return 0;
    }
    Context ctx{{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"},"fixture","fixture","Fixture event",{"staff.shift.manage","staff.membership.read"},200};
    auto roster=[&](std::string digest,bool eligible,bool limited,bool present,std::string name="Alex",std::string person="Alex"){
        return "{\"limited\":"+std::string(limited?"true":"false")+",\"personnel\":[{\"membership_id\":\""+member+"\",\"display_name\":\""+person+"\",\"role\":\"volunteer\",\"state\":\"active\",\"revision\":1}],\"departments\":[],\"pending\":["+(present?"{\"request_id\":\""+request+"\",\"shift_id\":\""+member+"\",\"shift_name\":\"Desk\",\"department\":\"Registration\",\"starts_at\":\"2027-01-01T10:00:00.000Z\",\"ends_at\":\"2027-01-01T11:00:00.000Z\",\"capacity\":2,\"assigned\":0,\"member\":\""+name+"\",\"role\":\"volunteer\",\"review\":\""+digest+"\",\"can_approve\":"+(eligible?"true":"false")+"}":"")+"]}";
    };
    auto a=std::string(64,'a'),b=std::string(64,'b');auto before=roster(a,true,false,true);int failures=0;
    auto run=[&](std::string label,std::string after,bool allow,bool expiry=false,bool outage=false,bool approval=true,bool personnel=false){
        Fixture f;ConsoleClient client(f,contract);WorkspaceActions ui(client,f,ctx.scope);HrWorkspace hr(client,ctx);std::int64_t now=100;auto clock=[&]{return now;};f.body=before;hr.load("fixture",clock);
        const auto& cmd=action(personnel?"hr-personnel-label":"hr-shift-review");
        auto fields=hr.prepare(cmd,{personnel?member:request,"ignored",personnel?"New label":approval?"true":"false"},now);
        hr.review(cmd,fields,now);f.body=after;if(expiry)f.expire=&now;f.fail_read=outage;f.result=personnel?R"({"state":"updated"})":approval?R"({"state":"approved"})":R"({"state":"rejected"})";
        bool accepted=false;try{hr.execute(ui,cmd,fields,{"fixture",{}},clock);accepted=true;}catch(const std::exception&){}
        bool ok=accepted==allow&&f.reads==2&&f.writes==(allow?1:0)&&!hr.fresh(now);failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<label<<"\n";
    };
    run("unmodified review",before,true);
    run("owning closure digest changed before rejection",roster(b,false,false,true),false,false,false,false);
    run("selected request disappeared",roster(a,true,false,false),false);
    run("limited roster",roster(a,true,true,true),false);
    run("same digest contradictory label",roster(a,true,false,true,"Changed"),false);
    run("unrelated personnel label changed",roster(a,true,false,true,"Alex","Other"),true);
    run("original deadline expires during read",before,false,true);
    run("fresh read unavailable",before,false,false,true);
    run("unchanged personnel label review",before,true,false,false,true,true);
    run("selected personnel label changed",roster(a,true,false,true,"Alex","Other"),false,false,false,true,true);
    return failures?1:0;
}
