// Portable UI adapter, exact synthetic local Staff application receipts.
#include "api/workspace_actions.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
struct Fixture final:Transport{
    std::string reply=R"({"state":"pending"})",path,body;
    int writes=0;
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected read");}
    std::string post(std::string_view p,std::string_view b,std::string_view,std::string_view)override{
        path=p;body=b;++writes;return reply;
    }
};
const WorkspaceAction& action(std::string_view command){
    auto it=std::find_if(actions().begin(),actions().end(),[&](auto& a){return a.command==command;});
    if(it==actions().end())throw std::runtime_error("No application action");
    return *it;
}
std::string read(const char* p){std::ifstream f(p);std::ostringstream s;s<<f.rdbuf();if(!f)throw std::runtime_error("Missing contract");return s.str();}
int main(int argc,char** argv){
    if(argc!=2&&argc!=11)return 2;
    auto contract=read(argv[1]);
    const std::string panel="00000000-0000-4000-8000-000000000011",vendor="00000000-0000-4000-8000-000000000012",pool="00000000-0000-4000-8000-000000000013";
    const Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    int failures=0;auto check=[&](bool ok,std::string_view note){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<note<<"\n";};
    auto submit=[](WorkspaceActions& ui,std::string_view command,const std::vector<std::string>& values,std::string_view proof){
        auto& a=action(command);return present(ui.invoke(a,parse_fields(a,values),{proof,{}}));
    };
    auto exact=[](const std::string& s,const std::string& id,std::string_view state,std::string_view note){
        return s.find(id)!=std::string::npos&&s.find(state)!=std::string::npos&&s.find(note)!=std::string::npos;
    };
    if(argc==11){
        Scope s{argv[4],argv[5]};CurlTransport transport(argv[2],argv[3]);
        ConsoleClient client(transport,contract);WorkspaceActions ui(client,transport,s);
        const std::string expected=argv[10];
        auto p=submit(ui,"panel-apply",{argv[7],"Synthetic panel","Fixture only","60"},argv[6]);
        auto v=submit(ui,"vendor-apply",{argv[8],argv[9],"Synthetic booth","artist","1"},argv[6]);
        check(exact(p,argv[7],expected,"not a scheduled panel"),"Actual Staff TLS panel receipt");
        check(exact(v,argv[8],expected,"not a payment or booth confirmation"),"Actual Staff TLS vendor receipt");
        if(expected=="approved"){
            bool denied=false;try{submit(ui,"panel-apply",{argv[7],"Changed panel","Fixture only","60"},argv[6]);}catch(const std::exception&){denied=true;}
            check(denied,"Changed closed panel refused");
            auto changed=submit(ui,"vendor-apply",{argv[8],argv[9],"Synthetic booth","artist","2"},argv[6]);
            check(exact(changed,argv[8],"unavailable","No new submission confirmed"),"Changed closed vendor explicitly unavailable");
        }
        return failures?1:0;
    }
    Fixture f;ConsoleClient c(f,contract);WorkspaceActions ui(c,f,scope);
    auto p=submit(ui,"panel-apply",{panel,"Synthetic panel","Fixture only","60"},"fixture");
    check(exact(p,panel,"pending","not a scheduled panel")&&f.path.ends_with("/panel-apply"),"Panel receipt ties status to exact reference");
    f.reply=R"({"state":"approved"})";
    auto v=submit(ui,"vendor-apply",{vendor,pool,"Synthetic booth","artist","1"},"fixture");
    check(exact(v,vendor,"approved","not a payment or booth confirmation"),"Vendor receipt preserves exact reference, not settlement");
    f.reply=R"({"state":"conflict"})";
    check(exact(submit(ui,"vendor-apply",{vendor,pool,"Changed booth","artist","1"},"fixture"),vendor,"conflict","No new submission confirmed"),"Conflict is not a successful new submission");
    int before=f.writes;bool denied=false;
    try{submit(ui,"panel-apply",{"invalid","Synthetic panel","Fixture only","60"},"fixture");}catch(const std::exception&){denied=true;}
    check(denied&&f.writes==before,"Invalid application reference never dispatched");
    f.reply=R"({"state":"paid"})";denied=false;
    try{submit(ui,"vendor-apply",{vendor,pool,"Synthetic booth","artist","1"},"fixture");}catch(const std::exception&){denied=true;}
    check(denied,"Invalid owning status never rendered as success");
    f.reply=R"({"state":"pending","extra":true})";denied=false;
    try{submit(ui,"panel-apply",{panel,"Synthetic panel","Fixture only","60"},"fixture");}catch(const std::exception&){denied=true;}
    check(denied,"Invalid owning result shape denied");
    return failures?1:0;
}
