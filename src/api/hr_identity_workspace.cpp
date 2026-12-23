#include "hr_identity_workspace.hpp"
#include <algorithm>
#include <map>
#include <regex>
#include <stdexcept>

namespace lfc::api {
namespace {
[[noreturn]] void deny(){throw std::runtime_error("Identity HR review denied");}
void exact(const Object& o,std::initializer_list<const char*> keys){if(o.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](auto k){return !o.contains(k);}))deny();}
std::string str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::string label(std::string s){if(s.empty()||s.size()>400||s.front()==' '||s.back()==' '||std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;}))deny();return s;}
std::string id(std::string s){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");if(!std::regex_match(s,r))deny();return s;}
std::string hash(const Object& o){auto s=str(o,"review");if(s.size()!=64||s.find_first_not_of("0123456789abcdef")!=std::string::npos)deny();return s;}
std::int64_t expiry(const Object& o){auto n=o.at("expires_at").as<std::int64_t>();if(n<1||n>4102444800LL)deny();return n;}
bool flag(const Object& o,const char* k){return o.at(k).as<bool>();}
const Array& rows(const Object& o,const char* k){const auto& a=o.at(k).as<Array>();if(a.size()>100)deny();return a;}
bool manager(const Context& c){return c.hints.contains("staff.membership.read")&&(c.hints.contains("staff.membership.grant")||c.hints.contains("staff.membership.revoke"));}
std::string target_label(const Object& o,bool invite){
    std::string s=label(str(o,"display_name"))+" / "+label(str(o,"role"))+" / "+str(o,"state");
    if(invite){s+=" / Requested by "+label(str(o,"requester"));auto& who=o.at("approver");
        if(!std::holds_alternative<std::nullptr_t>(who.value))s+=" / Approved by "+label(who.as<std::string>());
        s+=" / expiry UTC epoch "+std::to_string(expiry(o));}
    return s;
}
bool eligible(const Object& r,std::string_view c){
    return c=="hr-invite-approve"?flag(r,"can_approve"):c=="hr-invite-issue"?flag(r,"can_issue"):c=="hr-offboard"&&flag(r,"can_offboard");
}
void validate(const Object& o){
    exact(o,{"limited","can_request","roles","pending","offboard"});flag(o,"limited");flag(o,"can_request");
    std::set<std::string> seen;for(auto& j:rows(o,"roles")){auto role=label(j.as<std::string>());if(!seen.insert(role).second)deny();}
    seen.clear();for(auto& j:rows(o,"pending")){auto& r=j.as<Object>();exact(r,{"request_id","display_name","role","state","expires_at","requester","approver","can_approve","can_issue","review"});
        if(!seen.insert(id(str(r,"request_id"))).second)deny();
        auto state=str(r,"state");if(state!="pending"&&state!="approved")deny();
        if((state=="pending"&&flag(r,"can_issue"))||(state=="approved"&&flag(r,"can_approve")))deny();
        target_label(r,true);hash(r);}
    seen.clear();for(auto& j:rows(o,"offboard")){auto& r=j.as<Object>();exact(r,{"membership_id","display_name","role","state","can_offboard","review"});
        if(!seen.insert(id(str(r,"membership_id"))).second||str(r,"state")!="active")deny();
        target_label(r,false);hash(r);flag(r,"can_offboard");}
}
void action_check(const WorkspaceAction& a,const Context& c){
    if(!IdentityWorkspace::selection_command(a.command)||!allowed(a,c)||a.reg)deny();
    auto it=std::find_if(actions().begin(),actions().end(),[&](const auto& item){return item.command==a.command;});
    if(it==actions().end()||it->permission!=a.permission||it->fields.size()!=a.fields.size())deny();
    for(std::size_t i=0;i<a.fields.size();++i)if(it->fields[i].name!=a.fields[i].name||it->fields[i].kind!=a.fields[i].kind)deny();
}
void zap(std::string& s){volatile char* p=s.data();for(std::size_t i=0;i<s.size();++i)p[i]=0;s.clear();}
}
bool IdentityWorkspace::fresh(std::int64_t now)const{return !roster_.empty()&&manager(context_)&&context_.active(now)&&now<until_;}
std::string IdentityWorkspace::load(std::string_view proof,const std::function<std::int64_t()>& clock){
    clear();if(!manager(context_)||!context_.active(clock()))deny();
    auto obj=provider_.invoke(context_.scope,"hr-identity-roster",{},proof).as<Object>();validate(obj);
    if(!context_.active(clock()))deny();
    until_=std::min(context_.expires,clock()+30);roster_=std::move(obj);
    std::string out=flag(roster_,"limited")?"Limited identity roster; writes disabled.\r\n":"Current scoped identity administration.\r\n";
    out+="\r\nInvitations awaiting review\r\n";for(auto& j:rows(roster_,"pending"))out+=target_label(j.as<Object>(),true)+"\r\n";
    out+="\r\nMembers eligible for offboarding\r\n";for(auto& j:rows(roster_,"offboard")){auto& r=j.as<Object>();if(flag(r,"can_offboard"))out+=target_label(r,false)+"\r\n";}
    return out;
}
const Object& IdentityWorkspace::selected(std::string_view command,std::string_view target)const{
    bool invite=command!="hr-offboard";auto key=invite?"request_id":"membership_id";
    for(auto& j:rows(roster_,invite?"pending":"offboard")){auto& r=j.as<Object>();if(str(r,key)==target&&eligible(r,command))return r;}
    deny();
}
std::vector<TargetChoice> IdentityWorkspace::choices(std::string_view c,std::size_t i,std::int64_t now)const{
    std::vector<TargetChoice> out;
    if(!pick_field(c,i)||!fresh(now)||flag(roster_,"limited"))return out;
    if(c=="hr-invite-request"){if(flag(roster_,"can_request"))for(auto& j:rows(roster_,"roles")){auto role=j.as<std::string>();out.push_back({role,role});}return out;}
    bool invite=c!="hr-offboard";
    for(auto& j:rows(roster_,invite?"pending":"offboard")){auto& r=j.as<Object>();if(eligible(r,c)&&( !invite||expiry(r)>now))out.push_back({str(r,invite?"request_id":"membership_id"),target_label(r,invite)});}
    std::map<std::string,std::size_t> labels;for(auto& row:out)++labels[row.label];for(auto& row:out)if(labels[row.label]>1)row.label+=" / ref "+row.value;
    return out;
}
std::string IdentityWorkspace::revision(std::string_view c,std::string_view target,std::int64_t now)const{
    auto offered=choices(c,0,now);if(!revision_field(c,1)||std::none_of(offered.begin(),offered.end(),[&](auto& q){return q.value==target;}))deny();
    return hash(selected(c,target));
}
Object IdentityWorkspace::prepare(const WorkspaceAction& a,std::vector<std::string> values,std::int64_t now)const{
    if(!fresh(now)||flag(roster_,"limited")||values.size()!=a.fields.size())deny();
    action_check(a,context_);
    if(a.command=="hr-invite-request"){
        if(values.size()!=4||!flag(roster_,"can_request"))deny();
        id(values[0]);label(values[1]);
        auto offered=choices(a.command,2,now);if(std::none_of(offered.begin(),offered.end(),[&](auto& x){return x.value==values[2];}))deny();
        auto parsed=parse_fields(a,values);auto minutes=parsed.at("expires").as<std::int64_t>();
        if(minutes<1||minutes>1440||now>4102444800LL-minutes*60)deny();
        parsed["expires"]=Json{now+minutes*60};return parsed;
    }
    if(values.size()!=2)deny();
    values[1]=revision(a.command,values[0],now);
    return parse_fields(a,values);
}
std::string IdentityWorkspace::review(const WorkspaceAction& a,const Object& f,std::int64_t now)const{
    if(!fresh(now)||flag(roster_,"limited")||f.size()!=a.fields.size())deny();
    action_check(a,context_);
    for(auto& field:a.fields)if(!f.contains(field.name))deny();
    if(a.command=="hr-invite-request"){
        auto subject=id(str(f,"subject")),name=label(str(f,"display_name")),role=label(str(f,"role"));auto until=f.at("expires").as<std::int64_t>();
        auto offered=choices(a.command,2,now);
        if(!flag(roster_,"can_request")||until<=now||until>now+86400||std::none_of(offered.begin(),offered.end(),[&](auto& x){return x.value==role;}))deny();
        return "Request invitation for "+name+"\r\nExact issuer subject: "+subject+"\r\nRole: "+role+"\r\nExpires UTC epoch: "+std::to_string(until)+"\r\nIndependent reviewer required. Confirm this synthetic invitation request?";
    }
    auto target=id(str(f,a.command=="hr-offboard"?"membership_id":"request_id"));
    if(str(f,"review")!=revision(a.command,target,now))deny();
    auto offered=choices(a.command,0,now);auto entry=std::find_if(offered.begin(),offered.end(),[&](const auto& choice){return choice.value==target;});
    if(entry==offered.end())deny();
    return a.label+"\r\n"+entry->label+"\r\nConfirm this exact synthetic operation?";
}
std::string IdentityWorkspace::execute(WorkspaceActions& ui,const WorkspaceAction& a,const Object& f,DeskProof proof,const std::function<std::int64_t()>& clock){
    review(a,f,clock());clear();auto response=ui.invoke(a,f,proof);auto& rows=std::get<Object>(response.value);
    if(a.command=="hr-invite-issue"){
        exact(rows,{"membership_id","invitation"});
        if(id(str(rows,"membership_id"))!=str(f,"request_id"))deny();
        auto& secret=std::get<std::string>(rows.at("invitation").value);
        if(secret.size()!=43||std::any_of(secret.begin(),secret.end(),[](unsigned char c){return !((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_');})){zap(secret);deny();}
        auto text="One-time invitation: "+secret+"\r\nShare privately with only the invited test identity. Receipt clears after 30 seconds.";
        zap(secret);return text;
    }
    if(a.command=="hr-invite-request"){exact(rows,{"request_id","state"});id(str(rows,"request_id"));if(str(rows,"state")!="pending")deny();return "Invitation requested; independent reviewer required.";}
    exact(rows,{"state"});auto state=str(rows,"state");
    if(a.command=="hr-invite-approve"?state!="approved":state!="offboarded")deny();
    return "Owning HR identity operation: "+state;
}
}
