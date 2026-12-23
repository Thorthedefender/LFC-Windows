#pragma once
#include "workspace_actions.hpp"
#include <functional>

namespace lfc::api {
class IdentityWorkspace {
    ConsoleClient& provider_;
    Context context_;
    Object roster_;
    std::int64_t until_=0;
    const Object& selected(std::string_view command,std::string_view id)const;
public:
    IdentityWorkspace(ConsoleClient& p,Context c):provider_(p),context_(std::move(c)){}
    static bool read_command(std::string_view c){return c=="hr-identity-roster";}
    static bool selection_command(std::string_view c){return c=="hr-invite-request"||c=="hr-invite-approve"||c=="hr-invite-issue"||c=="hr-offboard";}
    static bool pick_field(std::string_view c,std::size_t i){return c=="hr-invite-request"?i==2:selection_command(c)&&i==0;}
    static bool revision_field(std::string_view c,std::size_t i){return c!="hr-invite-request"&&selection_command(c)&&i==1;}
    bool fresh(std::int64_t now)const;
    void clear()noexcept{roster_.clear();until_=0;}
    void expire(std::int64_t now)noexcept{if(!fresh(now))clear();}
    std::string load(std::string_view proof,const std::function<std::int64_t()>&);
    std::vector<TargetChoice> choices(std::string_view,std::size_t,std::int64_t)const;
    std::string revision(std::string_view,std::string_view,std::int64_t)const;
    Object prepare(const WorkspaceAction&,std::vector<std::string>,std::int64_t)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t)const;
    std::string execute(WorkspaceActions&,const WorkspaceAction&,const Object&,DeskProof,const std::function<std::int64_t()>&);
};
}
