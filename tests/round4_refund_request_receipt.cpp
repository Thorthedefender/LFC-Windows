// Portable actual WorkspaceActions entry point; existing TEST-only command.
#include "api/workspace_actions.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;

struct Fixture final:Transport{
    std::string reply=R"({"delivery":"responded","result":{"status":"requested"}})",path,body;
    int writes=0;
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected read");}
    std::string post(std::string_view p,std::string_view b,std::string_view,std::string_view)override{
        path=p;body=b;++writes;return reply;
    }
};
const WorkspaceAction& action(){
    auto it=std::find_if(actions().begin(),actions().end(),[](auto& a){return a.command=="desk:refund-request";});
    if(it==actions().end())throw std::runtime_error("Missing action");
    return *it;
}
std::string read(const char* p){std::ifstream f(p);std::ostringstream s;s<<f.rdbuf();if(!f)throw std::runtime_error("Missing contract");return s.str();}
int main(int argc,char** argv){
    if(argc!=2&&argc!=13)return 2;
    auto contract=read(argv[1]);
    const std::string ref="00000000-0000-4000-8000-000000000011",payment="00000000-0000-4000-8000-000000000012",op="00000000-0000-4000-8000-000000000013";
    const Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    int failures=0;auto check=[&](bool ok,std::string_view note){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<note<<"\n";};
    auto submit=[](WorkspaceActions& ui,const std::vector<std::string>& input,std::string_view staff,std::string_view reg){
        const auto& a=action();return ui.invoke(a,parse_fields(a,input),{staff,reg});
    };
    auto exact=[](const Json& j,std::string_view ref_id,std::string_view pay_id,std::string_view op_id,std::int64_t amount,std::string_view state){
        const auto& o=j.as<Object>();
        if(!o.contains("request_reference")||!o.contains("payment_reference")||!o.contains("operation_reference")||!o.contains("submitted_amount_minor")||!o.contains("owning_state")||!o.contains("note"))return false;
        auto p=present(j);
        return o.at("request_reference").as<std::string>()==ref_id&&o.at("payment_reference").as<std::string>()==pay_id&&o.at("operation_reference").as<std::string>()==op_id&&o.at("submitted_amount_minor").as<std::int64_t>()==amount&&o.at("owning_state").as<std::string>()==state&&p.find("not authorization")!=std::string::npos;
    };
    if(argc==13){
        Scope s{argv[4],argv[5]};CurlTransport transport(argv[2],argv[3]);ConsoleClient c(transport,contract);WorkspaceActions ui(c,transport,s);
        auto j=submit(ui,{argv[8],argv[9],argv[11],argv[10]},argv[6],argv[7]);
        check(exact(j,argv[8],argv[9],argv[10],std::stoll(argv[11]),argv[12]),"Actual TLS exact synthetic refund receipt");
        return failures?1:0;
    }
    Fixture f;ConsoleClient c(f,contract);WorkspaceActions ui(c,f,scope);
    const std::vector<std::string> input{ref,payment,"400",op};
    for(const std::string state:{"requested","approved","submitted","settled","conflict","unavailable"}){
        f.reply="{\"delivery\":\"responded\",\"result\":{\"status\":\""+state+"\"}}";
        auto j=submit(ui,input,"fixture","reg");
        check(exact(j,ref,payment,op,400,state),"Exact owning "+state+" receipt");
        if(state=="conflict"||state=="unavailable")check(present(j).find("No new refund request confirmed")!=std::string::npos,"No false request confirmation");
    }
    auto body=parse_json(f.body).as<Object>();
    check(f.path.ends_with("/console/desk")&&body.at("resource").as<std::string>()==ref&&body.at("operation_id").as<std::string>()==op&&body.at("action").as<std::string>()=="refund-request"&&body.at("body").as<Object>().at("payment_id").as<std::string>()==payment,"Dispatch retains exact references");
    for(const std::string delivery:{"pending","unknown","rejected","conflict"}){
        f.reply="{\"delivery\":\""+delivery+"\"}";
        auto j=submit(ui,input,"fixture","reg");auto& o=j.as<Object>();
        check(o.contains("owning_state")&&std::holds_alternative<std::nullptr_t>(o.at("owning_state").value)&&present(j).find("No owning refund state confirmed")!=std::string::npos,"Unconfirmed "+delivery+" not owning success");
    }
    for(const std::string reply:{R"({"delivery":"unknown","result":{"status":"settled"}})",R"({"delivery":"responded"})",R"({"delivery":"responded","result":{"status":"paid"}})",R"({"delivery":"responded","result":{"status":"settled","extra":true}})",R"({"delivery":"other"})"}){
        f.reply=reply;bool denied=false;try{submit(ui,input,"fixture","reg");}catch(const std::exception&){denied=true;}
        check(denied,"Contradictory or unexpected envelope refused");
    }
    for(std::size_t i:{0,1,2,3}){
        auto invalid=input;invalid[i]=i==2?"0":"00000000-0000-1000-8000-000000000001";
        int before=f.writes;bool denied=false;try{submit(ui,invalid,"fixture","reg");}catch(const std::exception&){denied=true;}
        check(denied&&f.writes==before,"Invalid reference or amount never dispatched");
    }
    return failures?1:0;
}
