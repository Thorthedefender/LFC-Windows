#pragma once
#include "workspace_actions.hpp"
#include <functional>

namespace lfc::api {
class AttendanceWorkspace {
    ConsoleClient& provider_;
    Context context_;
    Object shifts_, roster_;
    std::int64_t until_=0;
    const Object& shift(std::string_view)const;
    const Object& member(std::string_view)const;
    Object read_shifts(std::string_view)const;
    Object read_roster(std::string_view,std::string_view,const Object&)const;
public:
    AttendanceWorkspace(ConsoleClient& p,Context c):provider_(p),context_(std::move(c)){}
    static bool selection_command(std::string_view c){return c=="hr-attendance-roster"||c=="hr-attendance-transition";}
    static bool pick_field(std::string_view c,std::size_t i){return selection_command(c)&&(i==0||(c=="hr-attendance-transition"&&(i==1||i==3)));}
    bool fresh(std::string_view,std::int64_t)const;
    void clear()noexcept{shifts_.clear();roster_.clear();until_=0;}
    void expire(std::int64_t now)noexcept{if(!fresh("hr-attendance-roster",now))clear();}
    std::string load(std::string_view,const std::function<std::int64_t()>&);
    std::vector<TargetChoice> choices(std::string_view,std::size_t,std::int64_t,std::string_view selected={})const;
    Object prepare(const WorkspaceAction&,std::vector<std::string>,std::int64_t)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t)const;
    std::string execute(WorkspaceActions&,const WorkspaceAction&,const Object&,DeskProof,const std::function<std::int64_t()>&);
};
}
