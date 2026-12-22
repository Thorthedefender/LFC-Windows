#pragma once
#include "console.hpp"
#include <optional>

namespace lfc::api {
struct DeskProof {std::string_view staff,reg;};
template<class T> struct DeskResult {
    std::string delivery;
    std::optional<T> result;
};
struct OrderSummary {std::string id,state,currency;std::int64_t total;};
struct BadgeSummary {std::string id;std::int64_t revision;bool checked_in;};
struct AttendeeSummary {std::string id,name;std::vector<OrderSummary> orders;std::vector<BadgeSummary> badges;};
struct BadgePrintCredential {std::string id,credential;std::int64_t revision;};
class RegistrationDesk {
    ConsoleClient& console_;
    Scope scope_;
    Json call(std::string action,std::string resource,Object body,std::string operation,DeskProof);
    DeskResult<std::string> status(std::string action,std::string resource,Object body,std::string operation,DeskProof);
public:
    RegistrationDesk(ConsoleClient& c,Scope scope):console_(c),scope_(std::move(scope)){}
    DeskResult<AttendeeSummary> lookup(std::string attendee,std::string operation,DeskProof);
    DeskResult<std::string> adjust(std::string attendee,std::string name,std::int64_t expected,std::string operation,DeskProof);
    DeskResult<std::string> cancel_pending(std::string order,std::string operation,DeskProof);
    DeskResult<std::string> check_in(std::string scan,std::string credential,std::string operation,DeskProof);
    DeskResult<BadgePrintCredential> reissue(std::string badge,std::string request,std::string operation,DeskProof);
};
}
