#pragma once
#include "session.hpp"
#include "../workspace.hpp"
#include <optional>

namespace lfc::desktop {
class SessionController final {
    lfc::api::Transport& transport_;
    Workspace& workspace_;
    std::optional<lfc::api::Context> context_;
public:
    SessionController(lfc::api::Transport& transport,Workspace& workspace):transport_(transport),workspace_(workspace){}
    bool refresh(const lfc::api::Scope&,std::string_view proof,std::int64_t now);
    void clear() noexcept;
    bool current(std::int64_t now);
    const std::optional<lfc::api::Context>& context() const noexcept{return context_;}
};
}
