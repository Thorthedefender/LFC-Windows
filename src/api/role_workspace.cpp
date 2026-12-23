#include "role_workspace.hpp"
#include <algorithm>
#include <regex>
#include <set>
#include <stdexcept>
namespace lfc::api {
namespace {
[[noreturn]] void deny(){throw std::runtime_error("Staff role review denied; refresh owning roster");}
void exact(const Object& o,std::initializer_list<const char*> keys){if(o.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](auto k){return !o.contains(k);}))deny();}
std::string str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::string id(std::string s){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");if(!std::regex_match(s,r))deny();return s;}
std::string label(std::string s){if(s.empty()||s.size()>400||std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;}))deny();return s;}
std::int64_t num(const Object& o,const char* k){auto n=o.at(k).as<std::int64_t>();if(n<0||n>9007199254740991LL)deny();return n;}
std::string hash(const Object& o){auto s=str(o,"review");if(s.size()!=64||s.find_first_not_of("0123456789abcdef")!=std::string::npos)deny();return s;}
const Array& rows(const Object& o,const char* k){auto& a=o.at(k).as<Array>();if(a.size()>100)deny();return a;}
const Object& find(const Array& a,const char* k,std::string_view v){for(auto& j:a)if(str(j.as<Object>(),k)==v)return j.as<Object>();deny();}
bool same(const Object& a,const Object& b){return encode_json(Json{a})==encode_json(Json{b});}
bool allowed_context(const Context& c){return c.hints.contains("staff.membership.read")&&c.hints.contains("staff.membership.grant")&&c.hints.contains("staff.membership.revoke");}
std::vector<std::string> role_actions(std::string_view role){
    if(role=="volunteer")return {"staff.shift.read"};
    if(role=="registration-desk")return {"reg.attendee.lookup","reg.badge.checkin"};
    if(role=="badge-operator")return {"reg.badge.reprint"};
    deny();
}
void validate_plan(const Object& p,bool pending){
    if(pending)exact(p,{"membership_id","display_name","before","after","revision","grant_expires_at","before_actions","after_actions","review","request_id","state","expires_at"});
    else exact(p,{"membership_id","display_name","before","after","revision","grant_expires_at","before_actions","after_actions","review"});
    id(str(p,"membership_id"));label(str(p,"display_name"));num(p,"revision");auto expiry=num(p,"grant_expires_at");if(expiry<=0||str(p,"before")==str(p,"after"))deny();hash(p);
    for(auto [key,role]:{std::pair{"before_actions","before"},std::pair{"after_actions","after"}}){
        Array expected;for(auto& action:role_actions(str(p,role)))expected.push_back(Json{action});
        if(encode_json(p.at(key))!=encode_json(Json{expected}))deny();
    }
    if(pending){id(str(p,"request_id"));auto status=str(p,"state");auto end=num(p,"expires_at");if((status!="pending"&&status!="approved")||end<=0||end>expiry)deny();}
}
std::string display_plan(const Object& p){
    const bool pending=p.contains("request_id");validate_plan(p,pending);
    std::string out="Restricted synthetic staff role review\r\n"+label(str(p,"display_name"))+" ["+id(str(p,"membership_id"))+"]\r\nBefore: "+str(p,"before")+"\r\nAfter: "+str(p,"after")+"\r\nExact before grants: "+encode_json(p.at("before_actions"))+"\r\nExact after grants: "+encode_json(p.at("after_actions"))+"\r\nGrant expiry unchanged: "+std::to_string(num(p,"grant_expires_at"))+" (UTC epoch)\r\nRevision: "+std::to_string(num(p,"revision"));
    if(pending)out+="\r\nRequest: "+id(str(p,"request_id"))+" / "+str(p,"state")+"\r\nReview expiry: "+std::to_string(num(p,"expires_at"));
    return out+"\r\nReview digest: "+hash(p)+"\r\nIndependent reviewer required; no cross-provider authority.";
}
void disambiguate(std::vector<TargetChoice>& options){
    std::map<std::string,int> counts;for(auto& o:options)++counts[o.label];
    auto original=options;for(auto& o:options)if(counts[o.label]>1)o.label+=" ["+o.value+"]";
    std::set<std::string> unique;for(auto& o:options)if(!unique.insert(o.label).second){for(size_t i=0;i<options.size();++i)options[i].label=original[i].label+" ["+options[i].value+"]";break;}
}
bool offered(const std::vector<TargetChoice>& a,std::string_view x){return std::any_of(a.begin(),a.end(),[&](auto& o){return o.value==x;});}
bool current_plan(const Object& p,std::int64_t now){return num(p,"grant_expires_at")>now&&(!p.contains("expires_at")||num(p,"expires_at")>now);}
}
Object RoleWorkspace::read_roster(std::string_view token)const{
    auto o=provider_.invoke(context_.scope,"hr-role-roster",{},token).as<Object>();exact(o,{"limited","personnel","pending"});
    bool limited=o.at("limited").as<bool>();std::set<std::string> seen;
    if(limited&&(!rows(o,"personnel").empty()||!rows(o,"pending").empty()))deny();
    for(auto& j:rows(o,"personnel")){
        auto& person=j.as<Object>();exact(person,{"membership_id","display_name","role","options"});
        auto member=id(str(person,"membership_id"));if(!seen.insert(member).second)deny();label(str(person,"display_name"));role_actions(str(person,"role"));
        std::set<std::string> choices;auto& options=rows(person,"options");if(options.empty()||options.size()>2)deny();
        for(auto& v:options){auto& plan=v.as<Object>();validate_plan(plan,false);if(str(plan,"membership_id")!=member||str(plan,"display_name")!=str(person,"display_name")||str(plan,"before")!=str(person,"role")||!choices.insert(str(plan,"after")).second)deny();}
    }
    seen.clear();for(auto& j:rows(o,"pending")){auto& plan=j.as<Object>();validate_plan(plan,true);if(!seen.insert(str(plan,"request_id")).second)deny();}
    return o;
}
bool RoleWorkspace::fresh(std::string_view c,std::int64_t now)const{
    if(!allowed_context(context_)||!context_.active(now)||roster_.empty()||now>=until_)return false;
    if(read_command(c))return true;
    if(roster_.at("limited").as<bool>())return false;
    if(read_review(c))return true;
    if(!selection_command(c)||review_.empty()||now>=review_until_||!current_plan(review_,now))return false;
    bool pending=review_.contains("request_id");
    return (c=="hr-role-request"&&!pending)||(pending&&((c=="hr-role-approve"&&str(review_,"state")=="pending")||(c=="hr-role-commit"&&str(review_,"state")=="approved")));
}
std::string RoleWorkspace::load(std::string_view token,const std::function<std::int64_t()>& clock){
    clear();auto now=clock();if(!allowed_context(context_)||!context_.active(now))deny();auto end=std::min(context_.expires,now+30);
    auto data=read_roster(token);if(clock()>=end)deny();roster_=std::move(data);until_=end;
    std::string out="Current restricted role roster; two independent reviewers required.\r\n";
    for(auto& j:rows(roster_,"personnel")){auto& p=j.as<Object>();out+=str(p,"display_name")+" / "+str(p,"role")+"\r\n";}
    for(auto& j:rows(roster_,"pending")){auto& p=j.as<Object>();out+=str(p,"display_name")+" / "+str(p,"state")+" / "+str(p,"before")+" -> "+str(p,"after")+"\r\n";}
    return out;
}
std::vector<TargetChoice> RoleWorkspace::choices(std::string_view c,std::size_t i,std::int64_t now,std::string_view selected)const{
    std::vector<TargetChoice> out;if(!fresh(c,now)||!pick_field(c,i))return out;
    if(member_command(c)){
        if(i==0){for(auto& j:rows(roster_,"personnel")){auto& p=j.as<Object>();out.push_back({str(p,"membership_id"),str(p,"display_name")+" / "+str(p,"role")});}disambiguate(out);if(c=="hr-role-request")std::erase_if(out,[&](auto& x){return x.value!=str(review_,"membership_id");});}
        else if(!selected.empty()){
            auto& person=find(rows(roster_,"personnel"),"membership_id",selected);
            for(auto& j:rows(person,"options")){auto& p=j.as<Object>();auto role=str(p,"after");if(current_plan(p,now)&&(c!="hr-role-request"||(selected==str(review_,"membership_id")&&role==str(review_,"after"))))out.push_back({role,role});}
        }
    }else{
        for(auto& j:rows(roster_,"pending")){auto& p=j.as<Object>();if(current_plan(p,now))out.push_back({str(p,"request_id"),str(p,"display_name")+" / "+str(p,"before")+" -> "+str(p,"after")+" / "+str(p,"state")});}
        disambiguate(out);if(c!="hr-role-review")std::erase_if(out,[&](auto& x){return x.value!=str(review_,"request_id");});
    }
    return out;
}
Object RoleWorkspace::prepare(const WorkspaceAction& a,std::vector<std::string> values,std::int64_t now)const{
    if(!fresh(a.command,now)||!allowed(a,context_)||a.reg||values.size()!=a.fields.size()||values.empty())deny();
    auto registered=std::find_if(actions().begin(),actions().end(),[&](auto& v){return v.command==a.command;});
    if(registered==actions().end()||registered->permission!=a.permission||registered->fields.size()!=a.fields.size())deny();
    for(size_t i=0;i<a.fields.size();++i)if(registered->fields[i].name!=a.fields[i].name||registered->fields[i].kind!=a.fields[i].kind)deny();
    if(!offered(choices(a.command,0,now),values[0]))deny();
    Object result;
    if(member_command(a.command)){
        if(values.size()<2||!offered(choices(a.command,1,now,values[0]),values[1]))deny();
        result={{"membership_id",Json{id(values[0])}},{"role",Json{values[1]}}};
    }else result={{"request_id",Json{id(values[0])}}};
    if(!read_review(a.command))result.emplace("review",Json{hash(review_)});
    return result;
}
std::string RoleWorkspace::review(const WorkspaceAction& a,const Object& f,std::int64_t now)const{
    std::vector<std::string> values;for(auto& field:a.fields)values.push_back(str(f,field.name.c_str()));
    if(!same(prepare(a,values,now),f))deny();
    if(!read_review(a.command))return display_plan(review_)+"\r\nConfirm "+a.label+"?";
    if(member_command(a.command))return display_plan(find(rows(find(rows(roster_,"personnel"),"membership_id",str(f,"membership_id")),"options"),"after",str(f,"role")));
    return display_plan(find(rows(roster_,"pending"),"request_id",str(f,"request_id")));
}
std::string RoleWorkspace::execute(WorkspaceActions& ui,const WorkspaceAction& a,const Object& fields,DeskProof p,const std::function<std::int64_t()>& clock){
    review(a,fields,clock());auto before=roster_;auto prior=review_;auto end=until_;clear();
    auto fresh_roster=read_roster(p.staff);if(clock()>=end||!same(before,fresh_roster))deny();
    Object body=fields;body.erase("review");bool member=member_command(a.command);
    auto cmd=member?"hr-role-preview":"hr-role-review";
    auto expected=member?find(rows(find(rows(fresh_roster,"personnel"),"membership_id",str(body,"membership_id")),"options"),"after",str(body,"role")):find(rows(fresh_roster,"pending"),"request_id",str(body,"request_id"));
    auto plan=provider_.invoke(context_.scope,cmd,body,p.staff).as<Object>();validate_plan(plan,!member);
    if(clock()>=end||!context_.active(clock())||!current_plan(plan,clock())||!same(expected,plan))deny();
    if(read_review(a.command)){
        roster_=std::move(fresh_roster);review_=std::move(plan);until_=end;review_until_=std::min(end,num(review_,"grant_expires_at"));
        if(!member)review_until_=std::min(review_until_,num(review_,"expires_at"));
        return display_plan(review_);
    }
    if(!same(prior,plan)||str(fields,"review")!=hash(plan))deny();
    auto result=ui.invoke(a,fields,{p.staff,{}}).as<Object>();
    if(a.command=="hr-role-request"){exact(result,{"request_id","state","expires_at"});id(str(result,"request_id"));if(str(result,"state")!="pending"||num(result,"expires_at")<=clock()||num(result,"expires_at")>num(plan,"grant_expires_at"))deny();}
    else{exact(result,{"state"});if(str(result,"state")!=(a.command=="hr-role-approve"?"approved":"updated"))deny();}
    return present(Json{result});
}
}
