#include "safety.hpp"
#include <stdexcept>
namespace lfc::api {
namespace {
const std::string& str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t num(const Object& o,const char* k){auto n=o.at(k).as<std::int64_t>();if(n<0)throw std::runtime_error("Invalid incident revision");return n;}
IncidentSummary summary(const Object& o){
    auto severity=str(o,"severity"),state=str(o,"state");if((severity!="routine"&&severity!="urgent"&&severity!="critical")||(state!="reported"&&state!="triaged"&&state!="escalated"&&state!="resolved"))throw std::runtime_error("Invalid incident state");
    return {str(o,"id"),severity,state,num(o,"revision")};
}
}
std::string SafetyDesk::state(std::string_view action,Object fields,std::string_view p){auto j=client_.invoke(scope_,action,fields,p);return str(j.as<Object>(),"state");}
std::string SafetyDesk::report(std::string id,std::string severity,std::string title,std::string detail,std::string_view p){return state("incident-report",{{"incident",Json{id}},{"severity",Json{severity}},{"summary",Json{title}},{"detail",Json{detail}}},p);}
std::vector<IncidentSummary> SafetyDesk::queue(std::int64_t limit,std::string_view p){
    if(limit<1||limit>100)throw std::invalid_argument("Invalid queue limit");
    auto j=client_.invoke(scope_,"incident-queue",{{"limit",Json{limit}}},p);const auto& list=j.as<Object>().at("incidents").as<Array>();
    if(list.size()>static_cast<std::size_t>(limit))throw std::runtime_error("Invalid queue");
    std::vector<IncidentSummary> result;
    for(const auto& item:list){const auto& row=item.as<Object>();if(row.size()!=4)throw std::runtime_error("Unexpected queue fields");result.push_back(summary(row));}
    return result;
}
IncidentDetail SafetyDesk::read(std::string id,std::string_view p){
    auto j=client_.invoke(scope_,"incident-read",{{"incident",Json{id}}},p);const auto& o=j.as<Object>();
    if(str(o,"id")!=id)throw std::runtime_error("Wrong incident");
    return {summary(o),num(o,"created_at"),str(o,"summary"),str(o,"detail")};
}
std::string SafetyDesk::transition(std::string id,std::int64_t rev,std::string target,std::string_view p){return state("incident-transition",{{"incident",Json{id}},{"revision",Json{rev}},{"target",Json{target}}},p);}
}
