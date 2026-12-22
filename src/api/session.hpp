#pragma once
#include "transport.hpp"
#include <cstdint>
#include <set>
#include <string>

namespace lfc::api {
struct Scope {std::string org,event;};
struct Context {
    Scope scope;
    std::string actor,role,event_label;
    std::set<std::string> hints;
    std::int64_t expires;
    bool active(std::int64_t now) const noexcept{return now>=0&&now<expires;}
};
Context fetch_session(Transport&,const Scope&,std::string_view staff_proof,std::int64_t now);
}
