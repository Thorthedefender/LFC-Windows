#pragma once
#include "operations.hpp"
#include "workspace_actions.hpp"
#include <functional>
#include <optional>

namespace lfc::api {
// Independent scoped, expiring operational projection. Never holds credentials.
class WorkboardWorkspace final {
    Operations provider_;
    Context context_;
    std::optional<Dashboard> snapshot_;
    std::int64_t until_=0;
    const Task& task(std::string_view)const;
    const Notice& notice(std::string_view)const;
    std::vector<TargetChoice> transitions(const Task&)const;
public:
    WorkboardWorkspace(ConsoleClient&,Transport&,Context);
    static bool read_command(std::string_view);
    static bool selection_command(std::string_view);
    static bool pick_field(std::string_view,std::size_t);
    bool fresh(std::string_view,std::int64_t)const;
    void clear()noexcept;
    void expire(std::int64_t)noexcept;
    std::string load(std::string_view,std::string_view,const std::function<std::int64_t()>&);
    std::vector<TargetChoice> choices(std::string_view,std::size_t,std::int64_t,std::string_view selected={})const;
    std::string revision(std::string_view,std::int64_t)const;
    Object prepare(const WorkspaceAction&,std::vector<std::string>,std::int64_t)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t)const;
    std::string execute(const WorkspaceAction&,const Object&,std::string_view,const std::function<std::int64_t()>&);
};
}
