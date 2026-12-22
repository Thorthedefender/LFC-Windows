#include "program.hpp"
#include <stdexcept>
#include <algorithm>
#include <set>
#include <initializer_list>
#include <regex>
#include <chrono>

namespace lfc::api {
bool canonical_program_time(std::string_view v){
    if(v.size()!=24||v[4]!='-'||v[7]!='-'||v[10]!='T'||v[13]!=':'||v[16]!=':'||v[19]!='.'||v[23]!='Z')return false;
    for(std::size_t i=0;i<v.size();++i)if(i!=4&&i!=7&&i!=10&&i!=13&&i!=16&&i!=19&&i!=23&&(v[i]<'0'||v[i]>'9'))return false;
    auto n=[&](std::size_t pos,std::size_t len){unsigned result=0;for(std::size_t i=pos;i<pos+len;++i)result=result*10+static_cast<unsigned>(v[i]-'0');return result;};
    using namespace std::chrono;
    auto date=year{static_cast<int>(n(0,4))}/month{n(5,2)}/day{n(8,2)};
    return n(0,4)>0&&date.ok()&&n(11,2)<24&&n(14,2)<60&&n(17,2)<60;
}
namespace {
const std::string& str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t num(const Object& o,const char* k,std::int64_t lo=0,std::int64_t hi=9007199254740991LL){auto n=o.at(k).as<std::int64_t>();if(n<lo||n>hi)throw std::runtime_error("Invalid numeric field");return n;}
void fields(const Object& o,std::initializer_list<const char*> keys){if(o.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](const char* k){return !o.contains(k);}))throw std::runtime_error("Invalid owning projection fields");}
std::string id(const Object& o,const char* key){auto v=str(o,key);static const std::regex pattern("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");if(!std::regex_match(v,pattern))throw std::runtime_error("Invalid provider ID");return v;}
std::string text(const Object& o,const char* key){auto v=str(o,key);if(v.empty()||v.size()>400||std::any_of(v.begin(),v.end(),[](unsigned char c){return c<32||c==127;}))throw std::runtime_error("Invalid provider label");return v;}
std::string choice(const Object& o,const char* key,std::initializer_list<std::string_view> values){auto v=str(o,key);if(std::find(values.begin(),values.end(),v)==values.end())throw std::runtime_error("Invalid provider state");return v;}
std::string time(const Object& o,const char* key){auto v=str(o,key);if(!canonical_program_time(v))throw std::runtime_error("Invalid provider UTC time");return v;}
template<class T> std::set<std::string> ids(const std::vector<T>& rows){std::set<std::string> result;for(auto& r:rows)if(!result.insert(r.id).second)throw std::runtime_error("Duplicate provider ID");return result;}

template<class T,class F> std::vector<T> list(const Object& root,const char* key,F fn){
    const auto& rows=root.at(key).as<Array>();if(rows.size()>100)throw std::runtime_error("Invalid list size");
    std::vector<T> result;for(const auto& item:rows)result.push_back(fn(item.as<Object>()));return result;
}
template<class T> std::optional<T> nullable(const Object& o,const char* k){
    const Json& node=o.at(k);
    if(std::holds_alternative<std::nullptr_t>(node.value))return std::nullopt;
    return node.as<T>();
}
}
std::string ProgramVendor::state(std::string_view cmd,Object payload,std::string_view proof){auto value=client_.invoke(scope_,cmd,payload,proof);return str(value.as<Object>(),"state");}
ProgramView ProgramVendor::program(std::string_view p){
    auto j=client_.invoke(scope_,"program-admin",{},p);const auto& o=j.as<Object>();fields(o,{"rooms","applications","items","truncated"});
    ProgramView result{list<ProgramRoom>(o,"rooms",[](const Object& r){fields(r,{"id","name","capacity"});return ProgramRoom{id(r,"id"),text(r,"name"),num(r,"capacity",1,10000)};}),
        list<PanelApplication>(o,"applications",[](const Object& r){fields(r,{"id","title","state","minutes"});return PanelApplication{id(r,"id"),text(r,"title"),choice(r,"state",{"pending","approved","rejected"}),num(r,"minutes",15,180)};}),
        list<ProgramItem>(o,"items",[](const Object& r){fields(r,{"id","application_id","room_id","starts_at","ends_at","state","revision"});auto start=time(r,"starts_at"),end=time(r,"ends_at");if(start>=end)throw std::runtime_error("Invalid UTC window");return ProgramItem{id(r,"id"),id(r,"application_id"),id(r,"room_id"),std::move(start),std::move(end),choice(r,"state",{"scheduled","published","cancelled"}),num(r,"revision")};}),o.at("truncated").as<bool>()};
    auto rooms=ids(result.rooms),panels=ids(result.applications);ids(result.items);std::set<std::string> scheduled;
    for(auto& item:result.items)if(!scheduled.insert(item.application).second||(!result.truncated&&(!rooms.contains(item.room)||!panels.contains(item.application))))throw std::runtime_error("Invalid owning references");
    return result;
}
VendorView ProgramVendor::vendors(std::string_view p){
    auto j=client_.invoke(scope_,"vendor-admin",{},p);const auto& o=j.as<Object>();fields(o,{"applications","truncated"});
    VendorView result{list<VendorApplication>(o,"applications",[](const Object& r){
        fields(r,{"id","name","kind","review_state","allocation_state","fee_minor"});
        auto fee=nullable<std::int64_t>(r,"fee_minor");auto allocation=nullable<std::string>(r,"allocation_state");
        if(fee&&( *fee<0||*fee>100000000))throw std::runtime_error("Invalid fee");
        if(fee.has_value()!=allocation.has_value())throw std::runtime_error("Invalid allocation fee");
        if(allocation)choice(r,"allocation_state",{"allocated","published","cancelled"});
        return VendorApplication{id(r,"id"),text(r,"name"),choice(r,"kind",{"artist","dealer"}),choice(r,"review_state",{"pending","approved","rejected"}),std::move(allocation),fee};
    }),o.at("truncated").as<bool>()};ids(result.applications);return result;
}
std::string ProgramVendor::room(std::string id,std::string name,std::int64_t capacity,std::string_view p){return state("room-create",{{"room_id",Json{id}},{"name",Json{name}},{"capacity",Json{capacity}}},p);}
std::string ProgramVendor::panel_apply(std::string id,std::string title,std::string desc,std::int64_t minutes,std::string_view p){return state("panel-apply",{{"application",Json{id}},{"title",Json{title}},{"description",Json{desc}},{"minutes",Json{minutes}}},p);}
std::string ProgramVendor::panel_review(std::string id,bool approve,std::string_view p){return state("panel-review",{{"application",Json{id}},{"approve",Json{approve}}},p);}
std::string ProgramVendor::panel_schedule(std::string id,std::string app,std::string room,std::string start,std::string end,std::string_view p){return state("panel-schedule",{{"item_id",Json{id}},{"application",Json{app}},{"room",Json{room}},{"starts",Json{start}},{"ends",Json{end}}},p);}
std::string ProgramVendor::panel_publish(std::string id,std::int64_t rev,std::string_view p){return state("panel-publish",{{"item_id",Json{id}},{"revision",Json{rev}}},p);}
std::string ProgramVendor::panel_cancel(std::string id,std::int64_t rev,std::string_view p){return state("panel-cancel",{{"item_id",Json{id}},{"revision",Json{rev}}},p);}
std::string ProgramVendor::vendor_pool(std::string id,std::string name,std::int64_t cap,std::int64_t fee,std::string_view p){return state("vendor-pool",{{"pool",Json{id}},{"name",Json{name}},{"capacity",Json{cap}},{"fee",Json{fee}}},p);}
std::string ProgramVendor::vendor_apply(std::string id,std::string pool,std::string name,std::string kind,std::int64_t booths,std::string_view p){return state("vendor-apply",{{"application",Json{id}},{"pool",Json{pool}},{"name",Json{name}},{"kind",Json{kind}},{"booths",Json{booths}}},p);}
std::string ProgramVendor::vendor_review(std::string id,bool approve,std::string_view p){return state("vendor-review",{{"application",Json{id}},{"approve",Json{approve}}},p);}
std::string ProgramVendor::vendor_publish(std::string id,std::string_view p){return state("vendor-publish",{{"application",Json{id}}},p);}
std::string ProgramVendor::vendor_cancel(std::string id,std::string_view p){return state("vendor-cancel",{{"application",Json{id}}},p);}
}
