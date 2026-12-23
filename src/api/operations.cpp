#include "operations.hpp"
#include "program.hpp"
#include <regex>
#include <algorithm>
#include <set>
#include <stdexcept>

namespace lfc::api {
namespace {
const std::string& str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t num(const Object& o,const char* k){auto v=o.at(k).as<std::int64_t>();if(v<0)throw std::runtime_error("Invalid amount");return v;}
bool uuid(const std::string& s){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}");return std::regex_match(s,r);}
void exact(const Object& o,std::initializer_list<const char*> keys){if(o.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](auto k){return !o.contains(k);}))throw std::runtime_error("Invalid dashboard fields");}
std::string id(const Object& o,const char* key="id"){auto s=str(o,key);static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");if(!std::regex_match(s,r))throw std::runtime_error("Invalid dashboard ID");return s;}
std::string label(const Object& o,const char* key,std::size_t max=400,bool multiline=false){auto s=str(o,key);if(s.empty()||s.size()>max||std::any_of(s.begin(),s.end(),[&](unsigned char c){return (c<32&&!(multiline&&(c=='\n'||c=='\r'||c=='\t')))||c==127;}))throw std::runtime_error("Invalid dashboard label");return s;}
template<class T> void unique(const std::vector<T>& rows){std::set<std::string> seen;for(auto& row:rows)if(!seen.insert(row.id).second)throw std::runtime_error("Duplicate dashboard ID");}
std::string state(const Json& j){return str(j.as<Object>(),"state");}
template<class T,class F> std::vector<T> rows(const Object& o,const char* field,F parse){
    const auto& values=o.at(field).as<Array>();if(values.size()>1000)throw std::runtime_error("Too many rows");
    std::vector<T> result;for(const auto& value:values)result.push_back(parse(value.as<Object>()));return result;
}
}
Operations::Operations(ConsoleClient& c,Transport& t,Scope s):console_(c),logistics_(t),scope_(std::move(s)){
    if(!uuid(scope_.org)||!uuid(scope_.event))throw std::invalid_argument("Invalid scope");
}
std::string Operations::route(std::string_view command) const{return "/staff/v1/orgs/"+scope_.org+"/events/"+scope_.event+"/logistics/"+std::string(command);}
std::string Operations::change(std::string_view cmd,Object fields,std::string_view proof){return state(parse_json(logistics_.post(route(cmd),encode_json(Json{fields}),proof)));}
std::vector<Member> Operations::members(std::string_view p){
    auto j=console_.invoke(scope_,"directory",{},p);auto& root=j.as<Object>();exact(root,{"items"});
    auto result=rows<Member>(root,"items",[](const Object& o){
        exact(o,{"membership_id","actor_id","role","state"});auto state=str(o,"state");
        if(state!="pending"&&state!="active"&&state!="offboarded")throw std::runtime_error("Invalid member state");
        return Member{id(o,"membership_id"),label(o,"role"),state,id(o,"actor_id")};
    });unique(result);std::set<std::string> actors;for(auto& member:result)if(!actors.insert(member.actor).second)throw std::runtime_error("Duplicate actor");return result;
}
std::vector<Shift> Operations::shifts(std::string_view p){
    auto j=console_.invoke(scope_,"shifts",{},p);auto& root=j.as<Object>();exact(root,{"items"});
    auto result=rows<Shift>(root,"items",[](const Object& o){
        exact(o,{"id","department_id","name","starts_at","ends_at","capacity"});
        auto start=str(o,"starts_at"),end=str(o,"ends_at");auto capacity=num(o,"capacity");
        if(!canonical_program_time(start)||!canonical_program_time(end)||start>=end||capacity<1||capacity>100)throw std::runtime_error("Invalid shift range or capacity");
        return Shift{id(o),id(o,"department_id"),label(o,"name"),start,end,capacity};
    });unique(result);return result;
}
std::string Operations::create_shift(const Shift& s,std::string_view p){return state(console_.invoke(scope_,"shift-create",{{"shift_id",Json{s.id}},{"department",Json{s.department}},{"name",Json{s.name}},{"starts",Json{s.starts}},{"ends",Json{s.ends}},{"capacity",Json{s.capacity}}},p));}
std::string Operations::assign_shift(std::string s,std::string m,std::string_view p){return state(console_.invoke(scope_,"shift-assign",{{"shift",Json{s}},{"member",Json{m}}},p));}
Dashboard Operations::dashboard(std::string_view p){
    auto j=parse_json(logistics_.get(route("dashboard"),p));const auto& o=j.as<Object>();
    exact(o,{"event_id","tasks","announcements","inventory","truncated"});
    if(str(o,"event_id")!=scope_.event)throw std::runtime_error("Wrong dashboard scope");
    for(auto key:{"tasks","announcements","inventory"})if(o.at(key).as<Array>().size()>100)throw std::runtime_error("Oversized dashboard");
    Dashboard result{rows<Task>(o,"tasks",[](const Object& r){
        exact(r,{"id","title","state","revision"});auto state=str(r,"state");auto revision=num(r,"revision");
        if((state!="assigned"&&state!="in-progress"&&state!="completed"&&state!="cancelled")||revision>9007199254740991LL)throw std::runtime_error("Invalid task state");
        return Task{id(r),label(r,"title"),state,revision};
    }),rows<Notice>(o,"announcements",[](const Object& r){
        exact(r,{"id","title","body"});return Notice{id(r),label(r,"title"),label(r,"body",4000,true)};
    }),rows<Stock>(o,"inventory",[](const Object& r){
        exact(r,{"id","name","total","available"});auto total=num(r,"total"),available=num(r,"available");
        if(available>total||total>10000)throw std::runtime_error("Invalid stock");
        return Stock{id(r),label(r,"name"),total,available};
    }),o.at("truncated").as<bool>()};
    unique(result.tasks);unique(result.announcements);unique(result.inventory);return result;
}
std::string Operations::create_task(std::string id,std::string d,std::string m,std::string title,std::string_view p){return change("task-create",{{"task",Json{id}},{"dept",Json{d}},{"assignee",Json{m}},{"title",Json{title}}},p);}
std::string Operations::advance_task(std::string id,std::int64_t rev,std::string target,std::string_view p){auto result=change("task-advance",{{"task",Json{id}},{"expected",Json{rev}},{"target",Json{target}}},p);if(result!=target)throw std::runtime_error("Invalid owning task result");return result;}
std::string Operations::create_stock(std::string id,std::string d,std::string name,std::int64_t n,std::string_view p){return change("item-create",{{"item",Json{id}},{"dept",Json{d}},{"name",Json{name}},{"amount",Json{n}}},p);}
std::string Operations::checkout_stock(std::string loan,std::string item,std::string member,std::int64_t n,std::string_view p){return change("equipment-checkout",{{"loan",Json{loan}},{"item",Json{item}},{"membership",Json{member}},{"amount",Json{n}}},p);}
std::string Operations::return_stock(std::string loan,std::string_view p){return change("equipment-return",{{"loan",Json{loan}}},p);}
std::string Operations::publish_notice(std::string id,std::string title,std::string body,std::string_view p){return change("announcement-publish",{{"announcement",Json{id}},{"title",Json{title}},{"body",Json{body}}},p);}
std::string Operations::retract_notice(std::string id,std::string_view p){return change("announcement-retract",{{"announcement",Json{id}}},p);}
}
