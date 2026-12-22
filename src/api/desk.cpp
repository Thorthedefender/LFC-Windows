#include "desk.hpp"
#include <stdexcept>
#include <regex>
#include <set>
#include <algorithm>

namespace lfc::api {
namespace {
const std::string& str(const Object& o,const char* key){return o.at(key).as<std::string>();}
std::int64_t number(const Object& o,const char* key){auto n=o.at(key).as<std::int64_t>();if(n<0||n>9007199254740991LL)throw std::runtime_error("Invalid amount");return n;}
bool id(std::string_view value){static const std::regex pattern("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");return std::regex_match(value.begin(),value.end(),pattern);}
std::string bounded_text(const Object& o,const char* key,std::size_t max){auto v=str(o,key);if(v.empty()||v.size()>max||std::any_of(v.begin(),v.end(),[](unsigned char c){return c<32||c==127;}))throw std::runtime_error("Invalid desk text");return v;}
template<class T,class F> DeskResult<T> decode(const Json& value,F parse){
    const auto& o=value.as<Object>();const auto& delivery=str(o,"delivery");
    if(delivery!="responded"&&delivery!="conflict"&&delivery!="pending"&&delivery!="unknown"&&delivery!="rejected")throw std::runtime_error("Invalid delivery");
    auto result=o.find("result");
    if(result==o.end())return {delivery,std::nullopt}; // no fabricated result when replay receipt omits data
    if(delivery!="responded"||o.size()!=2)throw std::runtime_error("Invalid receipt");
    return {delivery,parse(result->second.as<Object>())};
}
template<class T,class F> std::vector<T> rows(const Object& o,const char* key,F fn){const auto& values=o.at(key).as<Array>();if(values.size()>100)throw std::runtime_error("Too many desk rows");std::vector<T> r;for(const auto& row:values)r.push_back(fn(row.as<Object>()));return r;}
}
Json RegistrationDesk::call(std::string action,std::string resource,Object body,std::string operation,DeskProof proof){return console_.desk(scope_,std::move(action),std::move(resource),std::move(body),std::move(operation),proof.staff,proof.reg);}
DeskResult<std::string> RegistrationDesk::status(std::string action,std::string resource,Object body,std::string operation,DeskProof proof){return decode<std::string>(call(std::move(action),std::move(resource),std::move(body),std::move(operation),proof),[](const Object& r){return str(r,"status");});}
DeskResult<AttendeeSummary> RegistrationDesk::lookup(std::string attendee,std::string op,DeskProof p){
    return decode<AttendeeSummary>(call("lookup",attendee,{},op,p),[&](const Object& o){
        if(o.size()!=4||!id(attendee)||str(o,"attendee_id")!=attendee)throw std::runtime_error("Wrong attendee");
        auto orders=rows<OrderSummary>(o,"orders",[](const Object& r){auto currency=str(r,"currency"),state=str(r,"state"),order=str(r,"order_id");
            if(r.size()!=4||currency!="USD"||!id(order)||(state!="pending"&&state!="confirmed"&&state!="expired"&&state!="cancelled"))throw std::runtime_error("Invalid order");
            return OrderSummary{order,state,currency,number(r,"total_minor")};});
        auto badges=rows<BadgeSummary>(o,"badges",[](const Object& r){auto badge=str(r,"badge_id");auto rev=number(r,"revision");
            if(r.size()!=3||!id(badge)||rev<1||rev>10000)throw std::runtime_error("Invalid badge");
            return BadgeSummary{badge,rev,r.at("checked_in").as<bool>()};});
        std::set<std::string> seen;for(const auto& row:orders)if(!seen.insert(row.id).second)throw std::runtime_error("Duplicate order");
        seen.clear();for(const auto& row:badges)if(!seen.insert(row.id).second)throw std::runtime_error("Duplicate badge");
        return AttendeeSummary{attendee,bounded_text(o,"display_name",400),std::move(orders),std::move(badges)};
    });
}
DeskResult<std::string> RegistrationDesk::adjust(std::string attendee,std::string name,std::int64_t expected,std::string op,DeskProof p){return status("adjust",attendee,{{"display_name",Json{name}},{"expected_revision",Json{expected}}},op,p);}
DeskResult<std::string> RegistrationDesk::cancel_pending(std::string order,std::string op,DeskProof p){return status("cancel-pending",order,{},op,p);}
DeskResult<std::string> RegistrationDesk::check_in(std::string scan,std::string credential,std::string op,DeskProof p){if(credential.empty()||credential.size()>2048)throw std::invalid_argument("Invalid credential");return status("checkin",scan,{{"credential",Json{credential}}},op,p);}
DeskResult<BadgePrintCredential> RegistrationDesk::reissue(std::string badge,std::string req,std::string op,DeskProof p){
    return decode<BadgePrintCredential>(call("reissue",badge,{{"request_id",Json{req}}},op,p),[&](const Object& o){auto credential=str(o,"credential");if(o.size()!=3||!id(badge)||str(o,"badge_id")!=badge||credential.empty()||credential.size()>2048||number(o,"revision")<1||number(o,"revision")>10000)throw std::runtime_error("Invalid badge");return BadgePrintCredential{badge,credential,number(o,"revision")};});
}
}
