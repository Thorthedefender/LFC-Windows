#pragma once
#include "session.hpp"
#include "json.hpp"
#include <map>
#include <set>

namespace lfc::api {
class ConsoleClient {
    Transport& transport_;
    std::map<std::string,std::set<std::string>> commands_;
public:
    ConsoleClient(Transport&,std::string_view reviewed_contract);
    Json invoke(const Scope&,std::string_view command,const Object& fields,std::string_view staff_proof,std::string_view reg_proof={});
    Json desk(const Scope&,std::string action,std::string resource,Object payload,std::string operation_id,
              std::string_view staff_proof,std::string_view reg_proof);
};
}
