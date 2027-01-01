// Actual portable workboard entry point with owning disposable Staff snapshots.
// No native app, installation, network or write transport.
#include "api/workboard_workspace.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <set>
using namespace lfc::api;
struct Fixture final : Transport {
    std::string body, route;
    int reads=0,writes=0;
    std::string get(std::string_view path,std::string_view) override {
        if(path!=route)throw std::runtime_error("Wrong exact scope");
        ++reads;return body;
    }
    std::string post(std::string_view,std::string_view,std::string_view,std::string_view) override {
        ++writes;throw std::runtime_error("No fixture writes");
    }
};
std::string read(const char* path){std::ifstream in(path);std::ostringstream s;s<<in.rdbuf();return s.str();}
int main(int argc,char** argv){
    if(argc!=7)return 2;
    Fixture f;Scope scope{argv[2],argv[3]};f.route="/staff/v1/orgs/"+scope.org+"/events/"+scope.event+"/logistics/dashboard";
    ConsoleClient client(f,read(argv[1]));
    Context context{scope,"fixture","fixture","Fixture event",{"staff.shift.read","staff.shift.manage","staff.inventory.manage"},200};
    WorkboardWorkspace w(client,f,context);
    constexpr auto dash="logistics:dashboard",advance="logistics:task-advance",retract="logistics:announcement-retract";
    f.body=read(argv[4]);
    auto view=w.load(dash,"fixture",[]{return 100;});
    auto tasks=w.choices(advance,0,100),notices=w.choices(retract,0,100);
    int fails=0;
    auto check=[&](bool ok,const char* note){fails+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<note<<"\n";};
    auto distinct=[&](const auto& values){
        std::set<std::string> labels;
        return std::all_of(values.begin(),values.end(),[&](const auto& r){return r.label.find(r.value)!=std::string::npos&&labels.insert(r.label).second;});
    };
    check(tasks.size()==2&&distinct(tasks),"exact duplicate-title task choices");
    check(notices.size()==2&&distinct(notices),"exact duplicate-title notice choices");
    auto root=parse_json(f.body).as<Object>();
    bool exact=true;
    for(auto key:{"tasks","announcements","inventory"})for(const auto& item:root.at(key).as<Array>()){
        const auto& row=item.as<Object>();
        exact=exact&&view.find(row.at("id").as<std::string>())!=std::string::npos;
    }
    check(exact,"all owning task, notice and stock identities displayed");
    const auto& registry=actions();
    auto a=std::find_if(registry.begin(),registry.end(),[&](auto& row){return row.command==advance;});
    auto n=std::find_if(registry.begin(),registry.end(),[&](auto& row){return row.command==retract;});
    if(a==registry.end()||n==registry.end()||tasks.size()!=2||notices.size()!=2)return 2;
    auto selected=tasks.back().value, notice=notices.back().value;
    auto task_fields=w.prepare(*a,{selected,"999","in-progress"},100);
    auto notice_fields=w.prepare(*n,{notice},100);
    check(task_fields.at("task").as<std::string>()==selected&&task_fields.at("expected").as<std::int64_t>()==0
          &&w.review(*a,task_fields,100).find(selected)!=std::string::npos
          &&w.review(*n,notice_fields,100).find(notice)!=std::string::npos,"exact selected identity and revision retained");
    f.body=read(argv[5]);
    bool held=false;
    try{w.execute(*a,task_fields,"fixture",[]{return 101;});}catch(const std::exception&){held=true;}
    check(held&&f.writes==0&&w.choices(advance,0,101).empty(),"changed owning task held before mutation");
    f.body=read(argv[6]);
    view=w.load(dash,"fixture",[]{return 102;});
    check(view.find("Limited")!=std::string::npos&&w.choices(advance,0,102).empty()&&w.choices(retract,0,102).empty(),"limited owning view disables all choice writes");
    check(f.reads==3&&f.writes==0,"read-only witness performed no mutation");
    return fails?1:0;
}
