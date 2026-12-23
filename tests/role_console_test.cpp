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
    assert(argc==8);
    Scope scope{argv[2],argv[3]};auto proof=read(argv[6]),second=read(argv[7]);
    CurlTransport transport(argv[1],argv[4]);ConsoleClient c(transport,read(argv[5]));WorkspaceActions ui(c,transport,scope);
    std::int64_t now=1800000000;auto clock=[&]{return now;};
    auto ctx=fetch_session(transport,scope,proof,now),ctx2=fetch_session(transport,scope,second,now);
    ProgramWorkspace a(c,ctx,&transport),b(c,ctx2,&transport);
    const auto roster="hr-role-roster",preview="hr-role-preview",request="hr-role-request",review="hr-role-review",approve="hr-role-approve",commit="hr-role-commit";
    auto wrong=ctx;wrong.hints.erase("staff.membership.revoke");ProgramWorkspace unauthorized(c,wrong,&transport);
    denied([&]{unauthorized.load(roster,proof,clock);});
    assert(a.choices(preview,0,now).empty());a.load(roster,proof,clock);
    auto persons=a.choices(preview,0,now);assert(persons.size()==1);auto member=persons[0].value;
    denied([&]{a.prepare(action(request),{member,"registration-desk","ignored"},now);});
    denied([&]{a.prepare(action(preview),{member,"event-director"},now);});
    auto exact=a.prepare(action(preview),{member,"registration-desk"},now);
    assert(a.execute(ui,action(preview),exact,{proof,{}},clock).find("registration-desk")!=std::string::npos);
    auto stale=a.prepare(action(request),{member,"registration-desk","ignored"},now);
    auto label_change=c.invoke(scope,"hr-personnel-label",{{"membership_id",Json{member}},{"revision",Json{std::int64_t(1)}},{"display_name",Json{std::string("Synthetic reviewed role member")}}},proof);
    assert(label_change.as<Object>().at("state").as<std::string>()=="updated");
    denied([&]{a.execute(ui,action(request),stale,{proof,{}},clock);});
    a.load(roster,proof,clock);
    exact=a.prepare(action(preview),{member,"registration-desk"},now);
    a.execute(ui,action(preview),exact,{proof,{}},clock);
    auto req=a.prepare(action(request),{member,"registration-desk","ignored"},now);
    auto tampered=req;tampered["review"]=Json{std::string(64,'0')};denied([&]{a.review(action(request),tampered,now);});
    assert(a.execute(ui,action(request),req,{proof,{}},clock).find("pending")!=std::string::npos);
    a.load(roster,proof,clock);assert(a.choices(review,0,now).empty());
    b.load(roster,second,clock);auto pending=b.choices(review,0,now);assert(pending.size()==1);auto rid=pending[0].value;
    auto rev=b.prepare(action(review),{rid},now);b.execute(ui,action(review),rev,{second,{}},clock);
    assert(b.choices(commit,0,now).empty());auto vote=b.prepare(action(approve),{rid,"ignored"},now);
    assert(b.execute(ui,action(approve),vote,{second,{}},clock).find("approved")!=std::string::npos);
    a.load(roster,proof,clock);auto approved=a.choices(review,0,now);assert(approved.size()==1&&approved[0].value==rid);
    rev=a.prepare(action(review),{rid},now);a.execute(ui,action(review),rev,{proof,{}},clock);
    assert(a.choices(approve,0,now).empty());auto done=a.prepare(action(commit),{rid,"ignored"},now);
    assert(a.review(action(commit),done,now).find("Exact after grants")!=std::string::npos);
    assert(a.execute(ui,action(commit),done,{proof,{}},clock).find("updated")!=std::string::npos);
    denied([&]{a.execute(ui,action(commit),done,{proof,{}},clock);});
    assert(a.choices(commit,0,now).empty());
    std::cout<<"Actual compiled role controller: owning TLS review/request/approve/commit, privilege and forged/stale proof denials, actor-specific pending lists passed.\n";
}
