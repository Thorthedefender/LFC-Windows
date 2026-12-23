#pragma once
#include "operations.hpp"
#include "workspace_actions.hpp"
#include <functional>
#include <optional>

namespace lfc::api {
class ShiftWorkspace final{
    Operations provider_;
    Context context_;
    std::vector<Shift> shifts_;
    std::vector<Member> members_;
    bool loaded_=false,limited_=false,member_limited_=false,member_available_=false;
    std::int64_t until_=0;
    const Shift& shift(std::string_view)const;
    const Member& member(std::string_view)const;
public:
    ShiftWorkspace(ConsoleClient&,Transport&,Context);
    static bool read_command(std::string_view);
    static bool selection_command(std::string_view);
    static bool pick_field(std::string_view,std::size_t);
    bool fresh(std::string_view,std::int64_t)const;
    void clear()noexcept;
    void expire(std::int64_t)noexcept;
    std::string load(std::string_view,std::string_view,const std::function<std::int64_t()>&);
    std::vector<TargetChoice> choices(std::string_view,std::size_t,std::int64_t)const;
    Object prepare(const WorkspaceAction&,std::vector<std::string>,std::int64_t)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t)const;
    std::string execute(WorkspaceActions&,const WorkspaceAction&,const Object&,DeskProof,const std::function<std::int64_t()>&);
};
}
