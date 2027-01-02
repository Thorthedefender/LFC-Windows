// Portable entry point for the normal Windows Staff equipment operations.
#include "api/workspace_actions.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
const WorkspaceAction& action(bool checkout){
    auto i=std::find_if(actions().begin(),actions().end(),[&](const auto& a){return a.command==(checkout?"logistics:equipment-checkout":"logistics:equipment-return");});
    if(i==actions().end())throw std::runtime_error("Missing equipment action");
    return *i;
}
std::string read(const char* p){std::ifstream f(p);std::ostringstream s;s<<f.rdbuf();if(!f)throw std::runtime_error("Missing fixture");return s.str();}
struct Fixture final:Transport{
    std::string reply,path,body;int posts=0;bool lost=false;
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected read");}
    std::string post(std::string_view p,std::string_view b,std::string_view,std::string_view)override{
        path=p;body=b;++posts;if(lost)throw std::runtime_error("Lost response");return reply;
    }
};
struct Delivery final:Transport{
    Transport& base;std::string mode;int posts=0;
    explicit Delivery(Transport& t):base(t){}
    std::string get(std::string_view p,std::string_view s)override{return base.get(p,s);}
    std::string post(std::string_view p,std::string_view b,std::string_view s,std::string_view r)override{
        ++posts;auto reply=base.post(p,b,s,r);
        if(mode=="drop")throw std::runtime_error("Response lost after owning commit");
        if(mode=="malformed")return R"({"state":"returned","unexpected":"not a valid receipt"})";
        return reply;
    }
};
int main(int argc,char** argv){
    if(argc!=2&&argc!=13)return 2;
    auto contract=read(argv[1]);int failures=0;
    auto check=[&](bool ok,std::string_view note){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<note<<"\n";};
    auto run=[&](WorkspaceActions& ui,bool checkout,const std::vector<std::string>& args,std::string_view proof,std::string_view delivery,std::string_view status){
        try{
            auto j=ui.invoke(action(checkout),parse_fields(action(checkout),args),{proof,{}});
            auto& o=j.as<Object>();auto text=present(j);
            bool exact=o.at("loan_reference").as<std::string>()==args[0]&&o.at("delivery").as<std::string>()==delivery&&
                (status.empty()?std::holds_alternative<std::nullptr_t>(o.at("owning_state").value):o.at("owning_state").as<std::string>()==status);
            if(checkout)exact=exact&&o.at("item_reference").as<std::string>()==args[1]&&o.at("membership_reference").as<std::string>()==args[2]&&
                o.at("quantity").as<std::int64_t>()==std::stoll(args[3]);
            return exact&&text.find("exact")!=std::string::npos&&
                (status.empty()?text.find("No owning equipment state confirmed")!=std::string::npos:
                (checkout&&status=="returned"?text.find("No new checkout")!=std::string::npos:true));
        }catch(const std::exception&){return false;}
    };
    if(argc==13){
        Scope scope{argv[4],argv[5]};CurlTransport tls(argv[2],argv[3]);Delivery transport(tls);ConsoleClient c(transport,contract);WorkspaceActions ui(c,transport,scope);
        auto proof=read(argv[6]);bool checkout=std::string_view(argv[7])=="checkout";std::vector<std::string> args{argv[8]};
        if(checkout)args.insert(args.end(),{argv[9],argv[10],argv[11]});
        auto expected=std::string_view(argv[12]);if(expected=="drop"||expected=="malformed")transport.mode=expected;
        check(run(ui,checkout,args,proof,transport.mode.empty()?"responded":"unknown",transport.mode.empty()?expected:"")&&transport.posts==1,
              "Actual TLS exact equipment acknowledgement, one submission");
        return failures?1:0;
    }
    const Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    const std::vector<std::string> args{"00000000-0000-4000-8000-000000000011","00000000-0000-4000-8000-000000000012","00000000-0000-4000-8000-000000000013","2"};
    Fixture f;ConsoleClient c(f,contract);WorkspaceActions ui(c,f,scope);
    for(const std::string status:{"checked-out","returned"}){
        f.reply="{\"state\":\""+status+"\"}";
        check(run(ui,true,args,"test","responded",status),"Exact checkout "+status);
    }
    check(f.path.ends_with("/logistics/equipment-checkout")&&encode_json(Json{parse_fields(action(true),args)})==f.body,"Exact original checkout body");
    f.reply=R"({"state":"returned"})";
    check(run(ui,false,{args[0]},"test","responded","returned"),"Exact return confirmation");
    for(const std::string reply:{R"({"state":"approved"})",R"({"state":"checked-out","extra":true})",R"({"state":true})","not-json","{}"}){
        f.reply=reply;check(run(ui,true,args,"test","unknown",""),"Malformed checkout cannot confirm new loan");
    }
    f.reply=R"({"state":"checked-out"})";
    check(run(ui,false,{args[0]},"test","unknown",""),"Contradictory return cannot confirm returned");
    f.lost=true;auto before=f.posts;
    check(run(ui,true,args,"test","unknown","")&&f.posts==before+1,"Lost checkout preserves exact request without automatic retry");
    check(run(ui,false,{args[0]},"test","unknown",""),"Lost return preserves exact loan");
    for(auto invalid:{std::vector<std::string>{"bad",args[1],args[2],"2"},{args[0],"bad",args[2],"2"},{args[0],args[1],"bad","2"},{args[0],args[1],args[2],"0"},{args[0],args[1],args[2],"10001"}}){
        before=f.posts;bool denied=false;try{ui.invoke(action(true),parse_fields(action(true),invalid),{"test",{}});}catch(const std::exception&){denied=true;}
        check(denied&&before==f.posts,"Invalid checkout denied locally");
    }
    before=f.posts;bool denied=false;try{ui.invoke(action(false),parse_fields(action(false),{"bad"}),{"test",{}});}catch(const std::exception&){denied=true;}
    check(denied&&before==f.posts,"Invalid return denied locally");
    return failures?1:0;
}
