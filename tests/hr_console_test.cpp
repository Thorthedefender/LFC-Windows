#include "../src/api/hr_workspace.hpp"
#include "../src/api/program_workspace.hpp"
#include <cassert>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace lfc::api;
std::string read(const char* file){std::ifstream in(file);std::ostringstream s;s<<in.rdbuf();return s.str();}
const WorkspaceAction& action(std::string_view cmd){for(auto& a:actions())if(a.command==cmd)return a;throw std::runtime_error("Unknown command");}
template<class F>void denied(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Expected denial");}
int main(int argc,char** argv){
    assert(argc==8);Scope scope{argv[2],argv[3]};auto manager=read(argv[6]),second=read(argv[7]);
    CurlTransport transport(argv[1],argv[4]);ConsoleClient c(transport,read(argv[5]));WorkspaceActions ui(c,transport,scope);
    auto context=fetch_session(transport,scope,manager,1000);ProgramWorkspace hr(c,context,&transport);
    std::int64_t time=1000;auto clock=[&]{return time;};
    auto view=hr.load("hr-roster",manager,clock);assert(view.find("Synthetic test department")!=std::string::npos);
    auto labels=hr.choices("hr-personnel-label",0,time);assert(labels.size()==3);
    auto target=std::find_if(labels.begin(),labels.end(),[](auto& r){return r.label.find("volunteer")!=std::string::npos;});assert(target!=labels.end());
    auto label=hr.prepare(action("hr-personnel-label"),{target->value,"ignored","Synthetic Diana"},time);
    assert(hr.review(action("hr-personnel-label"),label,time).find("Synthetic Diana")!=std::string::npos);
    assert(hr.execute(ui,action("hr-personnel-label"),label,{manager,{}},clock)=="Owning HR operation: updated");
    denied([&]{hr.execute(ui,action("hr-personnel-label"),label,{manager,{}},clock);});
    view=hr.load("hr-roster",manager,clock);assert(view.find("Synthetic Diana")!=std::string::npos);
    auto pending=hr.choices("hr-shift-review",0,time);assert(pending.size()==1&&pending[0].label.find("Synthetic Diana")!=std::string::npos);
    auto review=hr.prepare(action("hr-shift-review"),{pending[0].value,"ignored","true"},time);
    assert(hr.review(action("hr-shift-review"),review,time).find("Approve")!=std::string::npos);
    denied([&]{hr.execute(ui,action("hr-shift-review"),review,{second,{}},clock);});
    hr.load("hr-roster",manager,clock);assert(hr.choices("hr-shift-review",0,time).size()==1);
    auto bad=review;bad["review"]=Json{std::string(64,'0')};denied([&]{hr.review(action("hr-shift-review"),bad,time);});
    time+=30;denied([&]{hr.review(action("hr-shift-review"),review,time);});time=1000;
    hr.load("hr-roster",manager,clock);
    assert(hr.execute(ui,action("hr-shift-review"),review,{manager,{}},clock)=="Owning HR operation: approved");
    hr.load("hr-roster",manager,clock);assert(hr.choices("hr-shift-review",0,time).empty());
    std::cout<<"Actual Staff25 named roster, reviewed label, foreign actor/expired/tampered review denial, owning approval passed.\n";
}
