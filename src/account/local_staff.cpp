#include "local_staff.hpp"
#include <algorithm>
#include <chrono>
#include <regex>
#include <stdexcept>

namespace lfc::account {
namespace {
constexpr std::string_view base="/connection/v1/windows-staff/local-account/";
[[noreturn]] void deny(){throw std::runtime_error("Verified local Staff account request denied or unavailable");}
struct Wipe {std::string text;~Wipe(){erase(text);}};
struct FieldsWipe{
    api::Object& fields;
    ~FieldsWipe(){for(auto& [key,value]:fields){(void)key;if(auto* s=std::get_if<std::string>(&value.value))erase(*s);}}
};
const std::string& text(const api::Object& row,const char* key){return row.at(key).as<std::string>();}
std::int64_t number(const api::Object& row,const char* key){return row.at(key).as<std::int64_t>();}
bool match(const std::string& value,const char* expression){return std::regex_match(value,std::regex(expression));}
std::string id(const api::Object& row,const char* key){
    auto s=text(row,key);if(!match(s,"[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}"))deny();return s;
}
void exact(const api::Object& row,std::initializer_list<const char*> keys){
    if(row.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](auto k){return !row.contains(k);}))deny();
}
bool role(const std::string& v){return v=="volunteer"||v=="registration-desk"||v=="badge-operator";}
bool boolean(const api::Object& row,const char* key){return row.at(key).as<bool>();}
bool passphrase(const std::string& s){
    if(s.size()<15||s.size()>512)return false;
    return std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});
}
bool code(const std::string& s){return match(s,"[0-9]{6}");}
std::string timestamp(const api::Object& r,const char* field){
    auto s=text(r,field);
    if(!match(s,"[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}\\.[0-9]{3}Z"))deny();
    if(!std::chrono::year_month_day(std::chrono::year(std::stoi(s.substr(0,4))),
        std::chrono::month(static_cast<unsigned>(std::stoi(s.substr(5,2)))),std::chrono::day(static_cast<unsigned>(std::stoi(s.substr(8,2))))).ok()
       ||s.starts_with("0000")||std::stoi(s.substr(11,2))>23||std::stoi(s.substr(14,2))>59||std::stoi(s.substr(17,2))>59)deny();
    return s;
}
bool same(const api::Shift& a,const api::Shift& b){
    return a.id==b.id&&a.department==b.department&&a.name==b.name&&a.starts==b.starts&&a.ends==b.ends&&a.capacity==b.capacity;
}
}
LocalStaff::LocalStaff(std::shared_ptr<Wire> wire,Clock wall,Clock tick):
    wire_(std::move(wire)),wall_(std::move(wall)),tick_(std::move(tick)){if(!wire_||!wall_||!tick_)deny();}
LocalStaff::~LocalStaff(){erase(token_);}
api::Json LocalStaff::call(std::string_view route,api::Object fields,bool unauth,bool get,bool recovery){
    FieldsWipe cleanup{fields};
    // Avoid extra password/OTP copies in the structured encoder.
    api::Json request{std::move(fields)};
    auto& body_fields=std::get<api::Object>(request.value);FieldsWipe clean_request{body_fields};
    Wipe body{get?std::string{}:api::encode_json(request)};
    if(body.text.size()>4096)deny();
    Wipe raw{wire_->request(get,std::string(recovery?"/connection/v1/windows-staff/local-recovery/":base)+std::string(route),body.text,unauth?std::string_view{}:std::string_view(token_))};
    return api::parse_json(raw.text);
}
void LocalStaff::status(){
    const auto result=call("status",{},true,true);const auto& r=result.as<api::Object>();
    exact(r,{"profile","client","realm","account_login","invitation_only","mfa","scope","session_persistent","production_authorized"});
    if(text(r,"profile")!="synthetic-test"||text(r,"client")!="windows-staff"||text(r,"realm")!="staff"||
       !boolean(r,"account_login")||!boolean(r,"invitation_only")||text(r,"mfa")!="totp"||
       boolean(r,"session_persistent")||boolean(r,"production_authorized"))deny();
    const auto& scope=r.at("scope").as<api::Object>();exact(scope,{"org","event"});profile_.scope={id(scope,"org"),id(scope,"event")};
}
void LocalStaff::accept(api::Object& row,bool initial){
    if(initial){
        if(row.size()!=12||!row.contains("access_token"))deny();
        token_=std::move(std::get<std::string>(row.at("access_token").value));row.erase("access_token");
        if(!proof_format(token_))deny();
    }
    exact(row,{"actor_id","handle","client","realm","org","event","role","staff_mfa","scope_hints","expires_at_epoch","remaining_seconds"});
    auto a=id(row,"actor_id"),h=text(row,"handle"),r=text(row,"role");
    if(text(row,"client")!="windows-staff"||text(row,"realm")!="staff"||id(row,"org")!=profile_.scope.org||
       id(row,"event")!=profile_.scope.event||!boolean(row,"staff_mfa")||!role(r)||!match(h,"test-[a-z0-9][a-z0-9._-]{2,31}"))deny();
    std::set<std::string> hints;const auto& list=row.at("scope_hints").as<api::Array>();
    if(list.size()>128)deny();
    for(const auto& item:list){auto v=item.as<std::string>();if(!match(v,"[a-z][a-z0-9.-]{1,99}")||!hints.insert(v).second)deny();}
    const auto now=wall_(),tick=tick_(),limit=number(row,"expires_at_epoch"),remaining=number(row,"remaining_seconds");
    if(now<=0||now>4102444800LL||tick<0||tick>9007199250000000LL||limit<=now||limit-now>905||remaining<1||remaining>900)deny();
    auto deadline=tick+std::min(remaining,limit-now)*1000;
    if(initial){profile_.actor=a;profile_.handle=h;profile_.role=r;profile_.hints=std::move(hints);profile_.expires=limit;deadline_=deadline;}
    else{
        if(a!=profile_.actor||h!=profile_.handle||r!=profile_.role||hints!=profile_.hints||limit!=profile_.expires||now<wall_last_||tick<tick_last_)deny();
        deadline_=std::min(deadline_,deadline);
    }
    wall_last_=now;tick_last_=tick;if(!active_locked())deny();
}
std::shared_ptr<LocalStaff> LocalStaff::login(std::shared_ptr<Wire> wire,std::string handle,std::string password,std::string otp,Clock wall,Clock tick){
    Wipe p{std::move(password)},m{std::move(otp)};
    std::transform(handle.begin(),handle.end(),handle.begin(),[](unsigned char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):static_cast<char>(c);});
    if(!match(handle,"test-[a-z0-9][a-z0-9._-]{2,31}")||!passphrase(p.text)||!code(m.text))deny();
    auto result=std::shared_ptr<LocalStaff>(new LocalStaff(std::move(wire),std::move(wall),std::move(tick)));
    try{
        result->status();
        api::Object fields;fields.emplace("handle",api::Json{handle});
        fields.emplace("password",api::Json{std::move(p.text)});fields.emplace("otp",api::Json{std::move(m.text)});
        auto response=result->call("login",std::move(fields),true);
        auto& row=std::get<api::Object>(response.value);FieldsWipe wipe{row};
        result->accept(row,true);
        if(result->profile_.handle!=handle)deny();
        result->verify_locked();return result;
    }catch(...){result->logout();throw;}
}
void LocalStaff::recovery_status(){
    const auto result=call("status",{},true,true,true);const auto& r=result.as<api::Object>();
    exact(r,{"profile","client","realm","contract_sha256","scope","mfa","mfa_reset","production_authorized"});
    if(text(r,"profile")!="synthetic-test"||text(r,"client")!="windows-staff"||text(r,"realm")!="staff"||
       text(r,"contract_sha256")!="973af2af24e53a80f518fb2d9186def4fde897fe1670a1acc8f2c9cd8bc472f0"||
       text(r,"mfa")!="totp"||boolean(r,"mfa_reset")||boolean(r,"production_authorized"))deny();
    const auto& scope=r.at("scope").as<api::Object>();exact(scope,{"org","event"});
    if(id(scope,"org")!=profile_.scope.org||id(scope,"event")!=profile_.scope.event)deny();
}
std::string LocalStaff::issue_recovery(std::string current,std::string otp){
    Wipe p{std::move(current)},m{std::move(otp)};
    std::lock_guard lock(mutex_);verify_locked();recovery_status();
    if(!passphrase(p.text)||!code(m.text))deny();
    api::Object fields;fields.emplace("current_password",api::Json{std::move(p.text)});fields.emplace("otp",api::Json{std::move(m.text)});
    auto response=call("issue",std::move(fields),false,false,true);auto& r=std::get<api::Object>(response.value);FieldsWipe wipe{r};
    exact(r,{"client","recovery_code","expires_at_epoch"});
    auto now=wall_(),expires=number(r,"expires_at_epoch");
    if(!active_locked()||text(r,"client")!="windows-staff"||!proof_format(text(r,"recovery_code"))||expires<=now||expires-now>86405)deny();
    return std::move(std::get<std::string>(r.at("recovery_code").value));
}
void LocalStaff::recover(std::shared_ptr<Wire> wire,std::string handle,std::string recovery_code,std::string next,std::string otp,Clock wall,Clock tick){
    Wipe r{std::move(recovery_code)},p{std::move(next)},m{std::move(otp)};
    std::transform(handle.begin(),handle.end(),handle.begin(),[](unsigned char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):static_cast<char>(c);});
    if(!match(handle,"test-[a-z0-9][a-z0-9._-]{2,31}")||!proof_format(r.text)||!passphrase(p.text)||!code(m.text))deny();
    LocalStaff local(std::move(wire),std::move(wall),std::move(tick));local.status();local.recovery_status();
    api::Object fields;fields.emplace("handle",api::Json{handle});fields.emplace("recovery_code",api::Json{std::move(r.text)});
    fields.emplace("new_password",api::Json{std::move(p.text)});fields.emplace("otp",api::Json{std::move(m.text)});
    const auto result=local.call("recover",std::move(fields),true,false,true);const auto& row=result.as<api::Object>();
    exact(row,{"state","login_required"});if(text(row,"state")!="password-recovered"||!boolean(row,"login_required"))deny();
}
bool LocalStaff::active_locked(){
    if(!proof_format(token_))return false;
    auto now=wall_(),tick=tick_();
    if(now<wall_last_||tick<tick_last_||now>=profile_.expires||tick>=deadline_){erase(token_);return false;}
    wall_last_=now;tick_last_=tick;return true;
}
bool LocalStaff::active(){std::lock_guard lock(mutex_);return active_locked();}
LocalStaffProfile LocalStaff::profile(){std::lock_guard lock(mutex_);if(!active_locked())deny();return profile_;}
bool LocalStaff::shift_access(){std::lock_guard lock(mutex_);return active_locked()&&profile_.hints.contains("staff.shift.read");}
void LocalStaff::verify_locked(){
    if(!active_locked())deny();
    try{auto response=call("account");auto& row=std::get<api::Object>(response.value);accept(row,false);}
    catch(...){logout_locked();throw;}
}
void LocalStaff::verify(){std::lock_guard lock(mutex_);verify_locked();}
LocalShiftView LocalStaff::shifts_locked(){
    verify_locked();if(!profile_.hints.contains("staff.shift.read"))deny();
    auto response=call("console/shifts");const auto& row=response.as<api::Object>();exact(row,{"items"});
    const auto& values=row.at("items").as<api::Array>();if(values.size()>1000)deny();
    LocalShiftView view;view.limited=values.size()>100;
    std::set<std::string> seen;
    for(std::size_t i=0;i<std::min<std::size_t>(100,values.size());++i){
        const auto& v=values[i].as<api::Object>();exact(v,{"id","department_id","name","starts_at","ends_at","capacity"});
        auto entry=api::Shift{id(v,"id"),id(v,"department_id"),text(v,"name"),timestamp(v,"starts_at"),timestamp(v,"ends_at"),number(v,"capacity")};
        if(entry.name.empty()||entry.name.size()>400||std::any_of(entry.name.begin(),entry.name.end(),[](unsigned char c){return c<32||c==127;})||
           entry.starts>=entry.ends||entry.capacity<1||entry.capacity>100||!seen.insert(entry.id).second)deny();
        view.rows.push_back(std::move(entry));
    }
    if(!active_locked())deny();
    return view;
}
LocalShiftView LocalStaff::shifts(){std::lock_guard lock(mutex_);return shifts_locked();}
LocalShiftRequest LocalStaff::apply(const api::Shift& chosen){
    std::lock_guard lock(mutex_);auto view=shifts_locked();
    if(view.limited||std::none_of(view.rows.begin(),view.rows.end(),[&](const auto& v){return same(v,chosen);}))deny();
    auto result=call("console/shift-apply",{{"shift",api::Json{chosen.id}}});const auto& row=result.as<api::Object>();exact(row,{"id","state"});
    auto state=text(row,"state");if(state!="pending"&&state!="approved"&&state!="rejected")deny();
    if(!active_locked())deny();
    return {id(row,"id"),state};
}
void LocalStaff::change_password(std::string current,std::string next,std::string otp){
    Wipe a{std::move(current)},b{std::move(next)},m{std::move(otp)};
    std::lock_guard lock(mutex_);
    try{
        verify_locked();if(!passphrase(a.text)||!passphrase(b.text)||a.text==b.text||!code(m.text))deny();
        api::Object fields;
        fields.emplace("current_password",api::Json{std::move(a.text)});fields.emplace("new_password",api::Json{std::move(b.text)});
        fields.emplace("otp",api::Json{std::move(m.text)});
        auto response=call("change-password",std::move(fields));const auto& r=response.as<api::Object>();exact(r,{"state","login_required"});
        if(text(r,"state")!="password-changed"||!boolean(r,"login_required"))deny();
        logout_locked();
    }catch(...){logout_locked();throw;}
}
bool LocalStaff::logout_locked()noexcept{
    try{
        if(!proof_format(token_)){erase(token_);return false;}
        // Local access is invalidated even when the bounded wire call fails.
        Wipe proof{std::move(token_)};erase(token_);
        Wipe response{wire_->request(false,std::string(base)+"logout","{}",proof.text)};
        auto r=api::parse_json(response.text);const auto& row=r.as<api::Object>();
        exact(row,{"state"});return text(row,"state")=="closed";
    }catch(...){erase(token_);return false;}
}
bool LocalStaff::logout()noexcept{try{std::lock_guard lock(mutex_);return logout_locked();}catch(...){return false;}}
}
