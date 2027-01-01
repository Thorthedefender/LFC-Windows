#include "api/workspace_actions.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
struct Fixture final:Transport{
    std::string reply=R"({"state":"approved"})",path,body;int writes=0;
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected read");}
    std::string post(std::string_view p,std::string_view b,std::string_view,std::string_view)override{
        path=p;body=b;++writes;return reply;
    }
};
const WorkspaceAction& action(std::string_view name){
    auto it=std::find_if(actions().begin(),actions().end(),[&](auto& a){return a.command==name;});
    if(it==actions().end())throw std::runtime_error("Missing review action");
    return *it;
}
std::string read(const char* p){std::ifstream f(p);std::ostringstream s;s<<f.rdbuf();if(!f)throw std::runtime_error("Missing contract");return s.str();}
Json review(WorkspaceActions& ui,std::string_view cmd,const std::string& ref,bool approve,std::string_view proof){
    const auto& a=action(cmd);return ui.invoke(a,parse_fields(a,{ref,approve?"true":"false"}),{proof,{}});
}
bool exact(const Json& j,const std::string& ref,bool approve,std::string_view state,std::string_view note){
    const auto& o=j.as<Object>();
    return o.size()==4&&o.contains("application_reference")&&o.contains("requested_approval")&&o.contains("state")&&o.contains("note")&&
        o.at("application_reference").as<std::string>()==ref&&o.at("requested_approval").as<bool>()==approve&&
        o.at("state").as<std::string>()==state&&o.at("note").as<std::string>().find(note)!=std::string::npos;
}
int main(int argc,char** argv){
    if(argc!=2&&argc!=12)return 2;
    auto contract=read(argv[1]);
    int failures=0;auto check=[&](bool ok,std::string_view label){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<label<<"\n";};
    if(argc==12){
        Scope s{argv[4],argv[5]};CurlTransport transport(argv[2],argv[3]);ConsoleClient c(transport,contract);WorkspaceActions ui(c,transport,s);
        bool approve=std::string_view(argv[9])=="true";
        check(exact(review(ui,argv[7],argv[8],approve,argv[6]),argv[8],approve,argv[10],argv[11]),"Actual Staff HTTPS exact review receipt");
        return failures?1:0;
    }
    Fixture f;const Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    const std::string ref="00000000-0000-4000-8000-000000000011";ConsoleClient c(f,contract);WorkspaceActions ui(c,f,scope);
    for(auto cmd:{"panel-review","vendor-review"}){
        for(auto state:{"approved","rejected","unavailable"}){
            f.reply="{\"state\":\""+std::string(state)+"\"}";
            for(bool approve:{true,false}){
                std::string_view note=std::string_view(state)=="unavailable"?"No new decision confirmed":((std::string_view(state)=="approved")==approve?"Recorded owning decision":"differs from requested decision");
                check(exact(review(ui,cmd,ref,approve,"fixture"),ref,approve,state,note),"Exact review state and requested decision");
            }
        }
        int before=f.writes;bool denied=false;try{review(ui,cmd,"bad",true,"fixture");}catch(const std::exception&){denied=true;}
        check(denied&&before==f.writes,"Bad reference not dispatched");
        for(std::string reply:{R"({"state":"paid"})",R"({"state":"approved","extra":true})",R"({"state":true})"}){
            f.reply=reply;denied=false;try{review(ui,cmd,ref,true,"fixture");}catch(const std::exception&){denied=true;}
            check(denied,"Unrecognized review receipt not shown");
        }
    }
    f.reply=R"({"state":"full"})";
    check(exact(review(ui,"vendor-review",ref,true,"fixture"),ref,true,"full","No new decision confirmed"),"Full booth pool is not approval");
    bool denied=false;try{review(ui,"panel-review",ref,true,"fixture");}catch(const std::exception&){denied=true;}
    check(denied,"Panel cannot report full booth pool");
    auto body=parse_json(f.body).as<Object>();check(body.at("application").as<std::string>()==ref&&body.at("approve").as<bool>(),"Exact request sent");
    return failures?1:0;
}
