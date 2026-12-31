// Portable native HR read/review path, using only returned TEST projections.
#include "api/hr_workspace.hpp"
#include <fstream>
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace lfc::api;
struct Fixture final : Transport {
    std::string body;
    int reads=0;
    std::string get(std::string_view,std::string_view) override {throw std::runtime_error("Unexpected GET");}
    std::string post(std::string_view path,std::string_view fields,std::string_view,std::string_view) override {
        if(!path.ends_with("/console/hr-roster")||fields!="{}")throw std::runtime_error("Only fixture read permitted");
        ++reads;return body;
    }
};
int main(int argc,char** argv){
    if(argc!=2 && argc!=3)return 2;
    std::ifstream in(argv[1]);std::ostringstream contract;contract<<in.rdbuf();
    Fixture fixture;ConsoleClient client(fixture,contract.str());
    Context context{{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"},
        "fixture","fixture","Fixture event",{"staff.shift.manage","staff.membership.read"},200};
    HrWorkspace hr(client,context);
    auto id=[](int n){return "00000000-0000-4000-8000-1000000000"+std::to_string(n);};
    auto has=[](const std::string& s,std::string_view p){return s.find(p)!=std::string::npos;};
    if(argc==3){
        std::ifstream data(argv[2]);std::ostringstream input;input<<data.rdbuf();fixture.body=input.str();
        auto view=hr.load("fixture",[]{return 100;});
        auto choices=hr.choices("hr-shift-review",100);
        for(auto& row:choices)if(!has(view,row.value)||!has(row.label,row.value))return 1;
        if(choices.empty())return 1;
        std::cout<<"PASS actual owning volunteer queue and exact request identities\n";
        return 0;
    }
    auto request=[&](int n,int shift,std::string start,std::string end,bool eligible){
        return "{\"request_id\":\""+id(n)+"\",\"shift_id\":\""+id(shift)+"\",\"shift_name\":\"Help desk\",\"department\":\"Registration\",\"starts_at\":\""+start+"\",\"ends_at\":\""+end+"\",\"capacity\":2,\"assigned\":1,\"member\":\"Alex\",\"role\":\"volunteer\",\"review\":\""+std::string(64,'a')+"\",\"can_approve\":"+(eligible?"true":"false")+"}";
    };
    auto person=[&](int n,std::string state){
        return "{\"membership_id\":\""+id(n)+"\",\"display_name\":\"Alex\",\"role\":\"volunteer\",\"state\":\""+state+"\",\"revision\":3}";
    };
    auto make=[](std::string personnel,std::string pending,bool limited){
        return "{\"limited\":"+std::string(limited?"true":"false")+",\"personnel\":["+personnel+"],\"departments\":[],\"pending\":["+pending+"]}";
    };
    auto early=request(11,21,"2027-01-02T23:00:00.000Z","2027-01-03T01:00:00.000Z",true);
    auto same=request(12,22,"2027-01-02T23:00:00.000Z","2027-01-03T01:00:00.000Z",true);
    auto late=request(13,23,"2027-01-03T02:00:00.000Z","2027-01-03T03:00:00.000Z",false);
    fixture.body=make(person(31,"active")+","+person(32,"offboarded"),late+","+same+","+early,false);
    auto view=hr.load("fixture",[]{return 100;});
    auto choices=hr.choices("hr-shift-review",100);
    auto people=hr.choices("hr-personnel-label",100);
    int failures=0;
    auto check=[&](bool ok,std::string_view label){failures+=!ok;std::cout<<(ok?"PASS ":"FAIL ")<<label<<"\n";};
    check(choices.size()==3&&choices[0].value==id(11)&&choices[1].value==id(12)&&choices[2].value==id(13),"earliest shift then stable request ID");
    check(has(view,"Pending volunteer requests (3)")&&has(view,"2027-01-02 (UTC)")&&has(view,"2027-01-03 (UTC)")&&has(view,"2027-01-03T01:00:00.000Z"),"counts and exact UTC day boundaries");
    check(has(view,id(11))&&has(view,id(12))&&has(view,id(21))&&has(view,id(22))&&has(view,"volunteer"),"roster shows exact request, shift and role");
    check(choices.size()==3&&has(choices[0].label,choices[0].value)&&has(choices[1].label,choices[1].value)&&has(choices[2].label,id(13))&&has(choices[2].label,"rejection only"),"all choices identify exact request and eligibility");
    check(people.size()==1&&people[0].value==id(31)&&has(people[0].label,id(31))&&has(view,id(32)),"exact member identities; offboarded not offered");
    auto& registry=actions();auto a=std::find_if(registry.begin(),registry.end(),[](const auto& row){return row.command=="hr-shift-review";});
    if(a==registry.end())return 2;
    auto fields=hr.prepare(*a,{id(12),"ignored","true"},100);
    auto review=hr.review(*a,fields,100);
    check(fields.at("review").as<std::string>()==std::string(64,'a')&&has(review,id(12))&&has(review,id(22)),"exact owning review digest and both references");
    bool denied=false;try{hr.prepare(*a,{id(13),"ignored","true"},100);}catch(const std::exception&){denied=true;}
    check(denied&&hr.choices("hr-shift-review",130).empty(),"rejection-only and expiry guards remain");
    fixture.body=make("","",false);view=hr.load("fixture",[]{return 101;});
    check(has(view,"No pending volunteer requests in this projection.")&&hr.choices("hr-shift-review",101).empty(),"empty refresh clears earlier selections");
    fixture.body=make("",early,true);view=hr.load("fixture",[]{return 102;});
    check(has(view,"Limited HR roster; writes disabled.")&&has(view,id(11))&&hr.choices("hr-shift-review",102).empty(),"limited response remains read only");
    check(fixture.reads==3,"no mutation or extra provider requests");
    return failures?1:0;
}
