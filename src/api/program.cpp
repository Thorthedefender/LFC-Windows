#include "program.hpp"
#include <stdexcept>

namespace lfc::api {
namespace {
const std::string& str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t num(const Object& o,const char* k){auto n=o.at(k).as<std::int64_t>();if(n<0)throw std::runtime_error("Invalid numeric field");return n;}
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
    auto j=client_.invoke(scope_,"program-admin",{},p);const auto& o=j.as<Object>();
    return {list<ProgramRoom>(o,"rooms",[](const Object& r){return ProgramRoom{str(r,"id"),str(r,"name"),num(r,"capacity")};}),
        list<PanelApplication>(o,"applications",[](const Object& r){return PanelApplication{str(r,"id"),str(r,"title"),str(r,"state"),num(r,"minutes")};}),
        list<ProgramItem>(o,"items",[](const Object& r){return ProgramItem{str(r,"id"),str(r,"application_id"),str(r,"room_id"),str(r,"starts_at"),str(r,"ends_at"),str(r,"state"),num(r,"revision")};}),o.at("truncated").as<bool>()};
}
VendorView ProgramVendor::vendors(std::string_view p){
    auto j=client_.invoke(scope_,"vendor-admin",{},p);const auto& o=j.as<Object>();
    return {list<VendorApplication>(o,"applications",[](const Object& r){auto fee=nullable<std::int64_t>(r,"fee_minor");if(fee&&*fee<0)throw std::runtime_error("Invalid fee");return VendorApplication{str(r,"id"),str(r,"name"),str(r,"kind"),str(r,"review_state"),nullable<std::string>(r,"allocation_state"),fee};}),o.at("truncated").as<bool>()};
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
