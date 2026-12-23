#include "console.hpp"
#include <regex>
#include <stdexcept>

namespace lfc::api {
namespace {
bool uuid(std::string_view s){
    static const std::regex re("[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}");
    return std::regex_match(s.data(),s.data()+s.size(),re);
}
bool name(std::string_view s){if(s.empty()||s.size()>64)return false;for(char c:s)if(!(c>='a'&&c<='z')&&c!='-'&&c!='_')return false;return true;}
}
ConsoleClient::ConsoleClient(Transport& transport,std::string_view manifest):transport_(transport){
    auto value=parse_json(manifest);const auto& root=value.as<Object>();
    if(root.at("provider").as<std::string>()!="LFC-Staff-System"||(root.at("version").as<std::string>()!="1.1.0"&&root.at("version").as<std::string>()!="1.2.0"&&root.at("version").as<std::string>()!="1.3.0"&&root.at("version").as<std::string>()!="1.4.0"&&root.at("version").as<std::string>()!="1.5.0"&&root.at("version").as<std::string>()!="1.6.0")||root.at("profile").as<std::string>()!="test")
        throw std::invalid_argument("Unsupported console contract");
    for(const auto& [cmd,fields]:root.at("commands").as<Object>()){
        if(!name(cmd))throw std::invalid_argument("Invalid command");
        std::set<std::string> names;
        for(const auto& key:fields.as<Array>()){const auto& field=key.as<std::string>();if(!name(field)||!names.insert(field).second)throw std::invalid_argument("Invalid field");}
        commands_.emplace(cmd,std::move(names));
    }
}
Json ConsoleClient::invoke(const Scope& scope,std::string_view command,const Object& fields,std::string_view staff,std::string_view reg){
    if(!uuid(scope.org)||!uuid(scope.event))throw std::invalid_argument("Invalid event");
    auto current=commands_.find(std::string(command));if(current==commands_.end())throw std::invalid_argument("Unknown command");
    std::set<std::string> actual;for(const auto& [key,value]:fields){(void)value;actual.insert(key);}
    if(actual!=current->second)throw std::invalid_argument("Wrong command fields");
    if((command=="desk"||command=="finance"||command=="vendor-verify")&&reg.empty())throw std::invalid_argument("Separate Reg proof required");
    std::string path="/staff/v1/orgs/"+scope.org+"/events/"+scope.event+"/console/"+std::string(command);
    return parse_json(transport_.post(path,encode_json(Json{fields}),staff,reg));
}
Json ConsoleClient::desk(const Scope& scope,std::string action,std::string resource,Object payload,std::string operation,std::string_view staff,std::string_view reg){
    if(!uuid(resource)||!uuid(operation)||!name(action))throw std::invalid_argument("Invalid desk request");
    Object fields{{"action",Json{std::move(action)}},{"resource",Json{std::move(resource)}},{"body",Json{std::move(payload)}},{"operation_id",Json{std::move(operation)}}};
    return invoke(scope,"desk",fields,staff,reg);
}
}
