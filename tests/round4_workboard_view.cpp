// Portable read-only rendering through the actual native workboard load path.
// Fixture transport only; no login, network or mutation.
#include "api/workboard_workspace.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace lfc::api;

struct Fixture final : Transport {
    std::string body;
    int reads=0;
    std::string get(std::string_view path,std::string_view) override {
        if(!path.ends_with("/logistics/dashboard"))throw std::runtime_error("Unexpected fixture read");
        ++reads;return body;
    }
    std::string post(std::string_view,std::string_view,std::string_view,std::string_view) override {
        throw std::runtime_error("No fixture writes");
    }
};

int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream in(argv[1]);std::ostringstream contract;contract<<in.rdbuf();
    Fixture fixture;
    ConsoleClient client(fixture,contract.str());
    Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    Context context{scope,"fixture","volunteer","Fixture event",{"staff.shift.read"},200};
    WorkboardWorkspace workspace(client,fixture,context);
    const std::string rows=R"([{"id":"00000000-0000-4000-8000-000000000010","title":"History task","state":"completed","revision":2},{"id":"00000000-0000-4000-8000-000000000011","title":"Radio duty","state":"assigned","revision":0},{"id":"00000000-0000-4000-8000-000000000012","title":"Radio duty","state":"in-progress","revision":1},{"id":"00000000-0000-4000-8000-000000000013","title":"Cancelled task","state":"cancelled","revision":1}])";
    auto make=[&](std::string tasks,bool limited){
        return "{\"event_id\":\""+scope.event+"\",\"tasks\":"+tasks+",\"announcements\":[],\"inventory\":[],\"truncated\":"+(limited?"true":"false")+"}";
    };
    auto has=[](const std::string& s,std::string_view part){return s.find(part)!=std::string::npos;};
    int failed=0;
    auto check=[&](bool good,std::string_view label){
        if(!good){++failed;std::cout<<"FAIL ";}else std::cout<<"PASS ";
        std::cout<<label<<"\n";
    };
    fixture.body=make(rows,false);
    auto first=workspace.load("logistics:dashboard","fixture",[]{return 100;});
    check(has(first,"In progress (1 shown)")&&has(first,"Assigned (1 shown)")&&has(first,"History (2 shown)"),"group counts");
    check(first.find("In progress (1 shown)")<first.find("Assigned (1 shown)")&&
          first.find("Assigned (1 shown)")<first.find("History task"),"active first even with older provider order");
    check(has(first,"00000000-0000-4000-8000-000000000011")&&has(first,"00000000-0000-4000-8000-000000000012"),"duplicate titles distinguishable");
    fixture.body=make(rows,true);
    auto limited=workspace.load("logistics:dashboard","fixture",[]{return 101;});
    check(has(limited,"Limited")&&has(limited,"counts describe returned rows only")&&has(limited,"In progress (1 shown)"),"limited display remains visible and explicitly incomplete");
    fixture.body=make("[]",false);
    auto empty=workspace.load("logistics:dashboard","fixture",[]{return 102;});
    check(has(empty,"No tasks in this view.")&&has(empty,"No announcements in this view.")&&has(empty,"No inventory in this view."),"empty sections distinct");
    check(fixture.reads==3&&!has(empty,"Radio duty"),"refresh replaces old view");
    return failed?1:0;
}
