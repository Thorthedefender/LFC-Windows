#include "hr_workspace.hpp"
#include "program.hpp"
#include <algorithm>
#include <regex>
#include <stdexcept>
namespace lfc::api {
namespace {
void exact(const Object& o,std::initializer_list<const char*> keys){if(o.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](auto k){return !o.contains(k);}))throw std::runtime_error("Invalid HR projection");}
std::string str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::string label(const Object& o,const char* k){auto s=str(o,k);if(s.empty()||s.size()>400||std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;}))throw std::runtime_error("Invalid HR label");return s;}
std::string id(const Object& o,const char* k){auto s=str(o,k);static const std::regex re("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");if(!std::regex_match(s,re))throw std::runtime_error("Invalid HR identifier");return s;}
std::int64_t num(const Object& o,const char* k){auto n=o.at(k).as<std::int64_t>();if(n<0||n>9007199254740991LL)throw std::runtime_error("Invalid HR integer");return n;}
std::string digest(const Object& o){auto s=str(o,"review");if(s.size()!=64||s.find_first_not_of("0123456789abcdef")!=std::string::npos)throw std::runtime_error("Invalid HR review");return s;}
const Array& rows(const Object& o,const char* k){const auto& a=o.at(k).as<Array>();if(a.size()>100)throw std::runtime_error("Oversized HR projection");return a;}
std::string member(const Object& o){return label(o,"display_name")+" / "+label(o,"role")+" / "+str(o,"state")+" / membership "+id(o,"membership_id");}
std::string request(const Object& o){return label(o,"member")+" / "+label(o,"role")+" / "+label(o,"shift_name")+" / "+label(o,"department")+" / "+str(o,"starts_at")+" to "+str(o,"ends_at")+" UTC / "+std::to_string(num(o,"assigned"))+" of "+std::to_string(num(o,"capacity"))+(o.at("can_approve").as<bool>()?" / approval eligible":" / approval unavailable; owning Staff must check rejection")+" / shift "+id(o,"shift_id")+" / request "+id(o,"request_id");}
bool manager(const Context& c){return c.hints.contains("staff.shift.manage")&&c.hints.contains("staff.membership.read");}
void validate(const Object& o){
    exact(o,{"limited","personnel","departments","pending"});o.at("limited").as<bool>();
    std::set<std::string> seen;
    for(const auto& j:rows(o,"personnel")){const auto& r=j.as<Object>();exact(r,{"membership_id","display_name","role","state","revision"});
        auto state=str(r,"state");if(state!="active"&&state!="pending"&&state!="offboarded")throw std::runtime_error("Invalid HR state");
        if(!seen.insert(id(r,"membership_id")).second)throw std::runtime_error("Duplicate member");
        member(r);num(r,"revision");
    }
    seen.clear();for(const auto& j:rows(o,"departments")){const auto& r=j.as<Object>();exact(r,{"id","name"});if(!seen.insert(id(r,"id")).second)throw std::runtime_error("Duplicate department");label(r,"name");}
    seen.clear();for(const auto& j:rows(o,"pending")){const auto& r=j.as<Object>();exact(r,{"request_id","shift_id","shift_name","department","starts_at","ends_at","capacity","assigned","member","role","review","can_approve"});
        if(!seen.insert(id(r,"request_id")).second)throw std::runtime_error("Duplicate request");
        id(r,"shift_id");digest(r);label(r,"role");auto start=str(r,"starts_at"),end=str(r,"ends_at");auto cap=num(r,"capacity"),assigned=num(r,"assigned");
        if(!canonical_program_time(start)||!canonical_program_time(end)||start>=end||cap<1||cap>100||assigned>cap)throw std::runtime_error("Invalid shift");
        request(r);
    }
}
}
bool HrWorkspace::fresh(std::int64_t now)const{return !roster_.empty()&&manager(context_)&&context_.active(now)&&now<until_;}
std::string HrWorkspace::load(std::string_view proof,const std::function<std::int64_t()>& clock){
    clear();if(!manager(context_)||!context_.active(clock()))throw std::runtime_error("HR denied");
    auto data=provider_.invoke(context_.scope,"hr-roster",{},proof).as<Object>();validate(data);
    auto observed=clock();
    if(!context_.active(observed))throw std::runtime_error("HR session expired");
    // Sort only the returned bounded subset; the owning provider is responsible
    // for review eligibility and completeness.
    auto& personnel=std::get<Array>(data.at("personnel").value);
    auto rank=[](const Object& r){auto state=str(r,"state");return state=="active"?0:state=="pending"?1:2;};
    std::sort(personnel.begin(),personnel.end(),[&](const Json& left,const Json& right){
        const auto& a=left.as<Object>();const auto& b=right.as<Object>();
        if(rank(a)!=rank(b))return rank(a)<rank(b);
        auto name_a=str(a,"display_name"),name_b=str(b,"display_name");
        return name_a==name_b?id(a,"membership_id")<id(b,"membership_id"):name_a<name_b;
    });
    auto& pending=std::get<Array>(data.at("pending").value);
    std::sort(pending.begin(),pending.end(),[](const Json& left,const Json& right){
        const auto& a=left.as<Object>();const auto& b=right.as<Object>();
        auto start_a=str(a,"starts_at"),start_b=str(b,"starts_at");
        return start_a==start_b?id(a,"request_id")<id(b,"request_id"):start_a<start_b;
    });
    until_=std::min(context_.expires,observed+30);roster_=std::move(data);
    std::string out=roster_.at("limited").as<bool>()?"Limited HR roster; writes disabled.\r\n":"Current scoped HR roster.\r\n";
    out+="\r\nDepartments ("+std::to_string(rows(roster_,"departments").size())+")\r\n";
    for(auto& j:rows(roster_,"departments"))out+=label(j.as<Object>(),"name")+" / department "+id(j.as<Object>(),"id")+"\r\n";
    out+="\r\nPersonnel ("+std::to_string(rows(roster_,"personnel").size())+")\r\n";
    if(roster_.at("limited").as<bool>())out+="Returned personnel only; counts are not event totals.\r\n";
    const auto& people=rows(roster_,"personnel");
    auto group=[&](std::string_view state,std::string_view title){
        auto count=std::count_if(people.begin(),people.end(),[&](const Json& j){return str(j.as<Object>(),"state")==state;});
        out+=std::string(title)+" ("+std::to_string(count)+")\r\n";
        for(auto& j:people)if(str(j.as<Object>(),"state")==state)out+=member(j.as<Object>())+"\r\n";
    };
    group("active","Active personnel");group("pending","Pending memberships");group("offboarded","Offboarded personnel");
    const auto& requests=rows(roster_,"pending");
    out+="\r\nPending volunteer requests ("+std::to_string(requests.size())+")\r\n";
    if(requests.empty())out+="No pending volunteer requests in this projection.\r\n";
    std::string day;
    for(auto& j:requests){
        const auto& r=j.as<Object>();auto next=str(r,"starts_at").substr(0,10);
        if(day!=next){day=next;out+=day+" (UTC)\r\n";}
        out+=request(r)+"\r\n";
    }
    return out;
}
const Object& HrWorkspace::selected(std::string_view cmd,std::string_view target)const{
    auto pending=cmd=="hr-shift-review";auto key=pending?"request_id":"membership_id";
    for(auto& j:rows(roster_,pending?"pending":"personnel")){auto& r=j.as<Object>();if(str(r,key)==target&&(pending||str(r,"state")=="active"))return r;}
    throw std::runtime_error("Current HR selection required");
}
std::vector<TargetChoice> HrWorkspace::choices(std::string_view cmd,std::int64_t now)const{
    std::vector<TargetChoice> out;if(!selection_command(cmd)||!fresh(now)||roster_.at("limited").as<bool>())return out;
    bool pending=cmd=="hr-shift-review";for(auto& j:rows(roster_,pending?"pending":"personnel")){auto& r=j.as<Object>();if(pending||str(r,"state")=="active")out.push_back({str(r,pending?"request_id":"membership_id"),pending?request(r):member(r)});}
    return out;
}
std::string HrWorkspace::revision(std::string_view cmd,std::string_view target,std::int64_t now)const{
    auto current=choices(cmd,now);if(std::none_of(current.begin(),current.end(),[&](auto& r){return r.value==target;}))throw std::runtime_error("Refresh exact HR target");
    auto& r=selected(cmd,target);return cmd=="hr-shift-review"?digest(r):std::to_string(num(r,"revision"));
}
Object HrWorkspace::prepare(const WorkspaceAction& a,std::vector<std::string> values,std::int64_t now)const{
    if(!selection_command(a.command)||!fresh(now)||values.size()!=3||a.reg||!allowed(a,context_))throw std::runtime_error("Refresh HR roster");
    auto known=std::find_if(actions().begin(),actions().end(),[&](auto& r){return r.command==a.command;});
    if(known==actions().end()||known->permission!=a.permission||known->fields.size()!=a.fields.size())throw std::runtime_error("Invalid HR operation");
    for(std::size_t i=0;i<a.fields.size();++i)if(known->fields[i].name!=a.fields[i].name||known->fields[i].kind!=a.fields[i].kind)throw std::runtime_error("Invalid HR field");
    values[1]=revision(a.command,values[0],now);
    if(a.command=="hr-shift-review"&&values[2]=="true"&&!selected(a.command,values[0]).at("can_approve").as<bool>())throw std::runtime_error("Current shift cannot be approved");
    if(a.command=="hr-personnel-label"){auto& s=values[2];if(s.empty()||s.size()>400||s.front()==' '||s.back()==' '||std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;}))throw std::runtime_error("Invalid personnel label");}
    return parse_fields(a,values);
}
std::string HrWorkspace::review(const WorkspaceAction& a,const Object& f,std::int64_t now)const{
    std::vector<std::string> values;for(auto& field:a.fields){const auto& v=f.at(field.name);values.push_back(field.kind==InputKind::text?v.as<std::string>():encode_json(v));}
    if(encode_json(Json{prepare(a,values,now)})!=encode_json(Json{f}))throw std::runtime_error("Exact HR review required");
    auto offered=choices(a.command,now);auto entry=std::find_if(offered.begin(),offered.end(),[&](const auto& choice){return choice.value==values[0];});
    if(entry==offered.end())throw std::runtime_error("Refresh exact HR target");
    bool pending=a.command=="hr-shift-review";
    return a.label+"\r\n"+entry->label+"\r\n"+(pending?(values[2]=="true"?"Approve":"Reject"):"New display label: "+values[2])+"\r\nConfirm this exact synthetic operation?";
}
std::string HrWorkspace::execute(WorkspaceActions& ui,const WorkspaceAction& a,const Object& f,DeskProof proof,const std::function<std::int64_t()>& clock){
    review(a,f,clock());
    // Preserve the original deadline and consume the local observation before
    // refreshing. Compare the entire selected row, not just a displayed label.
    const auto until=until_;
    const bool pending=a.command=="hr-shift-review";
    const auto target=f.at(pending?"request_id":"membership_id").as<std::string>();
    const auto prior=encode_json(Json{selected(a.command,target)});
    clear();
    auto current=provider_.invoke(context_.scope,"hr-roster",{},proof.staff).as<Object>();
    validate(current);
    bool matches=false;
    if(!current.at("limited").as<bool>()){
        for(const auto& entry:rows(current,pending?"pending":"personnel")){
            const auto& row=entry.as<Object>();
            if(str(row,pending?"request_id":"membership_id")==target){
                matches=encode_json(entry)==prior;
                break;
            }
        }
    }
    auto now=clock();
    if(!matches||!manager(context_)||!context_.active(now)||now>=until)
        throw std::runtime_error("Reviewed HR target changed or expired; refresh and review again");
    auto response=ui.invoke(a,f,proof).as<Object>();exact(response,{"state"});
    auto state=str(response,"state");if(a.command=="hr-personnel-label"?state!="updated":state!=(f.at("approve").as<bool>()?"approved":"rejected"))throw std::runtime_error("Owning HR mutation not confirmed");
    return "Owning HR operation: "+state;
}
}
