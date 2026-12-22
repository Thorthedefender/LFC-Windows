#include "api/session.hpp"
#include "api/json.hpp"
#include "api/session_controller.hpp"
#include <cassert>
#include <fstream>
#include <sstream>

int main(int argc,char** argv){
    assert(argc==7);
    for(auto malformed:{"{\"a\":1,\"a\":2}","[01]","{\"a\":1.2}","\"\\uD800\""}){
        bool rejected=false;try{lfc::api::parse_json(malformed);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    }
    std::ifstream stream(argv[5]);std::ostringstream buf;buf<<stream.rdbuf();
    auto proof=buf.str();
    lfc::api::CurlTransport transport(argv[1],argv[4]);
    lfc::api::Scope scope{argv[2],argv[3]};
    auto context=lfc::api::fetch_session(transport,scope,proof,1000);
    assert(context.scope.event==scope.event&&context.active(1000)&&!context.active(context.expires));
    assert(context.hints.contains("staff.shift.read")&&context.role=="fixture-admin");
    lfc::desktop::Workspace workspace;lfc::desktop::SessionController controller(transport,workspace);
    assert(!workspace.controls()[0].enabled);
    assert(controller.refresh(scope,proof,1000)&&workspace.controls()[0].enabled);
    assert(workspace.route(lfc::presentation::Route::operations));
    assert(!controller.current(context.expires)&&!workspace.controls()[0].enabled);
    assert(!controller.refresh({scope.org,argv[6]},proof,1000)&&!workspace.controls()[0].enabled);
    bool denied=false;try{lfc::api::fetch_session(transport,{scope.org,argv[6]},proof,1000);}catch(const std::exception&){denied=true;}assert(denied);
    bool expired=false;try{lfc::api::fetch_session(transport,scope,proof,5000);}catch(const std::exception&){expired=true;}assert(expired);
    bool untrusted=false;try{lfc::api::CurlTransport wrong(argv[1],"/no/such/test-ca.pem");lfc::api::fetch_session(wrong,scope,proof,1000);}catch(const std::exception&){untrusted=true;}assert(untrusted);
}
