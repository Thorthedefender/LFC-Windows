// Actual portable native shift read and selection labels, fixture transport only.
#include "api/shift_workspace.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace lfc::api;

struct Fixture final : Transport {
    std::string body;
    int reads=0;
    std::string get(std::string_view,std::string_view) override {
        throw std::runtime_error("Unexpected fixture GET");
    }
    std::string post(std::string_view path,std::string_view fields,std::string_view,std::string_view) override {
        if(!path.ends_with("/console/shifts")||fields!="{}")throw std::runtime_error("Only fixture read permitted");
        ++reads;return body;
    }
};
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    std::ifstream in(argv[1]);std::ostringstream contract;contract<<in.rdbuf();
    Fixture fixture;ConsoleClient client(fixture,contract.str());
    Scope scope{"00000000-0000-4000-8000-000000000001","00000000-0000-4000-8000-000000000002"};
    Context context{scope,"fixture","volunteer","Fixture event",{"staff.shift.read"},200};
    ShiftWorkspace workspace(client,fixture,context);
    const std::string a="00000000-0000-4000-8000-000000000010",b="00000000-0000-4000-8000-000000000011",
       c="00000000-0000-4000-8000-000000000012",dept="00000000-0000-4000-8000-000000000020",
       dept2="00000000-0000-4000-8000-000000000021";
    auto row=[](const std::string& id,const std::string& d,std::string_view start,std::string_view end){
        return "{\"id\":\""+id+"\",\"department_id\":\""+d+"\",\"name\":\"Registration desk\",\"starts_at\":\""+
            std::string(start)+"\",\"ends_at\":\""+std::string(end)+"\",\"capacity\":10}";
    };
    auto make=[](const std::string& rows){return "{\"items\":["+rows+"]}";};
    auto has=[](const std::string& s,std::string_view part){return s.find(part)!=std::string::npos;};
    int failed=0;
    auto check=[&](bool good,std::string_view label){if(!good)++failed;std::cout<<(good?"PASS ":"FAIL ")<<label<<"\n";};
    auto earlier=row(a,dept,"2027-01-02T23:00:00.000Z","2027-01-03T01:00:00.000Z");
    auto duplicate=row(b,dept2,"2027-01-02T23:00:00.000Z","2027-01-03T01:00:00.000Z");
    auto later=row(c,dept,"2027-01-03T03:00:00.000Z","2027-01-03T05:00:00.000Z");
    fixture.body=make(later+","+duplicate+","+earlier);
    auto display=workspace.load("shifts","fixture",[]{return 100;});
    auto choices=workspace.choices("shift-apply",0,100);
    check(has(display,"Shifts shown: 3")&&has(display,a)&&has(display,b)&&has(display,dept2),"count and exact shift/department references");
    check(choices.size()==3&&choices[0].value==a&&choices[1].value==b&&choices[2].value==c,"chronology and stable tie refs");
    check(choices.size()==3&&choices[0].label!=choices[1].label&&has(choices[0].label,a)&&has(choices[1].label,b),"duplicate label disambiguation");
    check(has(display,"2027-01-02 (UTC)")&&has(display,"2027-01-03 (UTC)")&&has(display,"2027-01-03T01:00:00.000Z"),"day headings and midnight end retained");
    check(has(display,"maximum, not open places"),"maximum capacity remains advisory");
    fixture.body=make("");
    auto empty=workspace.load("shifts","fixture",[]{return 101;});
    check(has(empty,"Shifts shown: 0")&&has(empty,"No accessible shifts.")&&workspace.choices("shift-apply",0,101).empty(),"empty refresh clears choices");
    std::string many;
    for(int n=0;n<101;n++){std::string id="00000000-0000-4000-8000-"+std::to_string(100000000000LL+n);
        if(n)many+=",";many+=row(id,dept,"2027-01-02T23:00:00.000Z","2027-01-03T01:00:00.000Z");}
    fixture.body=make(many);
    auto limited=workspace.load("shifts","fixture",[]{return 102;});
    check(has(limited,"Shifts shown: 100")&&has(limited,"Limited")&&workspace.choices("shift-apply",0,102).empty(),"bounded list and original action hold");
    check(fixture.reads==3,"only three read requests");
    return failed?1:0;
}
