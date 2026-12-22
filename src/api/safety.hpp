#pragma once
#include "console.hpp"

namespace lfc::api {
struct IncidentSummary {std::string id,severity,state;std::int64_t revision;};
struct IncidentDetail {IncidentSummary summary;std::int64_t created;std::string title,detail;};
class SafetyDesk {
    ConsoleClient& client_;
    Scope scope_;
    std::string state(std::string_view,Object,std::string_view);
public:
    SafetyDesk(ConsoleClient& c,Scope scope):client_(c),scope_(std::move(scope)){}
    std::string report(std::string id,std::string severity,std::string summary,std::string detail,std::string_view proof);
    std::vector<IncidentSummary> queue(std::int64_t limit,std::string_view proof);
    IncidentDetail read(std::string id,std::string_view proof);
    std::string transition(std::string id,std::int64_t expected,std::string target,std::string_view proof);
};
}
