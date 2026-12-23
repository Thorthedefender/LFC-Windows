#pragma once
#include "workspace_actions.hpp"
#include <functional>
namespace lfc::api {
class RoleWorkspace {
    ConsoleClient& provider_; Context context_; Object roster_,review_;
    std::int64_t until_=0,review_until_=0;
    Object read_roster(std::string_view) const;
public:
    RoleWorkspace(ConsoleClient& p,Context c):provider_(p),context_(std::move(c)){}
    static bool read_command(std::string_view c){return c=="hr-role-roster";}
    static bool member_command(std::string_view c){return c=="hr-role-preview"||c=="hr-role-request";}
    static bool selection_command(std::string_view c){return member_command(c)||c=="hr-role-review"||c=="hr-role-approve"||c=="hr-role-commit";}
    static bool command(std::string_view c){return read_command(c)||selection_command(c);}
    static bool read_review(std::string_view c){return c=="hr-role-preview"||c=="hr-role-review";}
    static bool pick_field(std::string_view c,std::size_t i){return selection_command(c)&&(i==0||(member_command(c)&&i==1));}
    void clear()noexcept{roster_.clear();review_.clear();until_=review_until_=0;}
    void expire(std::int64_t now)noexcept{if(now>=until_||!context_.active(now))clear();else if(now>=review_until_)review_.clear();}
    bool fresh(std::string_view,std::int64_t)const;
    std::string load(std::string_view,const std::function<std::int64_t()>&);
    std::vector<TargetChoice> choices(std::string_view,std::size_t,std::int64_t,std::string_view selected={})const;
    Object prepare(const WorkspaceAction&,std::vector<std::string>,std::int64_t)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t)const;
    std::string execute(WorkspaceActions&,const WorkspaceAction&,const Object&,DeskProof,const std::function<std::int64_t()>&);
};
}
