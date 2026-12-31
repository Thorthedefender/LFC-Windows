#include "program_workspace.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <sstream>
#include <iomanip>

namespace lfc::api {
namespace {
bool panel(std::string_view cmd){return cmd=="program-admin"||cmd.starts_with("panel-");}
bool vendor(std::string_view cmd){return cmd=="vendor-admin"||cmd.starts_with("vendor-");}
std::string permission(std::string_view cmd){return panel(cmd)?"staff.program.manage":"staff.vendor.manage";}
bool id(std::string_view s){
    if(s.size()!=36||s[14]!='4'||std::string_view("89ab").find(s[19])==std::string_view::npos)return false;
    for(std::size_t i=0;i<s.size();++i){if(i==8||i==13||i==18||i==23){if(s[i]!='-')return false;}else if(std::string_view("0123456789abcdef").find(s[i])==std::string_view::npos)return false;}return true;
}
std::string fee(std::int64_t n){
    std::ostringstream out;out<<"USD "<<n/100<<'.'<<std::setfill('0')<<std::setw(2)<<n%100<<" (allocation only, not settlement)";return out.str();
}
std::string title(const ProgramView& p,std::string_view application){
    auto row=std::find_if(p.applications.begin(),p.applications.end(),[&](auto& a){return a.id==application;});return row==p.applications.end()?"Application "+std::string(application):row->title;
}
std::string room(const ProgramView& p,std::string_view id){
    auto row=std::find_if(p.rooms.begin(),p.rooms.end(),[&](auto& room){return room.id==id;});return row==p.rooms.end()?"Room "+std::string(id):row->name;
}
std::string describe(const ProgramView& p){
    std::string out=p.truncated?"Limited owning program projection (more rows exist).\r\n":"Current scoped program projection.\r\n";
    out+="\r\nROOMS ("+std::to_string(p.rooms.size())+")\r\n";
    if(p.rooms.empty())out+="No rooms in this projection.\r\n";
    for(auto& r:p.rooms)out+=r.name+" / capacity "+std::to_string(r.capacity)+"\r\nRoom ref: "+r.id+"\r\n";
    out+="\r\nAPPLICATIONS ("+std::to_string(p.applications.size())+")\r\n";
    if(p.applications.empty())out+="No panel applications in this projection.\r\n";
    if(p.truncated)out+="Scheduling coverage incomplete; no scheduling choices from this projection.\r\n";
    else{
        auto pending=std::count_if(p.applications.begin(),p.applications.end(),[](const auto& a){return a.state=="pending";});
        auto unscheduled=std::count_if(p.applications.begin(),p.applications.end(),[&](const auto& a){
            return a.state=="approved"&&std::none_of(p.items.begin(),p.items.end(),[&](const auto& i){return i.application==a.id;});
        });
        out+="Pending reviews: "+std::to_string(pending)+"\r\nApproved with no existing program item: "+std::to_string(unscheduled)+
             "\r\nOwning provider rechecks scheduling eligibility.\r\n";
    }
    for(auto& a:p.applications)out+=a.title+" / "+a.state+" / "+std::to_string(a.minutes)+" min\r\nApplication ref: "+a.id+"\r\n";
    out+="\r\nSCHEDULE ("+std::to_string(p.items.size())+")\r\n";
    if(p.items.empty())out+="No scheduled items in this projection.\r\n";
    // Sort a display-only copy; retain the owning snapshot and command choices unchanged.
    auto ordered=p.items;
    std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){
        return a.starts==b.starts?a.id<b.id:a.starts<b.starts;
    });
    std::string day;
    for(const auto& i:ordered){
        auto utc_day=i.starts.substr(0,10);
        if(utc_day!=day){day=utc_day;out+="\r\n"+day+" (UTC)\r\n";}
        out+=title(p,i.application)+" / "+room(p,i.room)+" / "+i.state+" / revision "+std::to_string(i.revision)+"\r\n"+
             i.starts+" to "+i.ends+" UTC\r\nItem ref: "+i.id+"\r\nApplication ref: "+i.application+"\r\nRoom ref: "+i.room+"\r\n";
    }
    return out;
}
std::string describe(const VendorView& v){
    std::string out=v.truncated?"Limited owning vendor projection (more rows exist).\r\n":"Current scoped vendor projection.\r\n";
    out+="\r\nAPPLICATIONS ("+std::to_string(v.applications.size())+")\r\n";
    if(v.applications.empty())out+="No vendor applications in this projection.\r\n";
    if(v.truncated)out+="Vendor coverage incomplete; no management choices from this projection.\r\n";
    for(auto& a:v.applications){out+=a.name+" / "+a.kind+" / review "+a.review_state+" / "+a.allocation.value_or("not allocated")+"\r\nApplication ref: "+a.id+"\r\n";if(a.fee)out+=fee(*a.fee)+"\r\n";}
    return out;
}
template<class T> const T* find_row(const std::vector<T>& rows,std::string_view id){
    auto row=std::find_if(rows.begin(),rows.end(),[&](const T& r){return r.id==id;});return row==rows.end()?nullptr:&*row;
}
template<class T> bool same_row(const std::vector<T>& before,const std::vector<T>& after,std::string_view id){
    const auto* a=find_row(before,id);const auto* b=find_row(after,id);return a&&b&&*a==*b;
}
bool same_selected_program(const ProgramView& before,const ProgramView& after,std::string_view cmd,const Object& fields){
    if(before.truncated||after.truncated)return false;
    if(cmd=="panel-review"||cmd=="panel-schedule"){
        const auto& application=fields.at("application").as<std::string>();
        if(!same_row(before.applications,after.applications,application))return false;
        if(cmd=="panel-review")return true;
        const auto& selected_room=fields.at("room").as<std::string>();
        const auto& new_item=fields.at("item_id").as<std::string>();
        return same_row(before.rooms,after.rooms,selected_room)&&
            std::none_of(after.items.begin(),after.items.end(),[&](const auto& i){return i.application==application||i.id==new_item;});
    }
    const auto& item_id=fields.at("item_id").as<std::string>();
    const auto* item=find_row(before.items,item_id);
    return item&&same_row(before.items,after.items,item_id)&&same_row(before.rooms,after.rooms,item->room)&&
        same_row(before.applications,after.applications,item->application);
}
const ProgramChoice& by_value(const std::vector<ProgramChoice>& choices,std::string_view value){
    auto row=std::find_if(choices.begin(),choices.end(),[&](const auto& c){return c.value==value;});if(row==choices.end())throw std::runtime_error("Select a registered current target");return *row;
}
}
ProgramWorkspace::ProgramWorkspace(ConsoleClient& p,Context c,Transport* logistics):provider_(p,c.scope),context_(std::move(c)),hr_(p,context_),identity_(p,context_),attendance_(p,context_),departments_(p,context_),roles_(p,context_){if(logistics){workboard_.emplace(p,*logistics,context_);shifts_.emplace(p,*logistics,context_);}}
bool ProgramWorkspace::read_command(std::string_view c){return RoleWorkspace::read_command(c)||DepartmentWorkspace::read_command(c)||IdentityWorkspace::read_command(c)||HrWorkspace::read_command(c)||c=="program-admin"||c=="vendor-admin"||WorkboardWorkspace::read_command(c)||ShiftWorkspace::read_command(c);}
bool ProgramWorkspace::selection_command(std::string_view c){return RoleWorkspace::selection_command(c)||DepartmentWorkspace::selection_command(c)||AttendanceWorkspace::selection_command(c)||IdentityWorkspace::selection_command(c)||HrWorkspace::selection_command(c)||c=="panel-review"||c=="panel-schedule"||c=="panel-publish"||c=="panel-cancel"||c=="vendor-review"||c=="vendor-publish"||c=="vendor-cancel"||c=="vendor-verify"||WorkboardWorkspace::selection_command(c)||ShiftWorkspace::selection_command(c);}
bool ProgramWorkspace::pick_field(std::string_view c,std::size_t i){if(RoleWorkspace::selection_command(c))return RoleWorkspace::pick_field(c,i);if(DepartmentWorkspace::selection_command(c))return DepartmentWorkspace::pick_field(c,i);if(AttendanceWorkspace::selection_command(c))return AttendanceWorkspace::pick_field(c,i);if(IdentityWorkspace::selection_command(c))return IdentityWorkspace::pick_field(c,i);if(HrWorkspace::selection_command(c))return i==0; if(ShiftWorkspace::selection_command(c))return ShiftWorkspace::pick_field(c,i);if(WorkboardWorkspace::selection_command(c))return WorkboardWorkspace::pick_field(c,i);return c=="panel-schedule"?(i==1||i==2):selection_command(c)&&i==0;}
bool ProgramWorkspace::revision_field(std::string_view c,std::size_t i){return IdentityWorkspace::revision_field(c,i)||((HrWorkspace::selection_command(c)||c=="panel-publish"||c=="panel-cancel"||c=="logistics:task-advance")&&i==1);}
bool ProgramWorkspace::fresh(std::string_view c,std::int64_t now)const{
    if(RoleWorkspace::command(c))return roles_.fresh(c,now);
    if(DepartmentWorkspace::command(c))return departments_.fresh(c,now);
    if(AttendanceWorkspace::selection_command(c))return attendance_.fresh(c,now);
    if(IdentityWorkspace::read_command(c)||IdentityWorkspace::selection_command(c))return identity_.fresh(now);
    if(HrWorkspace::read_command(c)||HrWorkspace::selection_command(c))return hr_.fresh(now);
    if(ShiftWorkspace::read_command(c)||ShiftWorkspace::selection_command(c))return shifts_&&shifts_->fresh(c,now);
    if(WorkboardWorkspace::read_command(c)||WorkboardWorkspace::selection_command(c))return workboard_&&workboard_->fresh(c,now);
    if(!context_.active(now)||!context_.hints.contains(permission(c)))return false;
    return panel(c)?program_.has_value()&&now<program_until_:vendor(c)&&vendors_.has_value()&&now<vendor_until_;
}
void ProgramWorkspace::clear()noexcept{roles_.clear();departments_.clear();attendance_.clear();identity_.clear();hr_.clear();if(shifts_)shifts_->clear();if(workboard_)workboard_->clear();program_.reset();vendors_.reset();program_until_=vendor_until_=0;}
void ProgramWorkspace::expire(std::int64_t now)noexcept{
    roles_.expire(now);departments_.expire(now);attendance_.expire(now);identity_.expire(now);hr_.expire(now);
    if(shifts_)shifts_->expire(now);
    if(workboard_)workboard_->expire(now);
    if(!context_.active(now)||now>=program_until_){program_.reset();program_until_=0;}
    if(!context_.active(now)||now>=vendor_until_){vendors_.reset();vendor_until_=0;}
}
std::string ProgramWorkspace::load(std::string_view c,std::string_view proof,const std::function<std::int64_t()>& clock){
    if(RoleWorkspace::read_command(c))return roles_.load(proof,clock);
    if(DepartmentWorkspace::read_command(c))return departments_.load(proof,clock);
    if(c=="attendance-shifts")return attendance_.load(proof,clock);
    if(IdentityWorkspace::read_command(c))return identity_.load(proof,clock);
    if(HrWorkspace::read_command(c))return hr_.load(proof,clock);
    if(ShiftWorkspace::read_command(c)){if(!shifts_)throw std::runtime_error("Shift workspace unavailable");return shifts_->load(c,proof,clock);}
    if(WorkboardWorkspace::read_command(c)){if(!workboard_)throw std::runtime_error("Workboard unavailable");return workboard_->load(c,proof,clock);}
    if(!read_command(c)||!context_.active(clock())||!context_.hints.contains(permission(c)))throw std::runtime_error("Scoped projection denied");
    if(panel(c)){program_.reset();program_until_=0;auto p=provider_.program(proof);if(!context_.active(clock()))throw std::runtime_error("Session expired");program_until_=std::min(context_.expires,clock()+30);program_=std::move(p);return describe(*program_);}
    vendors_.reset();vendor_until_=0;auto v=provider_.vendors(proof);if(!context_.active(clock()))throw std::runtime_error("Session expired");vendor_until_=std::min(context_.expires,clock()+30);vendors_=std::move(v);return describe(*vendors_);
}
std::vector<ProgramChoice> ProgramWorkspace::choices(std::string_view c,std::size_t i,std::int64_t now,std::string_view selected)const{
    if(RoleWorkspace::selection_command(c))return roles_.choices(c,i,now,selected);
    if(DepartmentWorkspace::selection_command(c))return departments_.choices(c,i,now,selected);
    if(AttendanceWorkspace::selection_command(c))return attendance_.choices(c,i,now,selected);
    if(IdentityWorkspace::selection_command(c))return identity_.choices(c,i,now);
    if(HrWorkspace::selection_command(c))return i==0?hr_.choices(c,now):std::vector<ProgramChoice>{};
    if(ShiftWorkspace::selection_command(c))return shifts_?shifts_->choices(c,i,now):std::vector<ProgramChoice>{};
    if(WorkboardWorkspace::selection_command(c))return workboard_?workboard_->choices(c,i,now,selected):std::vector<ProgramChoice>{};
    std::vector<ProgramChoice> out;if(!pick_field(c,i)||!fresh(c,now))return out;
    if(panel(c)){
        const auto& p=*program_;if(p.truncated)return out;
        if(c=="panel-schedule"&&i==2){for(auto& r:p.rooms)out.push_back({r.id,r.name+" / capacity "+std::to_string(r.capacity)+" / Room ref: "+r.id});}
        else if(c=="panel-review"||c=="panel-schedule"){
            for(auto& a:p.applications){
                bool eligible=c=="panel-review"?a.state=="pending":a.state=="approved"&&std::none_of(p.items.begin(),p.items.end(),[&](auto& item){return item.application==a.id;});
                if(eligible)out.push_back({a.id,a.title+" / "+a.state+" / "+std::to_string(a.minutes)+" min / Application ref: "+a.id});
            }
        }else for(auto& item:p.items){
            bool eligible=c=="panel-publish"?item.state=="scheduled":item.state=="scheduled"||item.state=="published";
            if(eligible)out.push_back({item.id,title(p,item.application)+" / "+room(p,item.room)+" / "+item.state+" / rev "+std::to_string(item.revision)+" / "+item.starts+" to "+item.ends+" UTC / Item ref: "+item.id+" / Room ref: "+item.room});
        }
    }else if(!vendors_->truncated)for(auto& a:vendors_->applications){
        bool eligible=c=="vendor-review"?a.review_state=="pending":c=="vendor-publish"?a.review_state=="approved"&&a.allocation=="allocated"&&a.fee&&*a.fee==0:c=="vendor-cancel"?a.allocation=="allocated"||a.allocation=="published":(a.allocation=="allocated"||a.allocation=="published")&&a.fee&&*a.fee>0;
        if(eligible)out.push_back({a.id,a.name+" / "+a.review_state+" / "+a.allocation.value_or("not allocated")+
            (a.fee?" / "+fee(*a.fee):"")+" / Application ref: "+a.id});
    }
    return out;
}
std::string ProgramWorkspace::revision(std::string_view c,std::string_view selected,std::int64_t now)const{
    if(IdentityWorkspace::selection_command(c))return identity_.revision(c,selected,now);
    if(HrWorkspace::selection_command(c))return hr_.revision(c,selected,now);
    if(c=="logistics:task-advance"){if(!workboard_)throw std::runtime_error("Workboard unavailable");return workboard_->revision(selected,now);}
    if(!revision_field(c,1)||!fresh(c,now))throw std::runtime_error("Current program projection required");
    auto offered=choices(c,0,now);by_value(offered,selected);
    auto found=std::find_if(program_->items.begin(),program_->items.end(),[&](auto& item){return item.id==selected;});
    if(found==program_->items.end())throw std::runtime_error("Unknown item");
    return std::to_string(found->revision);
}
Object ProgramWorkspace::prepare(const WorkspaceAction& action,std::vector<std::string> values,std::int64_t now)const{
    if(RoleWorkspace::selection_command(action.command))return roles_.prepare(action,std::move(values),now);
    if(DepartmentWorkspace::selection_command(action.command))return departments_.prepare(action,std::move(values),now);
    if(AttendanceWorkspace::selection_command(action.command))return attendance_.prepare(action,std::move(values),now);
    if(IdentityWorkspace::selection_command(action.command))return identity_.prepare(action,std::move(values),now);
    if(HrWorkspace::selection_command(action.command))return hr_.prepare(action,std::move(values),now);
    if(ShiftWorkspace::selection_command(action.command)){if(!shifts_)throw std::runtime_error("Shift workspace unavailable");return shifts_->prepare(action,std::move(values),now);}
    if(WorkboardWorkspace::selection_command(action.command)){if(!workboard_)throw std::runtime_error("Workboard unavailable");return workboard_->prepare(action,std::move(values),now);}
    if(!selection_command(action.command)||!fresh(action.command,now)||!allowed(action,context_)||values.size()!=action.fields.size())throw std::runtime_error("Refresh scoped owning projection");
    auto registered=std::find_if(actions().begin(),actions().end(),[&](const auto& x){return x.command==action.command;});
    if(registered==actions().end()||registered->permission!=action.permission||registered->reg!=action.reg||registered->fields.size()!=action.fields.size())throw std::runtime_error("Unknown typed action");
    for(std::size_t i=0;i<action.fields.size();++i)if(registered->fields[i].name!=action.fields[i].name||registered->fields[i].kind!=action.fields[i].kind)throw std::runtime_error("Unknown typed field");
    for(std::size_t i=0;i<values.size();++i){
        if(pick_field(action.command,i)){auto offered=choices(action.command,i,now);by_value(offered,values[i]);}
        if(revision_field(action.command,i))values[i]=revision(action.command,values[0],now);
    }
    if(action.command=="panel-schedule"&&(!id(values[0])||!canonical_program_time(values[3])||!canonical_program_time(values[4])||values[3]>=values[4]))throw std::invalid_argument("Valid new item and UTC window required");
    return parse_fields(action,values);
}
std::string ProgramWorkspace::review(const WorkspaceAction& a,const Object& fields,std::int64_t now)const{
    if(RoleWorkspace::selection_command(a.command))return roles_.review(a,fields,now);
    if(DepartmentWorkspace::selection_command(a.command))return departments_.review(a,fields,now);
    if(AttendanceWorkspace::selection_command(a.command))return attendance_.review(a,fields,now);
    if(IdentityWorkspace::selection_command(a.command))return identity_.review(a,fields,now);
    if(HrWorkspace::selection_command(a.command))return hr_.review(a,fields,now);
    if(ShiftWorkspace::selection_command(a.command)){if(!shifts_)throw std::runtime_error("Shift workspace unavailable");return shifts_->review(a,fields,now);}
    if(WorkboardWorkspace::selection_command(a.command)){if(!workboard_)throw std::runtime_error("Workboard unavailable");return workboard_->review(a,fields,now);}
    if(!fresh(a.command,now))throw std::runtime_error("Refresh required");
    std::string out=a.label+"\r\n";
    for(std::size_t i=0;i<a.fields.size();++i){
        const auto& f=a.fields[i];const auto& value=fields.at(f.name);
        if(pick_field(a.command,i)){auto offered=choices(a.command,i,now);out+=by_value(offered,value.as<std::string>()).label+" ["+value.as<std::string>()+"]\r\n";}
        else out+=f.name+": "+encode_json(value)+"\r\n";
    }
    return out+"\r\nConfirm this exact synthetic operation? Owning provider rechecks scope and state.";
}
std::string ProgramWorkspace::execute(WorkspaceActions& ui,const WorkspaceAction& a,const Object& fields,DeskProof proof,const std::function<std::int64_t()>& clock){
    if(RoleWorkspace::selection_command(a.command))return roles_.execute(ui,a,fields,proof,clock);
    if(DepartmentWorkspace::selection_command(a.command))return departments_.execute(ui,a,fields,proof,clock);
    if(AttendanceWorkspace::selection_command(a.command))return attendance_.execute(ui,a,fields,proof,clock);
    if(IdentityWorkspace::selection_command(a.command))return identity_.execute(ui,a,fields,proof,clock);
    if(HrWorkspace::selection_command(a.command))return hr_.execute(ui,a,fields,proof,clock);
    if(ShiftWorkspace::selection_command(a.command)){if(!shifts_)throw std::runtime_error("Shift workspace unavailable");return shifts_->execute(ui,a,fields,proof,clock);}
    if(WorkboardWorkspace::selection_command(a.command)){if(!workboard_)throw std::runtime_error("Workboard unavailable");return workboard_->execute(a,fields,proof.staff,clock);}
    std::vector<std::string> values;for(auto& f:a.fields){const auto& v=fields.at(f.name);values.push_back(f.kind==InputKind::text?v.as<std::string>():encode_json(v));}
    auto expected=prepare(a,values,clock());if(encode_json(Json{expected})!=encode_json(Json{fields}))throw std::runtime_error("Exact reviewed operation required");
    // Consume the local observation before another owning read. Do not renew
    // the original confirmation deadline or dispatch against changed facts.
    const auto until=panel(a.command)?program_until_:vendor_until_;
    auto prior_program=std::move(program_);auto prior_vendors=std::move(vendors_);
    clear();
    bool unchanged=false;
    if(panel(a.command)&&prior_program){
        auto current=provider_.program(proof.staff);
        unchanged=same_selected_program(*prior_program,current,a.command,expected);
    }else if(vendor(a.command)&&prior_vendors){
        auto current=provider_.vendors(proof.staff);
        unchanged=!prior_vendors->truncated&&!current.truncated&&same_row(prior_vendors->applications,current.applications,expected.at("application").as<std::string>());
    }
    const auto now=clock();
    if(!unchanged||!context_.active(now)||now>=until)throw std::runtime_error("Reviewed target changed or expired; refresh and review again");
    // The owning provider still rechecks scope, state, and write eligibility.
    return present(ui.invoke(a,expected,proof));
}
}
