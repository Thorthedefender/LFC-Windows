#include "shift_workspace.hpp"
#include <algorithm>
#include <stdexcept>
namespace lfc::api {
namespace {
constexpr std::string_view read="shifts",apply="shift-apply",assign="shift-assign";
std::string name(const Shift& row){return row.name+" / "+row.starts+" to "+row.ends+" UTC / capacity "+std::to_string(row.capacity)+" / department "+row.department+" / shift "+row.id;}
std::string name(const Member& row){return row.role+" / membership "+row.id;}
bool equal(const Shift& a,const Shift& b){return a.id==b.id&&a.department==b.department&&a.name==b.name&&a.starts==b.starts&&a.ends==b.ends&&a.capacity==b.capacity;}
bool equal(const Member& a,const Member& b){return a.id==b.id&&a.role==b.role&&a.state==b.state&&a.actor==b.actor;}
bool has(const std::vector<TargetChoice>& rows,std::string_view value){return std::any_of(rows.begin(),rows.end(),[&](auto& r){return r.value==value;});}
}
ShiftWorkspace::ShiftWorkspace(ConsoleClient& c,Transport& t,Context context):provider_(c,t,context.scope),context_(std::move(context)){}
bool ShiftWorkspace::read_command(std::string_view cmd){return cmd==read;}
bool ShiftWorkspace::selection_command(std::string_view cmd){return cmd==apply||cmd==assign;}
bool ShiftWorkspace::pick_field(std::string_view cmd,std::size_t i){return selection_command(cmd)&&(i==0||(cmd==assign&&i==1));}
bool ShiftWorkspace::fresh(std::string_view cmd,std::int64_t now)const{
    return loaded_&&context_.active(now)&&now<until_&&context_.hints.contains("staff.shift.read")&&
      (cmd!=assign||(context_.hints.contains("staff.shift.manage")&&context_.hints.contains("staff.membership.read")));
}
void ShiftWorkspace::clear()noexcept{shifts_.clear();members_.clear();loaded_=limited_=member_limited_=member_available_=false;until_=0;}
void ShiftWorkspace::expire(std::int64_t now)noexcept{if(!fresh(read,now))clear();}
std::string ShiftWorkspace::load(std::string_view cmd,std::string_view proof,const std::function<std::int64_t()>& clock){
    clear();if(cmd!=read||!context_.active(clock())||!context_.hints.contains("staff.shift.read"))throw std::runtime_error("Scoped shift view denied");
    shifts_=provider_.shifts(proof);limited_=shifts_.size()>100;
    if(limited_)shifts_.resize(100);
    // Keep the same returned subset; order only the retained rows for review.
    std::sort(shifts_.begin(),shifts_.end(),[](const Shift& a,const Shift& b){return a.starts==b.starts?a.id<b.id:a.starts<b.starts;});
    if(context_.hints.contains("staff.shift.manage")&&context_.hints.contains("staff.membership.read")){
        try{members_=provider_.members(proof);member_limited_=members_.size()>100;member_available_=!member_limited_;if(member_limited_)members_.resize(100);}
        catch(...){members_.clear();member_available_=false;}
    }
    if(!context_.active(clock())){clear();throw std::runtime_error("Session expired");}
    until_=std::min(context_.expires,clock()+30);loaded_=true;
    std::string out=limited_?"Limited current shift projection; actions disabled.\r\n":"Current scoped shifts.\r\n";
    out+="Shifts shown: "+std::to_string(shifts_.size())+"\r\n";
    if(shifts_.empty())out+="No accessible shifts.\r\n";
    std::string day;
    for(const auto& row:shifts_){
        auto next=row.starts.substr(0,10);
        if(next!=day){day=next;out+="\r\n"+day+" (UTC)\r\n";}
        out+=name(row)+"\r\n";
    }
    out+="\r\nListed capacity is the maximum, not open places. Owning provider verifies capacity and overlap.\r\n";
    if(context_.hints.contains("staff.shift.manage")){
        if(!member_available_)out+="Complete current authorized staff membership list unavailable; assignment disabled.\r\n";
        else{out+="\r\nActive eligible member references\r\n";for(auto& row:members_)if(row.state=="active")out+=name(row)+"\r\n";}
    }
    return out;
}
const Shift& ShiftWorkspace::shift(std::string_view id)const{
    auto row=std::find_if(shifts_.begin(),shifts_.end(),[&](auto& r){return r.id==id;});
    if(row==shifts_.end())throw std::runtime_error("Current shift required");
    return *row;
}
const Member& ShiftWorkspace::member(std::string_view id)const{
    auto row=std::find_if(members_.begin(),members_.end(),[&](auto& r){return r.id==id&&r.state=="active";});
    if(row==members_.end())throw std::runtime_error("Current active member required");
    return *row;
}
std::vector<TargetChoice> ShiftWorkspace::choices(std::string_view cmd,std::size_t i,std::int64_t now)const{
    std::vector<TargetChoice> out;if(!pick_field(cmd,i)||!fresh(cmd,now)||limited_||(cmd==assign&&!member_available_))return out;
    if(i==0){for(auto& r:shifts_)out.push_back({r.id,name(r)});}
    else for(auto& r:members_)if(r.state=="active")out.push_back({r.id,name(r)});
    return out;
}
Object ShiftWorkspace::prepare(const WorkspaceAction& action,std::vector<std::string> values,std::int64_t now)const{
    if(!selection_command(action.command)||!fresh(action.command,now)||!allowed(action,context_)||action.reg||values.size()!=action.fields.size())throw std::runtime_error("Refresh current shift selection");
    auto known=std::find_if(actions().begin(),actions().end(),[&](auto& a){return a.command==action.command;});
    if(known==actions().end()||known->permission!=action.permission||known->reg!=action.reg||known->fields.size()!=action.fields.size())throw std::runtime_error("Invalid shift action");
    for(std::size_t i=0;i<action.fields.size();++i){
        if(known->fields[i].name!=action.fields[i].name||known->fields[i].kind!=action.fields[i].kind||!has(choices(action.command,i,now),values[i]))throw std::runtime_error("Exact current shift selection required");
    }
    return parse_fields(action,values);
}
std::string ShiftWorkspace::review(const WorkspaceAction& a,const Object& fields,std::int64_t now)const{
    std::vector<std::string> values;for(auto& f:a.fields)values.push_back(fields.at(f.name).as<std::string>());
    if(encode_json(Json{prepare(a,values,now)})!=encode_json(Json{fields}))throw std::runtime_error("Exact shift review required");
    auto& shift_row=shift(values[0]);
    std::string out=a.label+"\r\n"+name(shift_row)+" ["+shift_row.id+"]\r\n";
    if(a.command==assign)out+=name(member(values[1]))+"\r\n";
    return out+"\r\nConfirm exact synthetic operation? The owning provider rechecks scope, capacity and overlap.";
}
std::string ShiftWorkspace::execute(WorkspaceActions& ui,const WorkspaceAction& a,const Object& fields,DeskProof proof,const std::function<std::int64_t()>& clock){
    review(a,fields,clock());auto chosen=shift(fields.at("shift").as<std::string>());std::optional<Member> selected;
    if(a.command==assign)selected=member(fields.at("member").as<std::string>());
    auto expiry=until_;clear();
    auto current=provider_.shifts(proof.staff);
    if(current.size()>100||std::none_of(current.begin(),current.end(),[&](auto& row){return equal(row,chosen);}))throw std::runtime_error("Current shift changed");
    if(selected){
        auto roster=provider_.members(proof.staff);
        if(roster.size()>100||std::none_of(roster.begin(),roster.end(),[&](auto& row){return equal(row,*selected);}))throw std::runtime_error("Current member changed");
    }
    if(clock()>=expiry||!context_.active(clock()))throw std::runtime_error("Exact review expired");
    auto response=ui.invoke(a,fields,proof);const auto& result=response.as<Object>();auto state=result.at("state").as<std::string>();
    if(a.command==apply){
        if(result.size()!=2||!result.contains("id")||(state!="pending"&&state!="approved"&&state!="rejected"))throw std::runtime_error("Invalid owning request result");
        auto request=result.at("id").as<std::string>();
        if(request.size()!=36||request[14]!='4'||std::string_view("89ab").find(request[19])==std::string_view::npos)throw std::runtime_error("Invalid owning request ID");
        for(std::size_t i=0;i<request.size();++i)if((i==8||i==13||i==18||i==23)?request[i]!='-':std::string_view("0123456789abcdef").find(request[i])==std::string_view::npos)throw std::runtime_error("Invalid owning request ID");
        return "Owning shift request: "+state+"\r\nRequest reference: "+request;
    }
    if(result.size()!=1||(state!="assigned"&&state!="already-assigned"&&state!="full"&&state!="conflict"&&state!="edition-closed"&&state!="not-found"))throw std::runtime_error("Invalid owning assignment result");
    return "Owning assignment result: "+state;
}
}
