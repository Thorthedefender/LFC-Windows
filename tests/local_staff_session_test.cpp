#include "../src/account/local_staff.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
using namespace lfc;
namespace{
constexpr auto org="57990f8f-df2e-4bc4-8105-461d52c7bc44";
constexpr auto event="79be9bd8-e63a-4fed-a1cc-7bb8c096e33c";
constexpr auto actor="22be9bd8-e63a-4fed-a1cc-7bb8c096e33c";
constexpr auto base="/connection/v1/windows-staff/local-account/";
struct Wire final:account::Wire{
    bool capability=true,wrong_scope=false,unknown_change=false;
    int login_count=0,logout_count=0;
    std::string proof=std::string(43,'A');
    std::string request(bool get,std::string_view path,std::string_view body,std::string_view token)override{
        assert(path.starts_with(base));auto cmd=path.substr(std::string_view(base).size());
        if(cmd=="status"){
            assert(get&&body.empty()&&token.empty());
            return api::encode_json(api::Json{api::Object{
                {"profile",api::Json{std::string("synthetic-test")}},{"client",api::Json{std::string("windows-staff")}},
                {"realm",api::Json{std::string("staff")}},{"account_login",api::Json{capability}},
                {"invitation_only",api::Json{true}},{"mfa",api::Json{std::string("totp")}},{"session_persistent",api::Json{false}},
                {"production_authorized",api::Json{false}},{"scope",api::Json{api::Object{{"org",api::Json{std::string(org)}},{"event",api::Json{std::string(event)}}}}}}});
        }
        assert(!get&&!body.empty());
        if(cmd=="logout"){assert(token==proof);++logout_count;return "{\"state\":\"closed\"}";}
        if(cmd=="change-password"){assert(token==proof);if(unknown_change)throw std::runtime_error("Unknown outcome");return "{\"login_required\":true,\"state\":\"password-changed\"}";}
        if(cmd=="login"||cmd=="account"){
            if(cmd=="login"){assert(token.empty());++login_count;}
            else assert(token==proof);
            api::Object fields{{"actor_id",api::Json{std::string(actor)}},{"handle",api::Json{std::string("test-abc")}},
                {"client",api::Json{std::string("windows-staff")}},{"realm",api::Json{std::string("staff")}},
                {"org",api::Json{std::string(org)}},{"event",api::Json{std::string(wrong_scope?org:event)}},
                {"role",api::Json{std::string("volunteer")}},{"staff_mfa",api::Json{true}},
                {"scope_hints",api::Json{api::Array{api::Json{std::string("staff.shift.read")}}}},
                {"expires_at_epoch",api::Json{std::int64_t(1200)}},{"remaining_seconds",api::Json{std::int64_t(200)}}};
            if(cmd=="login")fields.emplace("access_token",api::Json{proof});
            return api::encode_json(api::Json{fields});
        }
        throw std::runtime_error("Unexpected route");
    }
};
template<class F>void denied(F f){bool blocked=false;try{f();}catch(...){blocked=true;}assert(blocked);}
}
int main(){
    std::int64_t wall=1000,tick=100;
    auto now=[&]{return wall;};auto mono=[&]{return tick;};
    auto wire=std::make_shared<Wire>();
    auto login=[&]{return account::LocalStaff::login(wire,"test-abc","Synthetic test passphrase","123456",now,mono);};
    wire->capability=false;denied([&]{login();});assert(wire->login_count==0);
    wire->capability=true;wire->wrong_scope=true;denied([&]{login();});assert(wire->logout_count==1);
    wire->wrong_scope=false;auto staff=login();assert(staff->active()&&staff->shift_access());
    wire->wrong_scope=true;denied([&]{staff->verify();});assert(!staff->active());
    wire->wrong_scope=false;staff=login();wire->unknown_change=true;
    denied([&]{staff->change_password("Synthetic test passphrase","Synthetic next passphrase","123456");});assert(!staff->active());
    wire->unknown_change=false;staff=login();wall=999;assert(!staff->active());wall=1000;
    staff=login();tick=200200;assert(!staff->active());tick=100;
    staff=login();assert(staff->logout()&&!staff->active());denied([&]{staff->verify();});
    std::cout<<"Staff local capability-before-secret, wrong scope, uncertainty, rollback/expiry and logout denial passed.\n";
}
