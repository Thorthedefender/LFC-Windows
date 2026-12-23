#include "attendance_workspace.hpp"
#include "program.hpp"
#include <algorithm>
#include <regex>
#include <stdexcept>

namespace lfc::api {
namespace {
[[noreturn]] void deny(){throw std::runtime_error("Attendance review denied");}
void exact(const Object& o,std::initializer_list<const char*> keys){if(o.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](auto k){return !o.contains(k);}))deny();}
std::string str(const Object& o,const char* key){return o.at(key).as<std::string>();}
std::string id(std::string s){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");if(!std::regex_match(s,r))deny();return s;}
std::string label(std::string s){if(s.empty()||s.size()>400||std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;}))deny();return s;}
std::int64_t number(const Object& o,const char* key){auto n=o.at(key).as<std::int64_t>();if(n<0||n>9007199254740991LL)deny();return n;}
std::string hash(const Object& o){auto s=str(o,"review");if(s.size()!=64||s.find_first_not_of("0123456789abcdef")!=std::string::npos)deny();return s;}
const Array& bounded(const Object& o,const char* key){const auto& r=o.at(key).as<Array>();if(r.size()>100)deny();return r;}
bool has(const std::vector<TargetChoice>& r,std::string_view id){return std::any_of(r.begin(),r.end(),[&](auto& x){return x.value==id;});}
std::string describe_shift(const Object& o){return label(str(o,"name"))+" / "+str(o,"starts_at")+" to "+str(o,"ends_at")+" UTC / capacity "+std::to_string(number(o,"capacity"));}
std::string describe_member(const Object& o){return label(str(o,"display_name"))+" / "+label(str(o,"role"))+" / "+str(o,"state");}
void disambiguate(std::vector<TargetChoice>& r){std::map<std::string,int> counts;for(auto& x:r)++counts[x.label];for(auto& x:r)if(counts[x.label]>1)x.label+=" ["+x.value+"]";}
const Object& find(const Array& rows,const char* key,std::string_view value){for(auto& r:rows){auto& o=r.as<Object>();if(str(o,key)==value)return o;}deny();}
bool authorized(const Context& c){return c.hints.contains("staff.shift.read")&&c.hints.contains("staff.shift.manage")&&c.hints.contains("staff.membership.read");}
std::string chosen_label(const std::vector<TargetChoice>& rows,std::string_view id){for(auto& r:rows)if(r.value==id)return r.label;deny();}
void same(const Object& a,const Object& b){if(encode_json(Json{a})!=encode_json(Json{b}))deny();}
}
Object AttendanceWorkspace::read_shifts(std::string_view proof)const{
    auto root=provider_.invoke(context_.scope,"shifts",{},proof).as<Object>();exact(root,{"items"});
    std::set<std::string> ids;
    for(auto& j:bounded(root,"items")){
        auto& r=j.as<Object>();exact(r,{"id","department_id","name","starts_at","ends_at","capacity"});
        if(!ids.insert(id(str(r,"id"))).second)deny();
        id(str(r,"department_id"));auto cap=number(r,"capacity");auto a=str(r,"starts_at"),b=str(r,"ends_at");
        if(cap<1||cap>100||!canonical_program_time(a)||!canonical_program_time(b)||a>=b)deny();
        describe_shift(r);
    }
    return root;
}
Object AttendanceWorkspace::read_roster(std::string_view selected,std::string_view proof,const Object& shifts)const{
    auto r=provider_.invoke(context_.scope,"hr-attendance-roster",{{"shift_id",Json{std::string(selected)}}},proof).as<Object>();
    exact(r,{"shift_id","shift_name","department","starts_at","ends_at","limited","personnel"});
    auto& s=find(bounded(shifts,"items"),"id",selected);
    if(str(r,"shift_id")!=selected||str(r,"shift_name")!=str(s,"name")||str(r,"starts_at")!=str(s,"starts_at")||str(r,"ends_at")!=str(s,"ends_at"))deny();
    label(str(r,"department"));bool limited=r.at("limited").as<bool>();std::set<std::string> ids;
    for(auto& j:bounded(r,"personnel")){
        auto& m=j.as<Object>();exact(m,{"membership_id","display_name","role","state","revision","updated_at","eligible","review"});
        if(!ids.insert(id(str(m,"membership_id"))).second)deny();
        describe_member(m);hash(m);auto state=str(m,"state");auto rev=number(m,"revision");
        auto& e=bounded(m,"eligible");if(e.size()>1||(limited&&!e.empty()))deny();
        bool blank=std::holds_alternative<std::nullptr_t>(m.at("updated_at").value);
        auto target=e.empty()?std::string{}:e[0].as<std::string>();
        if(!e.empty()&&target.empty())deny();
        if(state=="scheduled"){if(rev!=0||!blank||(!target.empty()&&target!="present"&&target!="no-show"))deny();}
        else if(state=="present"||state=="checked-out"||state=="no-show"){
            if(rev!=(state=="checked-out"?2:1)||blank||number(m,"updated_at")>4102444800LL)deny();
            if(state=="present"?(!target.empty()&&target!="checked-out"):!target.empty())deny();
        }else deny();
    }
    return r;
}
const Object& AttendanceWorkspace::shift(std::string_view s)const{return find(bounded(shifts_,"items"),"id",s);}
const Object& AttendanceWorkspace::member(std::string_view m)const{return find(bounded(roster_,"personnel"),"membership_id",m);}
bool AttendanceWorkspace::fresh(std::string_view c,std::int64_t now)const{
    return authorized(context_)&&context_.active(now)&&now<until_&&!shifts_.empty()&&
        (c=="hr-attendance-roster"||(c=="hr-attendance-transition"&&!roster_.empty()&&!roster_.at("limited").as<bool>()));
}
std::string AttendanceWorkspace::load(std::string_view p,const std::function<std::int64_t()>& clock){
    clear();if(!authorized(context_)||!context_.active(clock()))deny();
    auto deadline=std::min(context_.expires,clock()+30);
    auto rows=read_shifts(p);if(clock()>=deadline||!context_.active(clock()))deny();
    shifts_=std::move(rows);until_=deadline;return "Current scoped shifts. Choose Attendance roster, then select the exact shift.";
}
std::vector<TargetChoice> AttendanceWorkspace::choices(std::string_view c,std::size_t i,std::int64_t now,std::string_view selected)const{
    std::vector<TargetChoice> out;if(!pick_field(c,i)||!fresh(c,now))return out;
    if(i==0){for(auto& j:bounded(shifts_,"items")){auto& row=j.as<Object>();out.push_back({str(row,"id"),describe_shift(row)});}disambiguate(out);
        if(c=="hr-attendance-transition"){auto chosen=str(roster_,"shift_id");std::erase_if(out,[&](auto& x){return x.value!=chosen;});}}
    else if(i==1){for(auto& j:bounded(roster_,"personnel")){auto& row=j.as<Object>();out.push_back({str(row,"membership_id"),describe_member(row)});}disambiguate(out);std::erase_if(out,[&](auto& x){return bounded(member(x.value),"eligible").empty();});}
    else if(i==3&&!selected.empty()){for(auto& j:bounded(member(selected),"eligible")){auto s=j.as<std::string>();out.push_back({s,s});}}
    return out;
}
Object AttendanceWorkspace::prepare(const WorkspaceAction& a,std::vector<std::string> v,std::int64_t now)const{
    if(!selection_command(a.command)||!fresh(a.command,now)||!allowed(a,context_)||a.reg||v.size()!=a.fields.size()||v.empty()||!has(choices(a.command,0,now),v[0]))deny();
    auto known=std::find_if(actions().begin(),actions().end(),[&](auto& x){return x.command==a.command;});
    if(known==actions().end()||known->permission!=a.permission||known->fields.size()!=a.fields.size())deny();
    for(size_t i=0;i<a.fields.size();++i)if(a.fields[i].name!=known->fields[i].name||a.fields[i].kind!=known->fields[i].kind)deny();
    if(a.command=="hr-attendance-roster")return {{"shift_id",Json{v[0]}}};
    if(v.size()!=4||!has(choices(a.command,1,now),v[1])||!has(choices(a.command,3,now,v[1]),v[3]))deny();
    v[2]=hash(member(v[1]));return parse_fields(a,v);
}
std::string AttendanceWorkspace::review(const WorkspaceAction& a,const Object& f,std::int64_t now)const{
    std::vector<std::string> v;for(auto& field:a.fields)v.push_back(str(f,field.name.c_str()));same(prepare(a,v,now),f);
    auto out=chosen_label(choices(a.command,0,now),v[0]);
    if(a.command=="hr-attendance-roster")return out;
    return out+"\r\nDepartment: "+str(roster_,"department")+"\r\n"+chosen_label(choices(a.command,1,now),v[1])+
        "\r\nTransition: "+v[3]+"\r\nConfirm exact synthetic attendance operation?";
}
std::string AttendanceWorkspace::execute(WorkspaceActions& ui,const WorkspaceAction& a,const Object& f,DeskProof p,const std::function<std::int64_t()>& clock){
    review(a,f,clock());auto previous=shifts_,roster=roster_;auto deadline=until_;auto selected=str(f,"shift_id");clear();
    auto current=read_shifts(p.staff);same(current,previous);
    auto current_roster=read_roster(selected,p.staff,current);
    if(clock()>=deadline||!context_.active(clock()))deny();
    if(a.command=="hr-attendance-roster"){
        shifts_=std::move(current);roster_=std::move(current_roster);until_=deadline;
        std::string out=label(str(roster_,"shift_name"))+" / "+label(str(roster_,"department"))+"\r\n";
        std::vector<TargetChoice> rows;for(auto& j:bounded(roster_,"personnel"))rows.push_back({str(j.as<Object>(),"membership_id"),describe_member(j.as<Object>())});
        disambiguate(rows);for(auto& row:rows)out+=row.label+"\r\n";
        return out+(roster_.at("limited").as<bool>()?"Limited roster, transitions disabled.":"Choose Review attendance transition while this roster is fresh.");
    }
    same(current_roster,roster);
    auto response=ui.invoke(a,f,{p.staff,{}}).as<Object>();exact(response,{"state"});
    if(str(response,"state")!=str(f,"target"))deny();
    return "Owning attendance committed: "+str(response,"state");
}
}
