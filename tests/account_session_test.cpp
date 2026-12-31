#include "../src/account/session.hpp"
#include "../src/account/workspace_exit.hpp"
#include "../src/api/json.hpp"
#include <cassert>
#include <iostream>
#include <future>
#include <condition_variable>
#include <chrono>
#include <thread>
#include <stdexcept>
using namespace lfc;
namespace {
const std::string actor="11111111-1111-4111-8111-111111111111",org="22222222-2222-4222-8222-222222222222",event="33333333-3333-4333-8333-333333333333";
const std::string code(43,'c'),token(43,'t');
constexpr auto start=1760000000LL;
struct Fake final:account::Wire{
    std::string realm="staff",aud="lfc-connector-windows-staff",profile_client="windows-staff",reported_actor=actor;
    std::string lanes=R"(["windows-staff","windows-logistics"])";
    std::int64_t expires=start+1600,remaining=900;
    unsigned logout_calls=0,provider_calls=0;bool fail_logout=false;
    std::string request(bool get,std::string_view path,std::string_view body,std::string_view proof)override{
        if(path.ends_with("/exchange")){
            assert(!get&&proof.empty()&&api::parse_json(body).as<api::Object>().at("code").as<std::string>()==code);
            return api::encode_json(api::Json{api::Object{{"realm",api::Json{realm}},{"audience",api::Json{aud}},{"actor_id",api::Json{actor}},{"access_token",api::Json{token}},{"expires_at",api::Json{expires}}}});
        }
        assert(proof==token);
        if(path.ends_with("/profile")){
            assert(get&&body.empty());return std::string("{\"schema_version\":1,\"client\":\"")+profile_client+"\",\"org\":\""+org+"\",\"event\":\""+event+"\",\"device\":null,\"badge_key\":null,\"fixture_epoch\":"+std::to_string(start)+",\"expires_at\":"+std::to_string(expires)+",\"remaining_bench_seconds\":"+std::to_string(remaining)+",\"lanes\":"+lanes+"}";
        }
        if(path.ends_with("/logout")){++logout_calls;if(fail_logout)throw std::runtime_error("unavailable");return "{\"status\":\"logged-out\"}";}
        ++provider_calls;
        if(path.ends_with("/session-info"))return "{\"actor_id\":\""+reported_actor+"\",\"org_id\":\""+org+"\",\"event_id\":\""+event+"\"}";
        return "{}";
    }
};
struct Blocking final:account::Wire {
    Fake fake;std::mutex lock;std::condition_variable cv;bool entered=false,released=false;
    std::string request(bool get,std::string_view path,std::string_view body,std::string_view proof)override{
        if(path.ends_with("/session-info")){
            std::unique_lock guard(lock);entered=true;cv.notify_all();cv.wait(guard,[&]{return released;});
        }
        return fake.request(get,path,body,proof);
    }
};
template<class F>void denied(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Expected denial");}
}
int main(){
    std::int64_t wall=start,tick=1000;
    assert(account::pairing_format("112345678")&&!account::proof_format("112345678"));
    assert(!account::pairing_format("212345678")&&!account::pairing_format("11234567")&&account::pairing_format(code));
    auto w=std::make_shared<Fake>();auto pair=[&](std::shared_ptr<Fake> f){return account::Session::pair(f,code,[&]{return wall;},[&]{return tick;});};
    auto s=pair(w);assert(s->active()&&s->profile().actor==actor&&s->fixture_clock()==start);
    account::Transport c(s,"console"),l(s,"logistics");auto base="/staff/v1/orgs/"+org+"/events/"+event;
    c.post(base+"/console/session-info","{}",account::bound_proof);l.get(base+"/logistics/dashboard",account::bound_proof);
    assert(w->provider_calls==2);
    denied([&]{c.post(base+"/console/session-info","{}","old-provider-proof");});
    denied([&]{c.post(base+"/console/finance","{}",account::bound_proof);});
    denied([&]{c.post("/owner/v1/windows/whatever","{}",account::bound_proof);});
    denied([&]{l.get(base+"/console/session-info",account::bound_proof);});
    denied([&]{c.post(base+"/console/session-info","{}",account::bound_proof,"reg-leak");});
    denied([&]{c.post("/staff/v1/orgs/"+event+"/events/"+org+"/console/session-info","{}",account::bound_proof);});
    assert(w->provider_calls==2);
    for(auto command:{"hr-roster","hr-personnel-label","hr-shift-review","hr-identity-roster","hr-invite-request","hr-invite-approve","hr-invite-issue","hr-offboard","hr-attendance-roster","hr-attendance-transition","hr-department-roster","hr-department-preview","hr-department-confirm","hr-role-roster","hr-role-preview","hr-role-request","hr-role-review","hr-role-approve","hr-role-commit"})c.post(base+"/console/"+command,"{}",account::bound_proof);
    denied([&]{c.get(base+"/console/hr-roster",account::bound_proof);});
    denied([&]{c.post(base+"/console/hr-roster-other","{}",account::bound_proof);});
    denied([&]{c.post(base+"/console/hr-roster","{}",account::bound_proof,account::bound_proof);});
    denied([&]{c.post("/staff/v1/orgs/"+event+"/events/"+org+"/console/hr-roster","{}",account::bound_proof);});
    denied([&]{c.get(base+"/console/hr-department-roster",account::bound_proof);});
    denied([&]{c.post(base+"/console/hr-department-confirm","{}",account::bound_proof,account::bound_proof);});
    denied([&]{c.post(base+"/console/hr-department-confirm-other","{}",account::bound_proof);});
    denied([&]{c.get(base+"/console/hr-role-roster",account::bound_proof);});
    denied([&]{c.post(base+"/console/hr-role-commit","{}",account::bound_proof,account::bound_proof);});
    denied([&]{c.post(base+"/console/hr-role-commit-other","{}",account::bound_proof);});
    assert(w->provider_calls==21);
    tick+=1000;wall++;assert(s->fixture_clock()==start+1);
    tick--;assert(!s->active());tick+=1000;assert(!s->active());
    denied([&]{c.post(base+"/console/session-info","{}",account::bound_proof);});
    wall=start;tick=1000;s=pair(w);w->fail_logout=true;
    desktop::WorkspaceExit signout;signout.request_signout();
    assert(signout.complete(s->logout())==13&&!s->active()&&w->logout_calls==1);
    account::Transport previous(s,"console");
    denied([&]{previous.post(base+"/console/session-info","{}",account::bound_proof);});
    w=std::make_shared<Fake>();s=pair(w);
    account::Transport next(s,"console");next.post(base+"/console/session-info","{}",account::bound_proof);
    assert(signout.complete(s->logout())==12&&!s->active()&&w->logout_calls==1);
    denied([&]{next.post(base+"/console/session-info","{}",account::bound_proof);});
    denied([&]{previous.post(base+"/console/session-info","{}",account::bound_proof);});
    w=std::make_shared<Fake>();s=pair(w);wall+=1600;assert(!s->active());wall=start;tick=1000;
    w=std::make_shared<Fake>();s=pair(w);tick+=900000;assert(!s->active());tick=1000;
    for(auto mutate:{+[](Fake& f){f.realm="attendee";},+[](Fake& f){f.aud="lfc-connector-android-staff";},
                     +[](Fake& f){f.expires=start+1601;},+[](Fake& f){f.remaining=901;},
                     +[](Fake& f){f.profile_client="owner-windows";},+[](Fake& f){f.lanes=R"(["windows-staff","windows-staff"])";},
                     +[](Fake& f){f.lanes=R"(["windows-staff","windows-offline"])";}}){
        w=std::make_shared<Fake>();mutate(*w);denied([&]{pair(w);});
    }
    w=std::make_shared<Fake>();s=pair(w);w->reported_actor=org;account::Transport misbound(s,"console");
    denied([&]{misbound.post(base+"/console/session-info","{}",account::bound_proof);});assert(!s->active()&&w->logout_calls==1);
    auto blocking=std::make_shared<Blocking>();
    auto concurrent=account::Session::pair(blocking,code,[&]{return wall;},[&]{return tick;});
    account::Transport inflight(concurrent,"console");
    auto request=std::async(std::launch::async,[&]{denied([&]{inflight.post(base+"/console/session-info","{}",account::bound_proof);});});
    {std::unique_lock guard(blocking->lock);blocking->cv.wait(guard,[&]{return blocking->entered;});}
    auto closing=std::async(std::launch::async,[&]{return concurrent->logout();});
    auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(concurrent->active()&&std::chrono::steady_clock::now()<limit)std::this_thread::yield();
    bool cleared=!concurrent->active();
    {std::lock_guard guard(blocking->lock);blocking->released=true;blocking->cv.notify_all();}
    request.get();assert(closing.get()&&cleared&&blocking->fake.logout_calls==1);
    denied([&]{inflight.post(base+"/console/session-info","{}",account::bound_proof);});
    std::cout<<"Windows account session profile, proof, realm, route, actor, time and logout denial passed.\n";
}
