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
    auto labels=hr.choices("hr-personnel-label",0,time);assert(labels.size()==4);
    auto target=std::find_if(labels.begin(),labels.end(),[](auto& r){return r.label.find("volunteer")!=std::string::npos&&r.label.find("Synthetic Diana")==std::string::npos;});assert(target!=labels.end());
    auto label=hr.prepare(action("hr-personnel-label"),{target->value,"ignored","Synthetic Diana"},time);
    assert(hr.review(action("hr-personnel-label"),label,time).find("Synthetic Diana")!=std::string::npos);
    assert(hr.execute(ui,action("hr-personnel-label"),label,{manager,{}},clock)=="Owning HR operation: updated");
    denied([&]{hr.execute(ui,action("hr-personnel-label"),label,{manager,{}},clock);});
    view=hr.load("hr-roster",manager,clock);assert(view.find("Synthetic Diana")!=std::string::npos);
    auto same_labels=hr.choices("hr-personnel-label",0,time);std::vector<TargetChoice> duplicates;for(auto& q:same_labels)if(q.label.find("Synthetic Diana")!=std::string::npos)duplicates.push_back(q);assert(duplicates.size()==2);
    auto label_a=hr.prepare(action("hr-personnel-label"),{duplicates[0].value,"ignored","New label"},time);
    auto label_b=hr.prepare(action("hr-personnel-label"),{duplicates[1].value,"ignored","New label"},time);
    assert(hr.review(action("hr-personnel-label"),label_a,time)!=hr.review(action("hr-personnel-label"),label_b,time));
    auto pending=hr.choices("hr-shift-review",0,time);assert(pending.size()==2&&pending[0].label.find("Synthetic Diana")!=std::string::npos);
    auto review=hr.prepare(action("hr-shift-review"),{pending[0].value,"ignored","true"},time);
    auto other_review=hr.prepare(action("hr-shift-review"),{pending[1].value,"ignored","true"},time);
    assert(hr.review(action("hr-shift-review"),review,time).find("Approve")!=std::string::npos);
    assert(hr.review(action("hr-shift-review"),review,time)!=hr.review(action("hr-shift-review"),other_review,time));
    denied([&]{hr.execute(ui,action("hr-shift-review"),review,{second,{}},clock);});
    hr.load("hr-roster",manager,clock);assert(hr.choices("hr-shift-review",0,time).size()==2);
    auto bad=review;bad["review"]=Json{std::string(64,'0')};denied([&]{hr.review(action("hr-shift-review"),bad,time);});
    time+=30;denied([&]{hr.review(action("hr-shift-review"),review,time);});time=1000;
    hr.load("hr-roster",manager,clock);
    assert(hr.execute(ui,action("hr-shift-review"),review,{manager,{}},clock)=="Owning HR operation: approved");
    hr.load("hr-roster",manager,clock);assert(hr.choices("hr-shift-review",0,time).size()==1);
    hr.load("hr-identity-roster",manager,clock);
    auto roles=hr.choices("hr-invite-request",2,time);assert(std::any_of(roles.begin(),roles.end(),[](auto& r){return r.value=="volunteer";}));
    auto invite=hr.prepare(action("hr-invite-request"),{"00000000-0000-4000-8000-000000000123","Synthetic River","volunteer","15"},time);
    assert(invite.at("expires").as<std::int64_t>()==1900);
    assert(hr.review(action("hr-invite-request"),invite,time).find("Synthetic River")!=std::string::npos);
    assert(hr.execute(ui,action("hr-invite-request"),invite,{manager,{}},clock).find("requested")!=std::string::npos);
    hr.load("hr-identity-roster",manager,clock);assert(hr.choices("hr-invite-approve",0,time).empty());
    auto context2=fetch_session(transport,scope,second,time);ProgramWorkspace other(c,context2,&transport);
    other.load("hr-identity-roster",second,clock);auto invites=other.choices("hr-invite-approve",0,time);
    assert(invites.size()==1&&invites[0].label.find("Synthetic River")!=std::string::npos);
    auto approve=other.prepare(action("hr-invite-approve"),{invites[0].value,"ignored"},time);
    assert(other.review(action("hr-invite-approve"),approve,time).find("Synthetic River")!=std::string::npos);
    denied([&]{other.execute(ui,action("hr-invite-approve"),approve,{manager,{}},clock);});
    other.load("hr-identity-roster",second,clock);approve=other.prepare(action("hr-invite-approve"),{invites[0].value,"ignored"},time);
    assert(other.execute(ui,action("hr-invite-approve"),approve,{second,{}},clock)=="Owning HR identity operation: approved");
    hr.load("hr-identity-roster",manager,clock);auto approved=hr.choices("hr-invite-issue",0,time);assert(approved.size()==1);
    auto issue=hr.prepare(action("hr-invite-issue"),{approved[0].value,"ignored"},time);
    auto receipt=hr.execute(ui,action("hr-invite-issue"),issue,{manager,{}},clock);
    assert(receipt.starts_with("One-time invitation: ")&&receipt.size()>65);std::fill(receipt.begin(),receipt.end(),0);receipt.clear();
    hr.load("hr-identity-roster",manager,clock);assert(hr.choices("hr-invite-issue",0,time).empty());
    auto offboards=hr.choices("hr-offboard",0,time);auto person=std::find_if(offboards.begin(),offboards.end(),[](auto& x){return x.label.find("Synthetic Diana")!=std::string::npos;});assert(person!=offboards.end());
    auto exact=hr.prepare(action("hr-offboard"),{person->value,"ignored"},time);
    auto same=std::find_if(offboards.begin(),offboards.end(),[&](auto& x){return x.value!=person->value&&x.label.find("Synthetic Diana")!=std::string::npos;});assert(same!=offboards.end());
    auto other_exact=hr.prepare(action("hr-offboard"),{same->value,"ignored"},time);
    auto modal=hr.review(action("hr-offboard"),exact,time),other_modal=hr.review(action("hr-offboard"),other_exact,time);
    assert(modal!=other_modal&&modal.find(person->value)!=std::string::npos&&other_modal.find(same->value)!=std::string::npos);
    time+=30;denied([&]{hr.review(action("hr-offboard"),exact,time);});time=1000;
    hr.load("hr-identity-roster",manager,clock);assert(hr.execute(ui,action("hr-offboard"),exact,{manager,{}},clock)=="Owning HR identity operation: offboarded");
    std::cout<<"Actual Staff26 named personnel, shift review, invitation dual review/issue and offboard; scope and stale guards passed.\n";
}
