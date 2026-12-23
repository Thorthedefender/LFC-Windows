#include "../src/api/program_workspace.hpp"
#include <cassert>
#include <fstream>
#include <sstream>
#include <iostream>
using namespace lfc::api;
std::string read(const char* f){std::ifstream in(f);std::ostringstream s;s<<in.rdbuf();return s.str();}
const WorkspaceAction& action(std::string_view c){for(auto& a:actions())if(a.command==c)return a;throw std::runtime_error("Unknown command");}
template<class F>void denied(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Expected deny");}
int main(int argc,char** argv){
    assert(argc==7);
    Scope scope{argv[2],argv[3]};auto proof=read(argv[6]);
    CurlTransport transport(argv[1],argv[4]);ConsoleClient c(transport,read(argv[5]));WorkspaceActions ui(c,transport,scope);
    std::int64_t time=1800000000;auto clock=[&]{return time;};
    auto context=fetch_session(transport,scope,proof,time);ProgramWorkspace hr(c,context,&transport);
    auto roster="hr-attendance-roster",transition="hr-attendance-transition";
    assert(hr.choices(roster,0,time).empty());
    hr.load("attendance-shifts",proof,clock);auto shifts=hr.choices(roster,0,time);assert(shifts.size()==2);
    auto selected=shifts.front().value;auto load=[&]{hr.load("attendance-shifts",proof,clock);auto f=hr.prepare(action(roster),{selected},time);return hr.execute(ui,action(roster),f,{proof,{}},clock);};
    auto view=load();assert(view.find("Synthetic same")!=std::string::npos);
    auto members=hr.choices(transition,1,time);assert(members.size()==2);
    assert(members[0].label.find(members[0].value)!=std::string::npos&&members[1].label.find(members[1].value)!=std::string::npos);
    auto member=members[0].value,other=members[1].value;
    auto exact=hr.prepare(action(transition),{selected,member,"ignored","present"},time);
    auto alternate=hr.prepare(action(transition),{selected,other,"ignored","present"},time);
    assert(hr.review(action(transition),exact,time)!=hr.review(action(transition),alternate,time));
    denied([&]{hr.prepare(action(transition),{selected,member,"ignored","no-show"},time);});
    auto tampered=exact;tampered["review"]=Json{std::string(64,'0')};denied([&]{hr.review(action(transition),tampered,time);});
    assert(c.invoke(scope,"hr-personnel-label",{{"membership_id",Json{other}},{"revision",Json{std::int64_t(1)}},{"display_name",Json{std::string("Renamed synthetic staff")}}},proof).as<Object>().at("state").as<std::string>()=="updated");
    denied([&]{hr.execute(ui,action(transition),exact,{proof,{}},clock);});
    assert(hr.choices(transition,1,time).empty());
    assert(c.invoke(scope,"hr-personnel-label",{{"membership_id",Json{other}},{"revision",Json{std::int64_t(2)}},{"display_name",Json{std::string("Synthetic same")}}},proof).as<Object>().at("state").as<std::string>()=="updated");
    load();exact=hr.prepare(action(transition),{selected,member,"ignored","present"},time);
    assert(hr.execute(ui,action(transition),exact,{proof,{}},clock)=="Owning attendance committed: present");
    denied([&]{hr.execute(ui,action(transition),exact,{proof,{}},clock);});
    load();auto targets=hr.choices(transition,3,time,member);assert(targets.size()==1&&targets[0].value=="checked-out");
    exact=hr.prepare(action(transition),{selected,member,"ignored","checked-out"},time);
    assert(hr.execute(ui,action(transition),exact,{proof,{}},clock)=="Owning attendance committed: checked-out");
    load();auto remaining=hr.choices(transition,1,time);assert(remaining.size()==1&&remaining[0].value==other&&remaining[0].label.find(other)!=std::string::npos);
    time+=30;assert(hr.choices(transition,1,time).empty());
    std::cout<<"Actual named Windows shift attendance with duplicate labels, complete refreshed roster, review expiry and provider transitions passed.\n";
}
