#include "workboard_workspace.hpp"
#include <algorithm>
#include <stdexcept>

namespace lfc::api {
namespace {
constexpr std::string_view dashboard="logistics:dashboard",advance="logistics:task-advance",retract="logistics:announcement-retract";
std::string label(const Task& t){return t.title+" / "+t.state+" / revision "+std::to_string(t.revision);}
bool has(const std::vector<TargetChoice>& rows,std::string_view value){return std::any_of(rows.begin(),rows.end(),[&](auto& r){return r.value==value;});}
std::string describe(const Dashboard& view){
    std::string out=view.truncated?"Limited owning operational view; mutations disabled.\r\n":"Current owning operational view.\r\n";
    out+="\r\nTASKS\r\n";for(auto& task:view.tasks)out+=label(task)+"\r\n";
    out+="\r\nANNOUNCEMENTS\r\n";for(auto& notice:view.announcements)out+=notice.title+"\r\n"+notice.body+"\r\n";
    out+="\r\nINVENTORY\r\n";for(auto& stock:view.inventory)out+=stock.name+" / "+std::to_string(stock.available)+" of "+std::to_string(stock.total)+" available\r\n";
    return out;
}
}
WorkboardWorkspace::WorkboardWorkspace(ConsoleClient& c,Transport& t,Context context):provider_(c,t,context.scope),context_(std::move(context)){}
bool WorkboardWorkspace::read_command(std::string_view c){return c==dashboard;}
bool WorkboardWorkspace::selection_command(std::string_view c){return c==advance||c==retract;}
bool WorkboardWorkspace::pick_field(std::string_view c,std::size_t i){return (c==advance&&(i==0||i==2))||(c==retract&&i==0);}
bool WorkboardWorkspace::fresh(std::string_view c,std::int64_t now)const{
    return snapshot_.has_value()&&context_.active(now)&&now<until_&&context_.hints.contains("staff.shift.read")&&(c!=retract||context_.hints.contains("staff.shift.manage"));
}
void WorkboardWorkspace::clear()noexcept{snapshot_.reset();until_=0;}
void WorkboardWorkspace::expire(std::int64_t now)noexcept{if(!fresh(dashboard,now))clear();}
std::string WorkboardWorkspace::load(std::string_view c,std::string_view proof,const std::function<std::int64_t()>& clock){
    clear();if(c!=dashboard||!context_.active(clock())||!context_.hints.contains("staff.shift.read"))throw std::runtime_error("Scoped workboard denied");
    auto view=provider_.dashboard(proof);if(!context_.active(clock()))throw std::runtime_error("Session expired");
    until_=std::min(context_.expires,clock()+30);snapshot_=std::move(view);return describe(*snapshot_);
}
const Task& WorkboardWorkspace::task(std::string_view id)const{
    if(!snapshot_)throw std::runtime_error("Current dashboard required");
    auto row=std::find_if(snapshot_->tasks.begin(),snapshot_->tasks.end(),[&](auto& r){return r.id==id;});
    if(row==snapshot_->tasks.end())throw std::runtime_error("Unknown current task");
    return *row;
}
const Notice& WorkboardWorkspace::notice(std::string_view id)const{
    if(!snapshot_)throw std::runtime_error("Current dashboard required");
    auto row=std::find_if(snapshot_->announcements.begin(),snapshot_->announcements.end(),[&](auto& r){return r.id==id;});
    if(row==snapshot_->announcements.end())throw std::runtime_error("Unknown current notice");
    return *row;
}
std::vector<TargetChoice> WorkboardWorkspace::transitions(const Task& row)const{
    std::vector<TargetChoice> out;
    if(row.state=="assigned")out.push_back({"in-progress","Start task"});
    if(row.state=="in-progress")out.push_back({"completed","Complete task"});
    if(!out.empty()&&context_.hints.contains("staff.shift.manage"))out.push_back({"cancelled","Cancel task"});
    return out;
}
std::vector<TargetChoice> WorkboardWorkspace::choices(std::string_view c,std::size_t i,std::int64_t now,std::string_view selected)const{
    std::vector<TargetChoice> out;if(!pick_field(c,i)||!fresh(c,now)||snapshot_->truncated)return out;
    if(c==advance&&i==0){for(auto& row:snapshot_->tasks)if(!transitions(row).empty())out.push_back({row.id,label(row)});}
    else if(c==advance&&i==2&&!selected.empty()){out=transitions(task(selected));}
    else if(c==retract){for(auto& row:snapshot_->announcements)out.push_back({row.id,row.title});}
    return out;
}
std::string WorkboardWorkspace::revision(std::string_view selected,std::int64_t now)const{
    if(!has(choices(advance,0,now),selected))throw std::runtime_error("Current task required");
    return std::to_string(task(selected).revision);
}
Object WorkboardWorkspace::prepare(const WorkspaceAction& a,std::vector<std::string> values,std::int64_t now)const{
    if(!selection_command(a.command)||!fresh(a.command,now)||!allowed(a,context_)||snapshot_->truncated||a.reg||values.size()!=a.fields.size())throw std::runtime_error("Current owning selection required");
    auto registered=std::find_if(actions().begin(),actions().end(),[&](auto& r){return r.command==a.command;});
    if(registered==actions().end()||registered->permission!=a.permission||registered->reg!=a.reg||registered->fields.size()!=a.fields.size())throw std::runtime_error("Unknown workboard action");
    for(std::size_t i=0;i<a.fields.size();++i)if(registered->fields[i].name!=a.fields[i].name||registered->fields[i].kind!=a.fields[i].kind)throw std::runtime_error("Unknown workboard field");
    if(!has(choices(a.command,0,now),values.at(0)))throw std::runtime_error("Unknown current target");
    if(a.command==advance){
        if(!has(choices(advance,2,now,values[0]),values.at(2)))throw std::runtime_error("Invalid current transition");
        values[1]=revision(values[0],now);
    }
    return parse_fields(a,values);
}
std::string WorkboardWorkspace::review(const WorkspaceAction& a,const Object& fields,std::int64_t now)const{
    if(!fresh(a.command,now))throw std::runtime_error("Review expired");
    std::vector<std::string> values;for(auto& f:a.fields){const auto& x=fields.at(f.name);values.push_back(f.kind==InputKind::text?x.as<std::string>():encode_json(x));}
    if(encode_json(Json{prepare(a,values,now)})!=encode_json(Json{fields}))throw std::runtime_error("Exact review required");
    if(a.command==advance){auto& t=task(values[0]);return "Review exact task transition\r\n"+label(t)+" ["+t.id+"]\r\nTarget: "+values[2]+"\r\nConfirm this synthetic operation?";}
    auto& n=notice(values[0]);return "Review exact notice withdrawal\r\n"+n.title+" ["+n.id+"]\r\n"+n.body+"\r\nConfirm withdrawal of this synthetic notice?";
}
std::string WorkboardWorkspace::execute(const WorkspaceAction& a,const Object& fields,std::string_view proof,const std::function<std::int64_t()>& clock){
    review(a,fields,clock());const auto deadline=until_;
    if(a.command==advance){
        auto before=task(fields.at("task").as<std::string>());auto target=fields.at("target").as<std::string>();
        clear();auto current=provider_.dashboard(proof);
        auto row=std::find_if(current.tasks.begin(),current.tasks.end(),[&](auto& t){return t.id==before.id;});
        if(current.truncated||row==current.tasks.end()||row->state!=before.state||row->revision!=before.revision||row->title!=before.title||clock()>=deadline||!context_.active(clock()))throw std::runtime_error("Current task changed");
        return "Owning Staff confirmed task "+provider_.advance_task(before.id,before.revision,target,proof)+".";
    }
    auto before=notice(fields.at("announcement").as<std::string>());clear();auto current=provider_.dashboard(proof);
    auto row=std::find_if(current.announcements.begin(),current.announcements.end(),[&](auto& n){return n.id==before.id;});
    if(current.truncated||row==current.announcements.end()||row->title!=before.title||row->body!=before.body||clock()>=deadline||!context_.active(clock()))throw std::runtime_error("Current notice changed");
    if(provider_.retract_notice(before.id,proof)!="retracted")throw std::runtime_error("Invalid owning withdrawal result");
    return "Owning Staff confirmed notice withdrawal.";
}
}
