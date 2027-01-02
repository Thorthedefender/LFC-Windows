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
    if(argc!=2 && argc!=3 && argc!=4)return 2;
    std::ifstream in(argv[1]);std::ostringstream contract;contract<<in.rdbuf();
    Fixture fixture;ConsoleClient client(fixture,contract.str());
    Context context{{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"},
        "fixture","fixture","Fixture event",{"staff.shift.manage","staff.membership.read"},200};
    HrWorkspace hr(client,context);
    auto id=[](int n){return "00000000-0000-4000-8000-1000000000"+std::to_string(n);};
    auto has=[](const std::string& s,std::string_view p){return s.find(p)!=std::string::npos;};
    if(argc==4&&std::string_view(argv[3])=="personnel"){
        std::ifstream data(argv[2]);std::ostringstream input;input<<data.rdbuf();fixture.body=input.str();
        auto view=hr.load("fixture",[]{return 100;});
        auto parsed=parse_json(fixture.body).as<Object>();
        const auto& members=parsed.at("personnel").as<Array>();
        auto active=hr.choices("hr-personnel-label",100);
        bool limited=parsed.at("limited").as<bool>();
        std::size_t expected=0;
        for(auto group:std::vector<std::pair<std::string,std::string>>{{"active","Active personnel"},{"pending","Pending memberships"},{"offboarded","Offboarded personnel"}}){
            std::size_t count=0;
            auto heading=view.find(group.second+" (");
            for(const auto& entry:members){
                const auto& r=entry.as<Object>();
                if(r.at("state").as<std::string>()!=group.first)continue;
                ++count;
                auto member_id=r.at("membership_id").as<std::string>();
                if(view.find(member_id)==std::string::npos||view.find(member_id)<heading)return 1;
                if(group.first=="active"){
                    ++expected;
                    if(!limited&&std::none_of(active.begin(),active.end(),[&](const auto& c){return c.value==member_id&&has(c.label,member_id);}))return 1;
                }
            }
            if(!has(view,group.second+" ("+std::to_string(count)+")"))return 1;
        }
        if(active.size()!=(limited?0:expected))return 1;
        if(limited&&!has(view,"Returned personnel only; counts are not event totals."))return 1;
        std::cout<<"PASS actual owning personnel groups, exact active selections and limit guard\n";
        return 0;
    }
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
    check(choices.size()==3&&has(choices[0].label,choices[0].value)&&has(choices[1].label,choices[1].value)&&has(choices[2].label,id(13))&&has(choices[2].label,"approval unavailable; owning Staff must check rejection"),"all choices identify exact request and eligibility");
    check(people.size()==1&&people[0].value==id(31)&&has(people[0].label,id(31))&&has(view,id(32)),"exact member identities; offboarded not offered");
    // Mixed-state input may come from earlier reviewed providers. The native
    // display must keep currently eligible personnel distinct from history.
    fixture.body=make(person(34,"offboarded")+","+person(35,"pending")+","+person(36,"active")+","+person(31,"active")+","+person(32,"offboarded"),early,false);
    view=hr.load("fixture",[]{return 100;});
    people=hr.choices("hr-personnel-label",100);
    check(has(view,"Active personnel (2)")&&has(view,"Pending memberships (1)")&&has(view,"Offboarded personnel (2)"),"explicit membership state counts");
    check(view.find("Active personnel (2)")<view.find(id(31))&&view.find(id(31))<view.find(id(36))&&view.find(id(36))<view.find("Pending memberships (1)")&&view.find("Pending memberships (1)")<view.find(id(35))&&view.find(id(35))<view.find("Offboarded personnel (2)")&&view.find(id(32))<view.find(id(34)),"current staff before historical rows and stable exact references");
    check(people.size()==2&&people[0].value==id(31)&&people[1].value==id(36),"active selection order matches display");
    fixture.body=make(person(31,"active")+","+person(32,"offboarded"),late+","+same+","+early,false);
    view=hr.load("fixture",[]{return 100;});
    auto& registry=actions();auto a=std::find_if(registry.begin(),registry.end(),[](const auto& row){return row.command=="hr-shift-review";});
    if(a==registry.end())return 2;
    auto fields=hr.prepare(*a,{id(12),"ignored","true"},100);
    auto review=hr.review(*a,fields,100);
    check(fields.at("review").as<std::string>()==std::string(64,'a')&&has(review,id(12))&&has(review,id(22)),"exact owning review digest and both references");
    bool denied=false;try{hr.prepare(*a,{id(13),"ignored","true"},100);}catch(const std::exception&){denied=true;}
    check(denied&&hr.choices("hr-shift-review",130).empty(),"approval unavailable and expiry guards remain");
    fixture.body=make("","",false);view=hr.load("fixture",[]{return 101;});
    check(has(view,"Active personnel (0)")&&has(view,"Pending memberships (0)")&&has(view,"Offboarded personnel (0)")&&has(view,"No pending volunteer requests in this projection.")&&hr.choices("hr-shift-review",101).empty(),"empty refresh clears earlier selections");
    fixture.body=make("",early,true);view=hr.load("fixture",[]{return 102;});
    check(has(view,"Limited HR roster; writes disabled.")&&has(view,"Returned personnel only; counts are not event totals.")&&has(view,id(11))&&hr.choices("hr-shift-review",102).empty(),"limited response remains read only");
    check(fixture.reads==5,"no mutation or extra provider requests");
    return failures?1:0;
}
