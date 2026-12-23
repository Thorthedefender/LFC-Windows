#include "../src/api/program_workspace.hpp"
#include <cassert>
#include <fstream>
#include <sstream>
#include <iostream>
using namespace lfc::api;
std::string read(const char* f){std::ifstream in(f);std::ostringstream s;s<<in.rdbuf();return s.str();}
const WorkspaceAction& action(std::string_view c){for(auto& a:actions())if(a.command==c)return a;throw std::runtime_error("Unknown command");}
template<class F>void denied(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Expected deny");}
// The real provider enforces unique department names. Exercise defensive UI
// rendering against a synthetic future projection with duplicate labels anyway.
class ChoiceFixture final:public Transport{
public:
    std::string get(std::string_view,std::string_view)override{throw std::runtime_error("Unexpected GET");}
    std::string post(std::string_view path,std::string_view,std::string_view,std::string_view)override{
        assert(path.ends_with("/hr-department-roster"));
        return R"json({"limited":false,"departments":[{"id":"00000000-0000-4000-8000-000000000001","name":"Same"},{"id":"00000000-0000-4000-8000-000000000002","name":"Same"},{"id":"00000000-0000-4000-8000-000000000003","name":"Clear primary department (unassigned)"}],"personnel":[{"membership_id":"00000000-0000-4000-8000-000000000004","display_name":"Same person","role":"manager","department":{"id":"00000000-0000-4000-8000-000000000001","name":"Same"},"revision":1,"updated_at":1800000000,"can_change":false},{"membership_id":"00000000-0000-4000-8000-000000000005","display_name":"Same person","role":"manager","department":{"id":"00000000-0000-4000-8000-000000000001","name":"Same"},"revision":1,"updated_at":1800000000,"can_change":true}]})json";
    }
};
void collision_choices(const Context& context,std::string_view proof,std::string_view contract){
    ChoiceFixture fixture;ConsoleClient c(fixture,contract);ProgramWorkspace hr(c,context,&fixture);
    auto clock=[](){return std::int64_t(1800000000);};auto now=clock();
    hr.load("hr-department-roster",proof,clock);
    auto people=hr.choices("hr-department-preview",0,now);
    assert(people.size()==1&&people[0].value.ends_with("0005")&&people[0].label.find(people[0].value)!=std::string::npos);
    auto targets=hr.choices("hr-department-preview",1,now,people[0].value);
    assert(targets.size()==3);
    for(const auto& target:targets){
        assert(!target.value.ends_with("0001"));
        assert(target.label.find(target.value)!=std::string::npos);
        if(target.value=="unassigned")assert(target.label.starts_with("Clear primary department (unassigned) ["));
        else if(target.value.ends_with("0002"))assert(target.label.starts_with("Same ["));
    }
    auto f=hr.prepare(action("hr-department-preview"),{people[0].value,"unassigned"},now);
    assert(std::holds_alternative<std::nullptr_t>(f.at("department_id").value));
}
int main(int argc,char** argv){
    assert(argc==8);
    Scope scope{argv[2],argv[3]};auto proof=read(argv[6]),second=read(argv[7]);
    CurlTransport transport(argv[1],argv[4]);ConsoleClient c(transport,read(argv[5]));WorkspaceActions ui(c,transport,scope);
    std::int64_t time=1800000000;auto clock=[&]{return time;};
    auto context=fetch_session(transport,scope,proof,time);collision_choices(context,proof,read(argv[5]));ProgramWorkspace hr(c,context,&transport);
    auto roster="hr-department-roster",preview="hr-department-preview",confirm="hr-department-confirm";
    assert(hr.choices(preview,0,time).empty());
    auto wrong=context;wrong.hints.erase("staff.shift.manage");ProgramWorkspace unauthorized(c,wrong,&transport);
    denied([&]{unauthorized.load(roster,proof,clock);});
    denied([&]{c.invoke(Scope{scope.org,"00000000-0000-4000-8000-000000000123"},roster,{},proof);});
    denied([&]{transport.post("/android-staff/v1/orgs/"+scope.org+"/events/"+scope.event+"/console/"+roster,"{}",proof);});
    auto load=[&]{return hr.load(roster,proof,clock);};assert(load().find("Unassigned")!=std::string::npos);
    auto people=hr.choices(preview,0,time);assert(people.size()==2&&people[0].label!=people[1].label);
    for(auto& p:people)assert(p.label.find(p.value)!=std::string::npos);
    auto member=people[0].value,other=people[1].value;
    auto targets=hr.choices(preview,1,time,member);assert(targets.size()==2);
    auto department=targets[0].value;
    denied([&]{hr.prepare(action(preview),{member,"unassigned"},time);});
    denied([&]{hr.prepare(action(preview),{member,"00000000-0000-4000-8000-000000000123"},time);});
    auto f=hr.prepare(action(preview),{member,department},time);
    auto out=hr.execute(ui,action(preview),f,{proof,{}},clock);
    assert(out.find("Before: Unassigned")!=std::string::npos&&out.find(department)!=std::string::npos&&out.find("Current affiliation revision: 0")!=std::string::npos);
    assert(hr.choices(confirm,0,time).size()==1&&hr.choices(confirm,0,time)[0].value==member);
    auto exact=hr.prepare(action(confirm),{member,department,"ignored"},time);
    assert(hr.review(action(confirm),exact,time).find(member)!=std::string::npos);
    denied([&]{hr.execute(ui,action(confirm),exact,{second,{}},clock);});
    assert(hr.choices(confirm,0,time).empty());
    load();f=hr.prepare(action(preview),{member,department},time);hr.execute(ui,action(preview),f,{proof,{}},clock);
    exact=hr.prepare(action(confirm),{member,department,"ignored"},time);

    denied([&]{hr.prepare(action(confirm),{other,department,"ignored"},time);});
    auto tampered=exact;tampered["review"]=Json{std::string(64,'0')};denied([&]{hr.review(action(confirm),tampered,time);});
    time+=30;denied([&]{hr.execute(ui,action(confirm),exact,{proof,{}},clock);});time=1800000000;
    load();f=hr.prepare(action(preview),{member,department},time);hr.execute(ui,action(preview),f,{proof,{}},clock);
    exact=hr.prepare(action(confirm),{member,department,"ignored"},time);
    // The provider revision/label changes after preview; old review cannot commit.
    assert(c.invoke(scope,"hr-personnel-label",{{"membership_id",Json{member}},{"revision",Json{std::int64_t(1)}},{"display_name",Json{std::string("Synthetic renamed")}}},proof).as<Object>().at("state").as<std::string>()=="updated");
    denied([&]{hr.execute(ui,action(confirm),exact,{proof,{}},clock);});
    assert(hr.choices(confirm,0,time).empty());
    load();f=hr.prepare(action(preview),{member,department},time);hr.execute(ui,action(preview),f,{proof,{}},clock);
    exact=hr.prepare(action(confirm),{member,department,"ignored"},time);
    assert(hr.execute(ui,action(confirm),exact,{proof,{}},clock).find("updated")!=std::string::npos);
    denied([&]{hr.execute(ui,action(confirm),exact,{proof,{}},clock);});
    load();auto remove=hr.prepare(action(preview),{member,"unassigned"},time);assert(std::holds_alternative<std::nullptr_t>(remove.at("department_id").value));
    out=hr.execute(ui,action(preview),remove,{proof,{}},clock);assert(out.find("After: Unassigned")!=std::string::npos&&out.find("revision: 1")!=std::string::npos);
    exact=hr.prepare(action(confirm),{member,"unassigned","ignored"},time);
    assert(hr.execute(ui,action(confirm),exact,{proof,{}},clock).find("updated")!=std::string::npos);
    std::cout<<"Actual named primary department assignment and Unassigned, duplicate label references, expiry, stale/foreign/malformed selection and exact confirmation passed.\n";
}
