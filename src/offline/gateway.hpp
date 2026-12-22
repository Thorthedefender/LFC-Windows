#pragma once
#include "../api/desk.hpp"

namespace lfc::offline {
struct Device {api::Scope scope;std::string actor,id;};
class Gateway {
    api::Transport& transport_;
    Device device_;
    api::Json invoke(std::string_view command,const api::Object& body,api::DeskProof);
public:
    Gateway(api::Transport&,Device);
    std::string enroll(api::DeskProof);
    api::Json lease(std::int64_t ttl,api::DeskProof);
    api::Json sync(const api::Json& lease,const api::Json& operation,api::DeskProof);
    std::string revoke(api::DeskProof);
};
bool identifier(std::string_view);
}
