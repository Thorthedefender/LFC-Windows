#include "desk.hpp"
#include <stdexcept>

namespace lfc::api {
namespace {
const std::string& str(const Object& o,const char* key){return o.at(key).as<std::string>();}
std::int64_t number(const Object& o,const char* key){auto n=o.at(key).as<std::int64_t>();if(n<0||n>9007199254740991LL)throw std::runtime_error("Invalid amount");return n;}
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
        if(str(o,"attendee_id")!=attendee)throw std::runtime_error("Wrong attendee");
        return AttendeeSummary{attendee,str(o,"display_name"),rows<OrderSummary>(o,"orders",[](const Object& r){auto currency=str(r,"currency");if(currency!="USD")throw std::runtime_error("Wrong currency");return OrderSummary{str(r,"order_id"),str(r,"state"),currency,number(r,"total_minor")};}),rows<BadgeSummary>(o,"badges",[](const Object& r){return BadgeSummary{str(r,"badge_id"),number(r,"revision"),r.at("checked_in").as<bool>()};})};
    });
}
DeskResult<std::string> RegistrationDesk::adjust(std::string attendee,std::string name,std::int64_t expected,std::string op,DeskProof p){return status("adjust",attendee,{{"display_name",Json{name}},{"expected_revision",Json{expected}}},op,p);}
DeskResult<std::string> RegistrationDesk::cancel_pending(std::string order,std::string op,DeskProof p){return status("cancel-pending",order,{},op,p);}
DeskResult<std::string> RegistrationDesk::check_in(std::string scan,std::string credential,std::string op,DeskProof p){if(credential.empty()||credential.size()>2048)throw std::invalid_argument("Invalid credential");return status("checkin",scan,{{"credential",Json{credential}}},op,p);}
DeskResult<BadgePrintCredential> RegistrationDesk::reissue(std::string badge,std::string req,std::string op,DeskProof p){
    return decode<BadgePrintCredential>(call("reissue",badge,{{"request_id",Json{req}}},op,p),[&](const Object& o){auto credential=str(o,"credential");if(str(o,"badge_id")!=badge||credential.empty()||credential.size()>2048)throw std::runtime_error("Invalid badge");return BadgePrintCredential{badge,credential,number(o,"revision")};});
}
}
