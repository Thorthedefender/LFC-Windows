#include "session.hpp"
#include "json.hpp"
#include <regex>
#include <stdexcept>

namespace lfc::api {
namespace {
bool uuid(std::string_view v){
    static const std::regex re("[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}");
    return std::regex_match(v.data(),v.data()+v.size(),re);
}
}
Context fetch_session(Transport& transport,const Scope& scope,std::string_view proof,std::int64_t now){
    if(!uuid(scope.org)||!uuid(scope.event)||!safe_proof(proof)||now<0)throw std::invalid_argument("Invalid staff request");
    auto value=parse_json(transport.post("/staff/v1/orgs/"+scope.org+"/events/"+scope.event+"/console/session-info","{}",proof));
    const auto& obj=value.as<Object>();
    static const std::set<std::string> required={"actor_id","org_id","event_id","event_label","event_state","role","scope_hints","issued_at_epoch","expires_at_epoch","staff_mfa"};
    std::set<std::string> keys;for(const auto& [key,v]:obj){(void)v;keys.insert(key);}
    if(keys!=required||obj.at("org_id").as<std::string>()!=scope.org||obj.at("event_id").as<std::string>()!=scope.event||!obj.at("staff_mfa").as<bool>())
        throw std::invalid_argument("Staff session scope denied");
    Context result{scope,obj.at("actor_id").as<std::string>(),obj.at("role").as<std::string>(),obj.at("event_label").as<std::string>(),{},obj.at("expires_at_epoch").as<std::int64_t>()};
    auto issued=obj.at("issued_at_epoch").as<std::int64_t>();
    if(!uuid(result.actor)||result.role.empty()||result.role.size()>100||result.event_label.empty()||result.event_label.size()>100
        ||issued>now||!result.active(now)||result.expires-issued>1800)throw std::invalid_argument("Staff session expiry denied");
    const auto& hints=obj.at("scope_hints").as<Array>();
    if(hints.empty()||hints.size()>64)throw std::invalid_argument("Staff context invalid");
    static const std::regex action("[a-z][a-z0-9.-]{1,79}");
    for(const auto& hint:hints){const auto& s=hint.as<std::string>();if(!std::regex_match(s,action)||!result.hints.insert(s).second)throw std::invalid_argument("Invalid navigation hint");}
    return result;
}
}
