#include "session.hpp"
#include "../api/json.hpp"
#include "../bench/bench_routes.hpp"
#include <algorithm>
#include <stdexcept>

namespace lfc::account {
namespace {
constexpr std::string_view base="/connection/v1/windows-staff/";
[[noreturn]] void deny(){throw std::runtime_error("Verified staff account request denied or unavailable");}
bool hex(std::string_view value,std::size_t size){return value.size()==size&&std::all_of(value.begin(),value.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
bool uuid(std::string_view v){
    if(v.size()!=36||v[14]!='4'||std::string_view("89ab").find(v[19])==std::string_view::npos)return false;
    for(std::size_t i=0;i<v.size();++i){if(i==8||i==13||i==18||i==23){if(v[i]!='-')return false;}else if(!hex(v.substr(i,1),1))return false;}return true;
}
std::string lane(std::string_view role){
    if(role=="console")return "windows-staff";
    if(role=="logistics")return "windows-logistics";
    if(role=="offline")return "windows-offline";
    deny();
}
std::string optional_text(const api::Object& row,const char* name){
    auto& value=row.at(name).value;
    if(std::holds_alternative<std::nullptr_t>(value))return {};
    auto text=std::get<std::string>(value);if(text.empty())deny();return text;
}
struct Wipe {std::string text;~Wipe(){erase(text);}};
}
bool proof_format(std::string_view v)noexcept{
    return v.size()==43&&std::all_of(v.begin(),v.end(),[](char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_';});
}
bool pairing_format(std::string_view v)noexcept{
    return proof_format(v)||(v.size()==9&&v.front()=='1'&&
        std::all_of(v.begin()+1,v.end(),[](char c){return c>='0'&&c<='9';}));
}
void erase(std::string& value)noexcept{volatile char* bytes=value.data();for(std::size_t i=0;i<value.size();++i)bytes[i]=0;value.clear();}
Session::Session(std::shared_ptr<Wire> wire,Clock wall,Clock tick):wire_(std::move(wire)),wall_(std::move(wall)),tick_(std::move(tick)){
    if(!wire_||!wall_||!tick_)deny();
}
Session::~Session(){erase(token_);}
std::shared_ptr<Session> Session::pair(std::shared_ptr<Wire> wire,std::string_view code,Clock wall,Clock tick){
    if(!pairing_format(code))deny();
    auto out=std::shared_ptr<Session>(new Session(std::move(wire),std::move(wall),std::move(tick)));
    try{out->exchange(code);return out;}catch(...){out->logout();throw;}
}
void Session::exchange(std::string_view code){
    const auto wall_start=wall_(),tick_start=tick_();
    if(wall_start<=0||wall_start>4102444800LL||tick_start<0||tick_start>9007199250000000LL)deny();
    Wipe body{std::string("{\"code\":\"")+std::string(code)+"\"}"};
    Wipe raw{wire_->request(false,std::string(base)+"exchange",body.text,{})};
    auto response=api::parse_json(raw.text);auto& row=std::get<api::Object>(response.value);
    if(row.size()!=5||row.at("realm").as<std::string>()!="staff"||row.at("audience").as<std::string>()!="lfc-connector-windows-staff")deny();
    profile_.actor=row.at("actor_id").as<std::string>();
    token_=std::move(std::get<std::string>(row.at("access_token").value));
    profile_.expires=row.at("expires_at").as<std::int64_t>();
    if(!uuid(profile_.actor)||!proof_format(token_)||profile_.expires<=wall_start||profile_.expires-wall_start>1600)deny();
    auto metadata=api::parse_json(wire_->request(true,std::string(base)+"profile",{},token_));
    const auto& p=metadata.as<api::Object>();
    if(p.size()!=10||p.at("schema_version").as<std::int64_t>()!=1||p.at("client").as<std::string>()!="windows-staff"
       ||p.at("expires_at").as<std::int64_t>()!=profile_.expires)deny();
    profile_.scope={p.at("org").as<std::string>(),p.at("event").as<std::string>()};
    profile_.device=optional_text(p,"device");profile_.badge_key=optional_text(p,"badge_key");profile_.trust_fingerprint=wire_->trust_fingerprint();
    if(!profile_.trust_fingerprint.empty()&&!hex(profile_.trust_fingerprint,64))deny();
    if(!uuid(profile_.scope.org)||!uuid(profile_.scope.event)||(!profile_.device.empty()&&!uuid(profile_.device))
       ||(!profile_.badge_key.empty()&&!hex(profile_.badge_key,64)))deny();
    for(const auto& item:p.at("lanes").as<api::Array>()){
        const auto& value=item.as<std::string>();
        if(!std::set<std::string_view>{"windows-staff","windows-logistics","windows-offline","android-attendee","staff-public","website-public"}.contains(value)
           ||!profile_.lanes.insert(value).second)deny();
    }
    if(!profile_.lanes.contains("windows-staff")||(profile_.lanes.contains("windows-offline")!=!profile_.device.empty()))deny();
    profile_.fixture_epoch=p.at("fixture_epoch").as<std::int64_t>();
    auto remaining=p.at("remaining_bench_seconds").as<std::int64_t>();
    last_wall_=wall_();last_tick_=tick_();fixture_tick_=last_tick_;
    if(profile_.fixture_epoch<=0||profile_.fixture_epoch>4102444800LL||remaining<1||remaining>900||
       last_wall_<wall_start||last_tick_<tick_start||last_wall_>=profile_.expires||last_tick_-tick_start>=remaining*1000)deny();
    deadline_=tick_start+std::min(remaining,profile_.expires-wall_start)*1000;
    if(!active())deny();
}
bool Session::active_locked(){
    if(token_.empty())return false;
    auto wall=wall_(),tick=tick_();
    if(wall<last_wall_||tick<last_tick_||wall>=profile_.expires||tick>=deadline_){erase(token_);return false;}
    last_wall_=wall;last_tick_=tick;return true;
}
bool Session::active(){std::lock_guard guard(mutex_);return active_locked();}
std::int64_t Session::fixture_clock(){std::lock_guard guard(mutex_);if(!active_locked())deny();return profile_.fixture_epoch+(last_tick_-fixture_tick_)/1000;}
bool Session::logout()noexcept{
    try{
        Wipe current;
        {std::lock_guard guard(mutex_);current.text=std::move(token_);erase(token_);}
        if(!proof_format(current.text))return false;
        std::lock_guard request_guard(request_mutex_);
        auto response=api::parse_json(wire_->request(false,std::string(base)+"logout","{}",current.text));
        const auto& row=response.as<api::Object>();return row.size()==1&&row.at("status").as<std::string>()=="logged-out";
    }catch(...){return false;}
}
std::string Session::provider(std::string_view role,bool get,std::string_view path,std::string_view body,std::string_view staff,std::string_view registration){
    const auto target=lane(role);
    if(staff!=bound_proof||(!registration.empty()&&registration!=bound_proof)||!profile_.lanes.contains(target))deny();
    bench::Profile scope{};scope.audience="staff-windows";scope.org=profile_.scope.org;scope.event=profile_.scope.event;scope.device=profile_.device;scope.ports.emplace(role,1);
    const auto hr_prefix="/staff/v1/orgs/"+scope.org+"/events/"+scope.event+"/console/";
    const bool hr=role=="console"&&!get&&registration.empty()&&(path==hr_prefix+"hr-roster"||path==hr_prefix+"hr-personnel-label"||path==hr_prefix+"hr-shift-review"||path==hr_prefix+"hr-identity-roster"||path==hr_prefix+"hr-invite-request"||path==hr_prefix+"hr-invite-approve"||path==hr_prefix+"hr-invite-issue"||path==hr_prefix+"hr-offboard"||path==hr_prefix+"hr-attendance-roster"||path==hr_prefix+"hr-attendance-transition"||path==hr_prefix+"hr-department-roster"||path==hr_prefix+"hr-department-preview"||path==hr_prefix+"hr-department-confirm"||path==hr_prefix+"hr-role-roster"||path==hr_prefix+"hr-role-preview"||path==hr_prefix+"hr-role-request"||path==hr_prefix+"hr-role-review"||path==hr_prefix+"hr-role-approve"||path==hr_prefix+"hr-role-commit");
    if((!hr&&!bench::permitted(scope,role,get,path,staff,registration))||(get?!body.empty():body.empty()||body.size()>32768))deny();
    const auto command=path.substr(path.rfind('/')+1);
    const bool paired=role=="offline"||(role=="console"&&(command=="desk"||command=="finance"||command=="vendor-verify"));
    if(paired!=!registration.empty()||(paired&&!profile_.paired_available()))deny();
    std::unique_lock request_guard(request_mutex_);
    Wipe current;
    {std::lock_guard guard(mutex_);if(!active_locked())deny();current.text=token_;}
    auto response=wire_->request(get,std::string(base)+"provider/"+target+std::string(path),body,current.text);
    if(!active()){erase(response);deny();}
    if(role=="console"&&command=="session-info"){
        const auto parsed=api::parse_json(response);
        const auto& fields=parsed.as<api::Object>();
        if(fields.at("actor_id").as<std::string>()!=profile_.actor||fields.at("org_id").as<std::string>()!=profile_.scope.org
           ||fields.at("event_id").as<std::string>()!=profile_.scope.event){request_guard.unlock();logout();deny();}
    }
    return response;
}
Transport::Transport(std::shared_ptr<Session> session,std::string role):session_(std::move(session)),role_(std::move(role)){
    if(!session_||!session_->profile().lanes.contains(lane(role_)))deny();
}
std::string Transport::get(std::string_view path,std::string_view proof){return session_->provider(role_,true,path,{},proof);}
std::string Transport::post(std::string_view path,std::string_view body,std::string_view proof,std::string_view registration){return session_->provider(role_,false,path,body,proof,registration);}
}
