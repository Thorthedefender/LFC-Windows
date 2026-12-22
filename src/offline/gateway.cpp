#include "gateway.hpp"
#include <regex>
#include <stdexcept>
namespace lfc::offline {
using namespace api;
bool identifier(std::string_view s){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}");return std::regex_match(s.data(),s.data()+s.size(),r);}
Gateway::Gateway(Transport& t,Device d):transport_(t),device_(std::move(d)){
    if(!identifier(device_.scope.org)||!identifier(device_.scope.event)||!identifier(device_.actor)||!identifier(device_.id))throw std::invalid_argument("Invalid device");
}
Json Gateway::invoke(std::string_view command,const Object& fields,DeskProof p){
    if(p.staff.empty()||p.reg.empty())throw std::invalid_argument("Separate staff and Reg proofs required");
    return parse_json(transport_.post("/staff/v1/orgs/"+device_.scope.org+"/events/"+device_.scope.event+"/offline-console/"+device_.id+"/"+std::string(command),encode_json(Json{fields}),p.staff,p.reg));
}
std::string Gateway::enroll(DeskProof p){return invoke("enroll",{},p).as<Object>().at("state").as<std::string>();}
Json Gateway::lease(std::int64_t ttl,DeskProof p){if(ttl<1||ttl>28800)throw std::invalid_argument("Invalid lease ttl");return invoke("lease",{{"ttl",Json{ttl}}},p);}
Json Gateway::sync(const Json& lease,const Json& op,DeskProof p){return invoke("sync",{{"lease",lease},{"operation",op}},p);}
std::string Gateway::revoke(DeskProof p){return invoke("revoke",{},p).as<Object>().at("state").as<std::string>();}
}
