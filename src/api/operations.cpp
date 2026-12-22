#include "operations.hpp"
#include <regex>
#include <stdexcept>

namespace lfc::api {
namespace {
const std::string& str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t num(const Object& o,const char* k){auto v=o.at(k).as<std::int64_t>();if(v<0)throw std::runtime_error("Invalid amount");return v;}
bool uuid(const std::string& s){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}");return std::regex_match(s,r);}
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
std::vector<Member> Operations::members(std::string_view p){auto j=console_.invoke(scope_,"directory",{},p);return rows<Member>(j.as<Object>(),"items",[](const Object& o){return Member{str(o,"membership_id"),str(o,"role"),str(o,"state")};});}
std::vector<Shift> Operations::shifts(std::string_view p){auto j=console_.invoke(scope_,"shifts",{},p);return rows<Shift>(j.as<Object>(),"items",[](const Object& o){return Shift{str(o,"id"),str(o,"department_id"),str(o,"name"),str(o,"starts_at"),str(o,"ends_at"),num(o,"capacity")};});}
std::string Operations::create_shift(const Shift& s,std::string_view p){return state(console_.invoke(scope_,"shift-create",{{"shift_id",Json{s.id}},{"department",Json{s.department}},{"name",Json{s.name}},{"starts",Json{s.starts}},{"ends",Json{s.ends}},{"capacity",Json{s.capacity}}},p));}
std::string Operations::assign_shift(std::string s,std::string m,std::string_view p){return state(console_.invoke(scope_,"shift-assign",{{"shift",Json{s}},{"member",Json{m}}},p));}
Dashboard Operations::dashboard(std::string_view p){
    auto j=parse_json(logistics_.get(route("dashboard"),p));const auto& o=j.as<Object>();
    if(str(o,"event_id")!=scope_.event)throw std::runtime_error("Wrong dashboard scope");
    return {rows<Task>(o,"tasks",[](const Object& r){return Task{str(r,"id"),str(r,"title"),str(r,"state"),num(r,"revision")};}),
      rows<Notice>(o,"announcements",[](const Object& r){return Notice{str(r,"id"),str(r,"title"),str(r,"body")};}),
      rows<Stock>(o,"inventory",[](const Object& r){auto total=num(r,"total"),available=num(r,"available");if(available>total)throw std::runtime_error("Invalid stock");return Stock{str(r,"id"),str(r,"name"),total,available};}),
      o.at("truncated").as<bool>()};
}
std::string Operations::create_task(std::string id,std::string d,std::string m,std::string title,std::string_view p){return change("task-create",{{"task",Json{id}},{"dept",Json{d}},{"assignee",Json{m}},{"title",Json{title}}},p);}
std::string Operations::advance_task(std::string id,std::int64_t rev,std::string target,std::string_view p){return change("task-advance",{{"task",Json{id}},{"expected",Json{rev}},{"target",Json{target}}},p);}
std::string Operations::create_stock(std::string id,std::string d,std::string name,std::int64_t n,std::string_view p){return change("item-create",{{"item",Json{id}},{"dept",Json{d}},{"name",Json{name}},{"amount",Json{n}}},p);}
std::string Operations::checkout_stock(std::string loan,std::string item,std::string member,std::int64_t n,std::string_view p){return change("equipment-checkout",{{"loan",Json{loan}},{"item",Json{item}},{"membership",Json{member}},{"amount",Json{n}}},p);}
std::string Operations::return_stock(std::string loan,std::string_view p){return change("equipment-return",{{"loan",Json{loan}}},p);}
std::string Operations::publish_notice(std::string id,std::string title,std::string body,std::string_view p){return change("announcement-publish",{{"announcement",Json{id}},{"title",Json{title}},{"body",Json{body}}},p);}
std::string Operations::retract_notice(std::string id,std::string_view p){return change("announcement-retract",{{"announcement",Json{id}}},p);}
}
