#pragma once
#include "workspace_actions.hpp"
#include <functional>

namespace lfc::api {
class HrWorkspace {
    ConsoleClient& provider_;
    Context context_;
    Object roster_;
    std::int64_t until_=0;
    const Object& selected(std::string_view command,std::string_view id)const;
public:
    HrWorkspace(ConsoleClient& p,Context c):provider_(p),context_(std::move(c)){}
    static bool read_command(std::string_view c){return c=="hr-roster";}
    static bool selection_command(std::string_view c){return c=="hr-personnel-label"||c=="hr-shift-review";}
    bool fresh(std::int64_t now)const;
    void clear()noexcept{roster_.clear();until_=0;}
    void expire(std::int64_t now)noexcept{if(!fresh(now))clear();}
    std::string load(std::string_view proof,const std::function<std::int64_t()>& clock);
    std::vector<TargetChoice> choices(std::string_view cmd,std::int64_t now)const;
    std::string revision(std::string_view cmd,std::string_view id,std::int64_t now)const;
    Object prepare(const WorkspaceAction&,std::vector<std::string> values,std::int64_t now)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t now)const;
    std::string execute(WorkspaceActions&,const WorkspaceAction&,const Object&,DeskProof,const std::function<std::int64_t()>&);
};
}
