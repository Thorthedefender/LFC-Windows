// Exercise the portable entry point used by the ordinary Staff workspace.
#include "api/workspace_actions.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
const WorkspaceAction& action(){
    auto i=std::find_if(actions().begin(),actions().end(),[](const auto& a){return a.command=="desk:checkin";});
    if(i==actions().end())throw std::runtime_error("Missing check-in");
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
struct DropReply final:Transport{
    Transport& base;int posts=0;bool lost=false;
    explicit DropReply(Transport& t):base(t){}
    std::string get(std::string_view p,std::string_view s)override{return base.get(p,s);}
    std::string post(std::string_view p,std::string_view b,std::string_view s,std::string_view r)override{
        ++posts;auto reply=base.post(p,b,s,r);if(lost)throw std::runtime_error("Lost response after owning call");return reply;
    }
};
int main(int argc,char** argv){
    if(argc!=2&&argc!=12)return 2;
    auto contract=read(argv[1]);
    int failures=0;auto check=[&](bool ok,std::string_view note){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<note<<"\n";};
    auto run=[&](WorkspaceActions& ui,const std::string& scan,const std::string& credential,const std::string& op,std::string_view staff,std::string_view reg,std::string_view delivery,std::string_view state){
        try{
            auto j=ui.invoke(action(),parse_fields(action(),{scan,credential,op}),{staff,reg});const auto& o=j.as<Object>();
            auto text=present(j);
            return o.size()==5&&o.at("scan_reference").as<std::string>()==scan&&o.at("operation_reference").as<std::string>()==op&&o.at("delivery").as<std::string>()==delivery&&
                (state.empty()?std::holds_alternative<std::nullptr_t>(o.at("owning_state").value):o.at("owning_state").as<std::string>()==state)&&
                text.find(credential)==std::string::npos&&text.find("same scan")!=std::string::npos&&
                (state=="confirmed"?text.find("recorded confirmation")!=std::string::npos:
                 state=="already-confirmed"?text.find("No new admission")!=std::string::npos:
                 text.find("No new admission confirmed")!=std::string::npos);
        }catch(const std::exception&){return false;}
    };
    if(argc==12){
        Scope scope{argv[4],argv[5]};CurlTransport tls(argv[2],argv[3]);DropReply transport(tls);ConsoleClient c(transport,contract);WorkspaceActions ui(c,transport,scope);
        auto proof=read(argv[6]),reg=read(argv[7]),credential=read(argv[8]);auto expected=std::string_view(argv[11]);
        transport.lost=expected=="drop";
        check(run(ui,argv[9],credential,argv[10],proof,reg,transport.lost?"unknown":"responded",transport.lost?"":expected)&&transport.posts==1,"Actual TLS exact admission receipt without duplicate submission");
        return failures?1:0;
    }
    const Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    const std::string scan="00000000-0000-4000-8000-000000000011",op="00000000-0000-4000-8000-000000000013",credential="LFCB1.synthetic-test-only";
    Fixture f;ConsoleClient c(f,contract);WorkspaceActions ui(c,f,scope);
    for(const std::string state:{"confirmed","already-confirmed","invalid","revoked-or-unknown","not-admissible","conflict","unavailable"}){
        f.reply="{\"delivery\":\"responded\",\"result\":{\"status\":\""+state+"\"}}";
        check(run(ui,scan,credential,op,"fixture","reg","responded",state),"Exact owning "+state+" receipt");
    }
    auto b=parse_json(f.body).as<Object>();
    check(f.path.ends_with("/console/desk")&&b.at("resource").as<std::string>()==scan&&b.at("operation_id").as<std::string>()==op&&b.at("body").as<Object>().at("credential").as<std::string>()==credential,"Exact scope and check-in identities forwarded");
    for(const std::string delivery:{"pending","unknown","rejected","conflict"}){
        f.reply="{\"delivery\":\""+delivery+"\"}";check(run(ui,scan,credential,op,"fixture","reg",delivery,""),"Unconfirmed "+delivery+" is not admission");
    }
    for(const std::string reply:{R"({"delivery":"unknown","result":{"status":"confirmed"}})",R"({"delivery":"responded"})",R"({"delivery":"responded","result":{"status":"approved"}})",R"({"delivery":"responded","result":{"status":"confirmed","extra":true}})",R"({"delivery":"other"})","not-json"}){
        f.reply=reply;check(run(ui,scan,credential,op,"fixture","reg","unknown",""),"Malformed reply retains exact references without false admission");
    }
    f.lost=true;int before=f.posts;check(run(ui,scan,credential,op,"fixture","reg","unknown","")&&f.posts==before+1,"Lost reply retains both identities without automatic retry");
    for(auto fields:std::vector<std::vector<std::string>>{{"bogus",credential,op},{scan,credential,"bogus"},{scan,std::string(2049,'x'),op}}){
        before=f.posts;bool denied=false;try{ui.invoke(action(),parse_fields(action(),fields),{"fixture","reg"});}catch(const std::exception&){denied=true;}
        check(denied&&f.posts==before,"Invalid scan inputs held before dispatch");
    }
    return failures?1:0;
}
