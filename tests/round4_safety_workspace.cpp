// Actual Windows WorkspaceActions entry point, bounded incident navigation.
#include "api/workspace_actions.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <tuple>
using namespace lfc::api;
const WorkspaceAction& action(std::string_view name){
    auto i=std::find_if(actions().begin(),actions().end(),[&](const auto& a){return a.command==name;});
    if(i==actions().end())throw std::runtime_error("Missing safety action");
    return *i;
}
std::string read(const char* p){std::ifstream f(p);std::ostringstream s;s<<f.rdbuf();if(!f)throw std::runtime_error("Missing fixture");return s.str();}
struct Fixture final:Transport{
    std::string reply,path;int posts=0;
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected read");}
    std::string post(std::string_view p,std::string_view,std::string_view,std::string_view)override{
        path=p;++posts;return reply;
    }
};
int main(int argc,char** argv){
    if(argc!=2&&argc!=10)return 2;
    auto contract=read(argv[1]);int failures=0;
    auto check=[&](bool ok,std::string_view note){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<note<<"\n";};
    auto invoke=[](WorkspaceActions& ui,std::string_view cmd,const std::vector<std::string>& values,std::string_view proof){
        return ui.invoke(action(cmd),parse_fields(action(cmd),values),{proof,{}});
    };
    auto queue=[&](WorkspaceActions& ui,std::string_view proof,const std::string& limit){
        return invoke(ui,"incident-queue",{limit},proof);
    };
    auto guidance=[](const Json& j,std::string_view id,std::string_view expected){
        for(const auto& item:j.as<Object>().at("incidents").as<Array>()){
            const auto& row=item.as<Object>();
            if(row.at("id").as<std::string>()==id)return row.at("next_steps").as<std::string>()==expected;
        }return false;
    };
    if(argc==10){
        Scope scope{argv[4],argv[5]};CurlTransport tls(argv[2],argv[3]);ConsoleClient c(tls,contract);WorkspaceActions ui(c,tls,scope);
        auto proof=read(argv[6]);std::string cmd=argv[7],id=argv[8],expected=argv[9];
        try{
            if(cmd=="queue")check(guidance(queue(ui,proof,"10"),id,expected),"Actual TLS scoped safety queue guides exact state");
            else if(cmd=="denied"){
                bool denied=false;try{queue(ui,proof,"10");}catch(const std::exception&){denied=true;}
                check(denied,"Actual ordinary or offboarded Staff denied restricted queue");
            }else{
                auto j=invoke(ui,"incident-transition",{id,cmd,expected},proof);
                check(j.as<Object>().at("state").as<std::string>()==expected&&j.as<Object>().at("incident_reference").as<std::string>()==id,"Actual TLS exact safety transition");
            }
        }catch(const std::exception&){check(false,"Actual TLS safety action");}
        return failures?1:0;
    }
    const Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    const std::string id="00000000-0000-4000-8000-000000000011",other="00000000-0000-4000-8000-000000000012";
    Fixture f;ConsoleClient c(f,contract);WorkspaceActions ui(c,f,scope);
    auto row=[](const std::string& id,std::string_view severity,std::string_view state,int rev){
        return "{\"id\":\""+id+"\",\"severity\":\""+std::string(severity)+"\",\"state\":\""+std::string(state)+"\",\"revision\":"+std::to_string(rev)+"}";
    };
    auto list=[](const std::string& rows){return "{\"incidents\":["+rows+"]}";};
    for(const auto& [severity,state,rev,expected]:std::vector<std::tuple<std::string,std::string,int,std::string>>{
        {"critical","reported",0,"triaged"},{"urgent","triaged",1,"escalated"},{"routine","triaged",1,"escalated or resolved"},{"critical","escalated",2,"resolved"}}){
        f.reply=list(row(id,severity,state,rev));
        try{auto q=queue(ui,"proof","1");check(guidance(q,id,expected)&&q.as<Object>().at("note").as<std::string>().find("limit")!=std::string::npos,"Exact lifecycle guidance "+severity+" "+state);}
        catch(...){check(false,"Exact lifecycle guidance "+severity+" "+state);}
    }
    auto rejects=[&](const std::string& reply){
        f.reply=reply;try{queue(ui,"proof","2");return false;}catch(const std::exception&){return true;}
    };
    check(rejects(list(row(id,"critical","resolved",3))),"Resolved incidents not in active queue");
    check(rejects(list(row(id,"unknown","reported",0))),"Unknown severity denied");
    check(rejects(list(row("bad","routine","reported",0))),"Malformed reference denied");
    check(rejects(list(row(id,"critical","reported",0)+","+row(id,"urgent","triaged",1))),"Duplicate reference denied");
    check(rejects(list(row(id,"critical","reported",0)+","+row(other,"urgent","triaged",1)+","+row(id,"routine","reported",0))),"Over-limit response denied");
    check(rejects(list("{\"id\":\""+id+"\",\"severity\":\"critical\",\"state\":\"reported\",\"revision\":0,\"detail\":\"not queue data\"}")),"Narrative and extra fields rejected from queue");
    auto before=f.posts;bool denied=false;try{queue(ui,"proof","101");}catch(...){denied=true;}
    check(denied&&before==f.posts,"Invalid limit sends no request");
    for(const std::string state:{"triaged","conflict","escalation-required"}){
        f.reply="{\"state\":\""+state+"\"}";
        try{auto j=invoke(ui,"incident-transition",{id,"0",state=="escalation-required"?"resolved":"triaged"},"proof");check(j.as<Object>().at("state").as<std::string>()==state&&j.as<Object>().at("incident_reference").as<std::string>()==id,"Typed transition receipt "+state);}
        catch(...){check(false,"Typed transition receipt "+state);}
    }
    f.reply=R"({"state":"resolved"})";denied=false;try{invoke(ui,"incident-transition",{id,"0","triaged"},"proof");}catch(...){denied=true;}
    check(denied,"Contradictory transition response not accepted");
    before=f.posts;denied=false;try{invoke(ui,"incident-transition",{id,"0","reported"},"proof");}catch(...){denied=true;}
    check(denied&&before==f.posts,"Invalid lifecycle target sends no request");
    return failures?1:0;
}
