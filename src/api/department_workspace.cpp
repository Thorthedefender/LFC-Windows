#include "department_workspace.hpp"
#include <algorithm>
#include <regex>
#include <set>
#include <stdexcept>

namespace lfc::api {
namespace {
constexpr std::string_view unassigned="unassigned";
constexpr std::string_view clear_label="Clear primary department (unassigned)";
[[noreturn]] void deny(){throw std::runtime_error("Department affiliation review denied");}
void exact(const Object& o,std::initializer_list<const char*> keys){if(o.size()!=keys.size()||std::any_of(keys.begin(),keys.end(),[&](auto k){return !o.contains(k);}))deny();}
std::string str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::string id(std::string s){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");if(!std::regex_match(s,r))deny();return s;}
std::string label(std::string s){if(s.empty()||s.size()>400||std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;}))deny();return s;}
std::int64_t number(const Object& o,const char* k){auto n=o.at(k).as<std::int64_t>();if(n<0||n>9007199254740991LL)deny();return n;}
std::string hash(const Object& o){auto s=str(o,"review");if(s.size()!=64||s.find_first_not_of("0123456789abcdef")!=std::string::npos)deny();return s;}
const Array& rows(const Object& o,const char* k){auto& a=o.at(k).as<Array>();if(a.size()>100)deny();return a;}
bool nil(const Json& j){return std::holds_alternative<std::nullptr_t>(j.value);}
std::string department_id(const Json& j){if(nil(j))return std::string(unassigned);auto& o=j.as<Object>();exact(o,{"id","name"});label(str(o,"name"));return id(str(o,"id"));}
std::string department_label(const Json& j,bool exact_ref=true){if(nil(j))return "Unassigned";auto& o=j.as<Object>();auto name=label(str(o,"name"));auto ref=department_id(j);return exact_ref?name+" ["+ref+"]":name;}
const Object& find(const Array& a,const char* k,std::string_view v){for(auto& j:a)if(str(j.as<Object>(),k)==v)return j.as<Object>();deny();}
bool allowed_context(const Context& c){return c.hints.contains("staff.membership.read")&&c.hints.contains("staff.shift.manage");}
bool same(const Json& a,const Json& b){return encode_json(a)==encode_json(b);}
bool same(const Object& a,const Object& b){return same(Json{a},Json{b});}
bool offered(const std::vector<TargetChoice>& options,std::string_view v){return std::any_of(options.begin(),options.end(),[&](auto& x){return x.value==v;});}
std::string person_label(const Object& p){return label(str(p,"display_name"))+" / "+label(str(p,"role"))+" / "+department_label(p.at("department"),false);}
void disambiguate(std::vector<TargetChoice>& options){
    std::map<std::string,int> counts;for(auto& o:options)++counts[o.label];
    auto original=options;
    for(auto& o:options)if(counts[o.label]>1)o.label+=" ["+o.value+"]";
    std::set<std::string> unique;
    // A display name may itself contain a generated suffix, so make all
    // references explicit in that unlikely case rather than show ambiguity.
    for(auto& o:options)if(!unique.insert(o.label).second){
        for(std::size_t i=0;i<options.size();++i)options[i].label=original[i].label+" ["+options[i].value+"]";
        break;
    }
}
void action_check(const WorkspaceAction& a,const Context& c){
    if(!DepartmentWorkspace::selection_command(a.command)||!allowed(a,c)||a.reg)deny();
    auto x=std::find_if(actions().begin(),actions().end(),[&](auto& y){return y.command==a.command;});
    if(x==actions().end()||x->permission!=a.permission||x->fields.size()!=a.fields.size())deny();
    for(size_t i=0;i<a.fields.size();++i)if(x->fields[i].name!=a.fields[i].name||x->fields[i].kind!=a.fields[i].kind)deny();
}
std::string describe_review(const Object& r){
    return "Primary department affiliation only (no role, grant or shift change)\r\n"+
        label(str(r,"display_name"))+" / "+label(str(r,"role"))+"\r\nPerson reference: "+id(str(r,"membership_id"))+
        "\r\nBefore: "+department_label(r.at("before"))+"\r\nAfter: "+department_label(r.at("after"))+
        "\r\nCurrent affiliation revision: "+std::to_string(number(r,"revision"))+"\r\nReview digest: "+hash(r);
}
}
Object DepartmentWorkspace::read_roster(std::string_view proof)const{
    auto o=provider_.invoke(context_.scope,"hr-department-roster",{},proof).as<Object>();
    exact(o,{"limited","departments","personnel"});bool limited=o.at("limited").as<bool>();std::set<std::string> ids;
    for(auto& j:rows(o,"departments")){if(nil(j)||!ids.insert(department_id(j)).second)deny();}
    ids.clear();
    for(auto& j:rows(o,"personnel")){
        auto& r=j.as<Object>();exact(r,{"membership_id","display_name","role","department","revision","updated_at","can_change"});
        if(!ids.insert(id(str(r,"membership_id"))).second)deny();
        person_label(r);auto rev=number(r,"revision");auto blank=nil(r.at("updated_at"));if((rev==0)!=blank||(!blank&&number(r,"updated_at")>4102444800LL))deny();
        if(rev==0&&!nil(r.at("department")))deny();
        auto dept=department_id(r.at("department"));if(dept!=unassigned&&!limited&&!same(Json{find(rows(o,"departments"),"id",dept)},r.at("department")))deny();
        if(r.at("can_change").as<bool>()&&limited)deny();
    }
    return o;
}
const Object& DepartmentWorkspace::person(std::string_view member)const{return find(rows(roster_,"personnel"),"membership_id",member);}
bool DepartmentWorkspace::fresh(std::string_view c,std::int64_t now)const{
    return allowed_context(context_)&&context_.active(now)&&now<until_&&!roster_.empty()&&
        (c=="hr-department-roster"||(!roster_.at("limited").as<bool>()&&(c=="hr-department-preview"||(c=="hr-department-confirm"&&!review_.empty()&&now<review_until_))));
}
std::string DepartmentWorkspace::load(std::string_view proof,const std::function<std::int64_t()>& clock){
    clear();if(!allowed_context(context_)||!context_.active(clock()))deny();
    auto deadline=std::min(context_.expires,clock()+30);auto current=read_roster(proof);if(clock()>=deadline||!context_.active(clock()))deny();
    roster_=std::move(current);until_=deadline;
    std::string out="Current scoped primary department affiliations (no access grants)\r\n";
    std::vector<TargetChoice> people;for(auto& row:rows(roster_,"personnel"))people.push_back({str(row.as<Object>(),"membership_id"),person_label(row.as<Object>())});
    disambiguate(people);for(auto& p:people)out+=p.label+"\r\n";
    return out+(roster_.at("limited").as<bool>()?"Limited roster; writes disabled.":"Choose a named person and department in Preview primary department.");
}
std::vector<TargetChoice> DepartmentWorkspace::choices(std::string_view c,std::size_t i,std::int64_t now,std::string_view selected)const{
    std::vector<TargetChoice> out;if(!pick_field(c,i)||!fresh(c,now))return out;
    if(i==0){
        for(auto& row:rows(roster_,"personnel")){
            auto& p=row.as<Object>();out.push_back({str(p,"membership_id"),person_label(p)});
        }
        disambiguate(out);
        std::erase_if(out,[&](auto& x){return !person(x.value).at("can_change").template as<bool>()||
            (c=="hr-department-confirm"&&x.value!=str(review_,"membership_id"));});
    }else if(!selected.empty()||c=="hr-department-confirm"){
        if(selected.empty())selected=review_.at("membership_id").as<std::string>();
        auto& p=person(selected);if(!p.at("can_change").as<bool>())return out;
        auto before=department_id(p.at("department"));
        if(c=="hr-department-confirm"&&selected!=str(review_,"membership_id"))return out;
        out.push_back({std::string(unassigned),std::string(clear_label)});
        for(auto& row:rows(roster_,"departments"))out.push_back({department_id(row),department_label(row,false)});
        disambiguate(out);
        std::erase_if(out,[&](auto& x){return x.value==before||
            (c=="hr-department-confirm"&&x.value!=department_id(review_.at("after")));});
    }
    return out;
}
Object DepartmentWorkspace::prepare(const WorkspaceAction& a,std::vector<std::string> v,std::int64_t now)const{
    if(!fresh(a.command,now)||v.size()!=a.fields.size()||v.size()<2)deny();
    action_check(a,context_);
    if(!offered(choices(a.command,0,now),v[0])||!offered(choices(a.command,1,now,v[0]),v[1]))deny();
    Object f{{"membership_id",Json{id(v[0])}},{"department_id",v[1]==unassigned?Json{nullptr}:Json{id(v[1])}}};
    if(a.command=="hr-department-confirm")f.emplace("review",Json{hash(review_)});
    return f;
}
std::string DepartmentWorkspace::review(const WorkspaceAction& a,const Object& f,std::int64_t now)const{
    std::vector<std::string> v{str(f,"membership_id"),nil(f.at("department_id"))?std::string(unassigned):str(f,"department_id")};if(a.command=="hr-department-confirm")v.push_back(str(f,"review"));
    if(!same(prepare(a,v,now),f))deny();
    if(a.command=="hr-department-confirm")return describe_review(review_)+"\r\nConfirm this exact primary department change?";
    return "Read exact preview for "+person_label(person(v[0]));
}
std::string DepartmentWorkspace::execute(WorkspaceActions& ui,const WorkspaceAction& a,const Object& f,DeskProof p,const std::function<std::int64_t()>& clock){
    review(a,f,clock());auto deadline=until_;auto prior=review_;review_.clear();review_until_=0;
    if(a.command=="hr-department-confirm")deadline=std::min(deadline,clock()+30);
    auto previous=roster_;roster_.clear();until_=0;
    auto fresh_roster=read_roster(p.staff);if(clock()>=deadline||!context_.active(clock())||!same(previous,fresh_roster))deny();
    Object request=f;request.erase("review");auto preview=provider_.invoke(context_.scope,"hr-department-preview",request,p.staff).as<Object>();
    exact(preview,{"membership_id","display_name","role","before","after","revision","review"});auto& m=find(rows(fresh_roster,"personnel"),"membership_id",str(f,"membership_id"));
    auto target=nil(f.at("department_id"))?Json{nullptr}:Json{find(rows(fresh_roster,"departments"),"id",str(f,"department_id"))};
    if(str(preview,"membership_id")!=str(f,"membership_id")||str(preview,"display_name")!=str(m,"display_name")||str(preview,"role")!=str(m,"role")||
        !same(preview.at("before"),m.at("department"))||!same(preview.at("after"),target)||number(preview,"revision")!=number(m,"revision")||
        !m.at("can_change").as<bool>()||clock()>=deadline||!context_.active(clock()))deny();
    describe_review(preview);
    if(a.command=="hr-department-preview"){roster_=std::move(fresh_roster);until_=deadline;review_=std::move(preview);review_until_=deadline;return describe_review(review_)+"\r\nSelect Confirm primary department before this review expires.";}
    if(!same(prior,preview)||str(f,"review")!=hash(preview))deny();
    auto result=ui.invoke(a,f,{p.staff,{}}).as<Object>();exact(result,{"state"});if(str(result,"state")!="updated")deny();return "Owning primary department affiliation updated; no authorization change.";
}
}
