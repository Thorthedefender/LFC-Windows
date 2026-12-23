#pragma once
#include "workspace_actions.hpp"
#include <functional>
namespace lfc::api {
class DepartmentWorkspace {
    ConsoleClient& provider_; Context context_; Object roster_, review_;
    std::int64_t until_=0,review_until_=0;
    Object read_roster(std::string_view proof)const;
    const Object& person(std::string_view)const;
public:
    DepartmentWorkspace(ConsoleClient& p,Context c):provider_(p),context_(std::move(c)){}
    static bool read_command(std::string_view c){return c=="hr-department-roster";}
    static bool selection_command(std::string_view c){return c=="hr-department-preview"||c=="hr-department-confirm";}
    static bool command(std::string_view c){return read_command(c)||selection_command(c);}
    static bool pick_field(std::string_view c,std::size_t i){return selection_command(c)&&i<2;}
    bool fresh(std::string_view,std::int64_t)const;
    void clear()noexcept{roster_.clear();review_.clear();until_=review_until_=0;}
    void expire(std::int64_t now)noexcept{if(!fresh("hr-department-roster",now))clear();else if(now>=review_until_)review_.clear();}
    std::string load(std::string_view,const std::function<std::int64_t()>&);
    std::vector<TargetChoice> choices(std::string_view,std::size_t,std::int64_t,std::string_view selected={})const;
    Object prepare(const WorkspaceAction&,std::vector<std::string>,std::int64_t)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t)const;
    std::string execute(WorkspaceActions&,const WorkspaceAction&,const Object&,DeskProof,const std::function<std::int64_t()>&);
};
}
