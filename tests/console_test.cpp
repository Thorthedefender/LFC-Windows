#include "api/console.hpp"
#include "api/operations.hpp"
#include "api/desk.hpp"
#include "api/desk_workspace.hpp"
#include "offline/crypto.hpp"
#include <filesystem>
#include <stdexcept>
#include "hardware/badge.hpp"
#include "api/program.hpp"
#include "api/program_workspace.hpp"
#include <algorithm>
#include "api/finance.hpp"
#include "api/safety.hpp"
#include "api/workspace_actions.hpp"
#include <cassert>
#include <fstream>
#include <sstream>

std::string file(const char* path){std::ifstream s(path);std::ostringstream b;b<<s.rdbuf();return b.str();}
class UnwritableJournal final:public lfc::offline::DeviceStorage {
public:
    bool exists()override{return false;}
    std::string read()override{throw std::runtime_error("No record");}
    void write(std::string_view)override{throw std::runtime_error("Test disk unavailable");}
};
class ProjectionFixture final:public lfc::api::Transport {
public:
    std::string body;
    std::string get(std::string_view,std::string_view)override{return body;}
    std::string post(std::string_view,std::string_view,std::string_view,std::string_view)override{return body;}
};
class DropReceipt final:public lfc::api::Transport {
    lfc::api::Transport& inner_;bool drop_=true;
public:
    explicit DropReceipt(lfc::api::Transport& inner):inner_(inner){}
    std::string get(std::string_view path,std::string_view staff)override{return inner_.get(path,staff);}
    std::string post(std::string_view path,std::string_view body,std::string_view staff,std::string_view reg)override{
        auto response=inner_.post(path,body,staff,reg);
        if(drop_&&path.ends_with("/console/desk")&&lfc::api::parse_json(body).as<lfc::api::Object>().at("action").as<std::string>()=="reissue"){
            drop_=false;throw std::runtime_error("Test: provider response lost after commit");
        }
        return response;
    }
};
class DropNotice final:public lfc::api::Transport {
    lfc::api::Transport& inner_;bool drop_=true;
public:
    explicit DropNotice(lfc::api::Transport& inner):inner_(inner){}
    std::string get(std::string_view path,std::string_view staff)override{return inner_.get(path,staff);}
    std::string post(std::string_view path,std::string_view body,std::string_view staff,std::string_view reg)override{
        auto response=inner_.post(path,body,staff,reg);
        if(drop_&&path.ends_with("/logistics/announcement-publish")){drop_=false;throw std::runtime_error("Test notice publication response lost");}
        return response;
    }
};
int main(int argc,char** argv){
    assert(argc==21);
    lfc::api::CurlTransport transport(argv[1],argv[4]);
    lfc::api::ConsoleClient client(transport,file(argv[5]));
    lfc::api::Scope scope{argv[2],argv[3]};
    auto staff=file(argv[6]),reg=file(argv[7]),wrong=file(argv[8]);
    auto context=lfc::api::fetch_session(transport,scope,staff,1800000000);
    assert(context.active(1800000000)&&context.hints.contains("reg.attendee.lookup"));
    auto directory=client.invoke(scope,"directory",{},staff).as<lfc::api::Object>();
    assert(!directory.at("items").as<lfc::api::Array>().empty());
    auto lookup=client.desk(scope,"lookup",argv[9],{},"aabbccdd-1234-4321-a123-abcde1234567",staff,reg).as<lfc::api::Object>();
    assert(lookup.at("delivery").as<std::string>()=="responded");
    assert(lookup.at("result").as<lfc::api::Object>().at("attendee_id").as<std::string>()==argv[9]);
    auto report=client.invoke(scope,"finance",{},staff,reg).as<lfc::api::Object>();
    assert(report.at("report").as<lfc::api::Object>().at("net_minor").as<std::int64_t>()==1000);
    auto privacy=client.desk(scope,"privacy-queue",scope.event,{},"aabbccdd-1234-4321-a123-abcde1234568",staff,reg).as<lfc::api::Object>();
    assert(privacy.at("delivery").as<std::string>()=="responded");
    bool denied=false;try{client.invoke(scope,"finance",{},staff,wrong);}catch(const std::exception&){denied=true;}assert(denied);
    bool invalid=false;try{client.invoke(scope,"directory",{{"extra",lfc::api::Json{true}}},staff);}catch(const std::invalid_argument&){invalid=true;}assert(invalid);
    lfc::api::CurlTransport logistics(argv[10],argv[4]);
    lfc::api::Operations ops(client,logistics,scope);
    assert(ops.members(staff).size()==3);
    lfc::api::Shift shift{"aabbccdd-1234-4321-a123-abcde1234590",argv[11],"Synthetic shift","2027-01-15T01:00:00.000Z","2027-01-15T02:00:00.000Z",2};
    assert(ops.create_shift(shift,staff)=="created");
    lfc::api::ShiftWorkspace shifts(client,logistics,context);lfc::api::WorkspaceActions shift_ui(client,logistics,scope);
    auto shift_action=[&](std::string_view name){return *std::find_if(lfc::api::actions().begin(),lfc::api::actions().end(),[&](auto& a){return a.command==name;});};
    auto apply_shift=shift_action("shift-apply"),assign_shift=shift_action("shift-assign");
    std::int64_t shift_now=1800000000;auto shift_clock=[&]{return shift_now;};
    assert(shifts.load("shifts",staff,shift_clock).find("Synthetic shift")!=std::string::npos);
    assert(shifts.choices("shift-apply",0,shift_now).at(0).value==shift.id);
    bool rejected_shift=false;try{shifts.prepare(apply_shift,{"aabbccdd-1234-4321-a123-abcde1234fff"},shift_now);}catch(const std::exception&){rejected_shift=true;}assert(rejected_shift);
    auto application=shifts.prepare(apply_shift,{shift.id},shift_now);
    assert(shifts.review(apply_shift,application,shift_now).find("Synthetic shift")!=std::string::npos);
    shift_now+=30;rejected_shift=false;try{shifts.execute(shift_ui,apply_shift,application,{staff,{}},shift_clock);}catch(const std::exception&){rejected_shift=true;}assert(rejected_shift);
    shift_now=1800000000;shifts.load("shifts",staff,shift_clock);
    application=shifts.prepare(apply_shift,{shift.id},shift_now);
    assert(shifts.execute(shift_ui,apply_shift,application,{staff,{ }},shift_clock).find("pending")!=std::string::npos);
    assert(!shifts.fresh("shift-apply",shift_now));
    shifts.load("shifts",staff,shift_clock);
    auto active=shifts.choices("shift-assign",1,shift_now);assert(std::any_of(active.begin(),active.end(),[&](auto& row){return row.value==argv[12];}));
    auto assigned=shifts.prepare(assign_shift,{shift.id,argv[12]},shift_now);
    assert(shifts.review(assign_shift,assigned,shift_now).find("membership")!=std::string::npos);
    assert(shifts.execute(shift_ui,assign_shift,assigned,{staff,{}},shift_clock).find("assigned")!=std::string::npos);
    assert(ops.assign_shift(shift.id,argv[12],staff)=="already-assigned");
    auto no_directory=context;no_directory.hints.erase("staff.membership.read");lfc::api::ShiftWorkspace limited_shift(client,logistics,no_directory);
    limited_shift.load("shifts",staff,shift_clock);assert(limited_shift.choices("shift-assign",1,shift_now).empty());
    rejected_shift=false;try{limited_shift.prepare(assign_shift,{shift.id,argv[12]},shift_now);}catch(const std::exception&){rejected_shift=true;}assert(rejected_shift);

    assert(ops.shifts(staff).at(0).name=="Synthetic shift");
    std::string task="aabbccdd-1234-4321-a123-abcde1234591";
    assert(ops.create_task(task,argv[11],argv[12],"Synthetic task",staff)=="assigned");
    lfc::api::WorkboardWorkspace workboard(client,logistics,context);
    auto task_action=*std::find_if(lfc::api::actions().begin(),lfc::api::actions().end(),[](auto& a){return a.command=="logistics:task-advance";});
    std::int64_t task_now=1800000000;auto tc=[&]{return task_now;};
    assert(workboard.load("logistics:dashboard",staff,tc).find("Synthetic task")!=std::string::npos);
    assert(workboard.choices(task_action.command,0,task_now).at(0).value==task);
    assert(workboard.choices(task_action.command,2,task_now,task).at(0).value=="in-progress");
    bool conflict=false;try{workboard.prepare(task_action,{task,"0","completed"},task_now);}catch(const std::exception&){conflict=true;}assert(conflict);
    auto first_task=workboard.prepare(task_action,{task,"999","in-progress"},task_now);
    assert(first_task.at("expected").as<std::int64_t>()==0);
    assert(workboard.review(task_action,first_task,task_now).find("Synthetic task")!=std::string::npos);
    task_now+=30;conflict=false;try{workboard.execute(task_action,first_task,staff,tc);}catch(const std::exception&){conflict=true;}assert(conflict);
    task_now=1800000000;workboard.load("logistics:dashboard",staff,tc);
    first_task=workboard.prepare(task_action,{task,"0","in-progress"},task_now);
    auto tampered_task=first_task;tampered_task["expected"]=lfc::api::Json{std::int64_t{1}};
    conflict=false;try{workboard.execute(task_action,tampered_task,staff,tc);}catch(const std::exception&){conflict=true;}assert(conflict);
    assert(workboard.execute(task_action,first_task,staff,tc).find("in-progress")!=std::string::npos);
    assert(!workboard.fresh(task_action.command,task_now)&&ops.dashboard(staff).tasks.at(0).revision==1);
    conflict=false;try{ops.advance_task(task,0,"completed",staff);}catch(const std::exception&){conflict=true;}assert(conflict);
    workboard.load("logistics:dashboard",staff,tc);auto complete=workboard.prepare(task_action,{task,"1","completed"},task_now);
    assert(workboard.execute(task_action,complete,staff,tc).find("completed")!=std::string::npos);
    workboard.load("logistics:dashboard",staff,tc);assert(workboard.choices(task_action.command,0,task_now).empty());
    const std::string stale_task="aabbccdd-1234-4321-a123-abcde1234592";
    assert(ops.create_task(stale_task,argv[11],argv[12],"Competing task",staff)=="assigned");
    auto read_only=context;read_only.hints.erase("staff.shift.manage");lfc::api::WorkboardWorkspace restricted(client,logistics,read_only);
    restricted.load("logistics:dashboard",staff,tc);assert(restricted.choices(task_action.command,2,task_now,stale_task).size()==1);
    conflict=false;try{restricted.prepare(task_action,{stale_task,"0","cancelled"},task_now);}catch(const std::exception&){conflict=true;}assert(conflict);
    workboard.load("logistics:dashboard",staff,tc);auto stale_review=workboard.prepare(task_action,{stale_task,"0","in-progress"},task_now);
    assert(ops.advance_task(stale_task,0,"cancelled",staff)=="cancelled");
    conflict=false;try{workboard.execute(task_action,stale_review,staff,tc);}catch(const std::exception&){conflict=true;}assert(conflict);
    ProjectionFixture workboard_projection;lfc::api::WorkboardWorkspace projected_board(client,workboard_projection,context);
    workboard_projection.body="{\"event_id\":\""+scope.event+"\",\"tasks\":[],\"announcements\":[],\"inventory\":[],\"truncated\":true}";
    assert(projected_board.load("logistics:dashboard",staff,tc).find("Limited")!=std::string::npos);
    assert(projected_board.choices(task_action.command,0,task_now).empty());
    workboard_projection.body="{\"event_id\":\""+scope.event+"\",\"tasks\":[{\"id\":\"bad\",\"title\":\"test\",\"state\":\"assigned\",\"revision\":0}],\"announcements\":[],\"inventory\":[],\"truncated\":false}";
    conflict=false;try{projected_board.load("logistics:dashboard",staff,tc);}catch(const std::exception&){conflict=true;}assert(conflict);

    bool isolated=false;try{lfc::api::Operations other(client,logistics,{scope.org,argv[13]});other.dashboard(staff);}catch(const std::exception&){isolated=true;}assert(isolated);
    lfc::api::RegistrationDesk desk(client,scope);lfc::api::DeskProof proofs{staff,reg};
    auto found=desk.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234601",proofs);
    assert(found.result&&found.result->name=="Synthetic attendee"&&found.result->orders.size()==1&&found.result->badges.size()==1);
    assert(desk.adjust(argv[9],"Synthetic corrected",0,"aabbccdd-1234-4321-a123-abcde1234602",proofs).result.value()=="updated");
    auto again=desk.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234603",proofs);
    assert(again.result&&again.result->name=="Synthetic corrected");
    // Admit the original badge, then replace it with a lost owning-provider
    // acknowledgement. The next fresh exact session must recover the same IDs.
    assert(desk.check_in("aabbccdd-1234-4321-a123-abcde1234630",file(argv[14]),"aabbccdd-1234-4321-a123-abcde1234631",proofs).result.value()=="confirmed");
    auto state=std::filesystem::path(argv[20])/"replacement.lfc";
    auto device=std::string("aabbccdd-1234-4321-a123-abcde1234632");
    auto trust=std::string(64,'a');
    lfc::offline::OpenSslCrypto crypto(std::vector<unsigned char>(32,0x5a));
    const auto request="aabbccdd-1234-4321-a123-abcde1234604",operation="aabbccdd-1234-4321-a123-abcde1234605";
    auto clock=[](){return std::int64_t(1800000000);};
    {
        lfc::offline::FileStorage storage(state);lfc::api::ReplacementJournal journal(crypto,storage,scope,context.actor,device,trust);
        DropReceipt drop(transport);lfc::api::ConsoleClient wrapped(drop,file(argv[5]));
        lfc::api::DeskWorkspace desk_work(wrapped,context,&journal);
        auto exact=desk_work.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234633",proofs,clock());
        assert(exact.badges.size()==1&&exact.badges[0].checked_in&&desk_work.can_prepare(clock()));
        desk_work.prepare(exact.badges[0].id,request,operation,clock());
        assert(desk_work.pending()&&journal.load()==desk_work.pending()&&!desk_work.can_lookup(clock()));
        bool lost=false;try{desk_work.submit(proofs,clock);}catch(const std::exception&){lost=true;}
        assert(lost&&desk_work.can_retry(clock())&&journal.load()==desk_work.pending());
        auto ciphertext=storage.read();assert(ciphertext.find(exact.name)==std::string::npos&&ciphertext.find(request)==std::string::npos&&ciphertext.find(staff)==std::string::npos);
    }
    {
        lfc::offline::FileStorage storage(state);
        lfc::api::ReplacementJournal wrong_actor(crypto,storage,scope,"aabbccdd-1234-4321-a123-abcde1234634",device,trust);
        lfc::api::DeskWorkspace denied(client,context,&wrong_actor);
        assert(!denied.journal_ready()&&!denied.can_retry(clock()));
        lfc::offline::OpenSslCrypto bad_key(std::vector<unsigned char>(32,0x5b));
        lfc::api::ReplacementJournal wrong_key(bad_key,storage,scope,context.actor,device,trust);
        lfc::api::DeskWorkspace bad(client,context,&wrong_key);assert(!bad.journal_ready());
    }
    lfc::api::DeskResult<lfc::api::BadgePrintCredential> badge;
    {
        auto fresh=lfc::api::fetch_session(transport,scope,staff,clock());
        lfc::offline::FileStorage storage(state);lfc::api::ReplacementJournal journal(crypto,storage,scope,fresh.actor,device,trust);
        lfc::api::DeskWorkspace recovered(client,fresh,&journal);
        assert(recovered.can_retry(clock())&&recovered.pending()->request==request&&recovered.pending()->operation==operation&&recovered.pending()->prior_revision==found.result->badges[0].revision);
        auto confirmed=recovered.submit(proofs,clock);
        assert(confirmed.badge.revision==found.result->badges[0].revision+1&&confirmed.expires_epoch>clock()&&confirmed.expires_epoch<=clock()+30);
        assert(!recovered.pending()&&journal.load()&&!journal.load()->pending());
        badge=lfc::api::DeskResult<lfc::api::BadgePrintCredential>{"responded",std::move(confirmed.badge)};
    }
    {
        lfc::offline::FileStorage storage(state);auto previous=storage.read();
        lfc::api::ReplacementJournal journal(crypto,storage,scope,context.actor,device,trust);lfc::api::DeskWorkspace reopened(client,context,&journal);
        assert(reopened.journal_ready()&&reopened.can_lookup(clock())&&!reopened.can_retry(clock()));
        auto altered=previous;altered.back()=static_cast<char>(altered.back()^1);storage.write(altered);
        lfc::api::DeskWorkspace corrupt(client,context,&journal);assert(!corrupt.journal_ready()&&!corrupt.can_retry(clock()));
        storage.write(previous);
    }
    bool wrong_scope=false;try{lfc::api::provider_credential_expiry(*badge.result,{scope.org,argv[13]},clock());}catch(const std::exception&){wrong_scope=true;}assert(wrong_scope);
    bool expired=false;try{lfc::api::provider_credential_expiry(*badge.result,scope,clock()+86400*365);}catch(const std::exception&){expired=true;}assert(expired);
    assert(badge.result&&badge.result->revision==found.result->badges[0].revision+1);
    {
        UnwritableJournal storage;lfc::api::ReplacementJournal journal(crypto,storage,scope,context.actor,device,trust);
        lfc::api::DeskWorkspace blocked(client,context,&journal);
        auto current=blocked.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234635",proofs,clock());
        assert(current.badges.at(0).revision==badge.result->revision);
        bool denied=false;try{blocked.prepare(current.badges[0].id,"aabbccdd-1234-4321-a123-abcde1234636","aabbccdd-1234-4321-a123-abcde1234637",clock());}catch(const std::exception&){denied=true;}
        assert(denied&&!blocked.journal_ready()&&!blocked.can_retry(clock()));
        auto unchanged=desk.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234638",proofs);
        assert(unchanged.result->badges[0].revision==badge.result->revision);
    }
    assert(desk.check_in("aabbccdd-1234-4321-a123-abcde1234606",file(argv[14]),"aabbccdd-1234-4321-a123-abcde1234607",proofs).result.value()=="revoked-or-unknown");
    auto layout=lfc::hardware::layout_badge(*badge.result,"Synthetic corrected");
    assert(!layout.dark(0,0)&&!layout.dark(3,3)&&layout.dark(4,4));
    auto pixels=lfc::hardware::raster(layout,5);int side=layout.modules*5;
    {std::ofstream out(argv[15],std::ios::binary);out<<"P5\n"<<side<<" "<<side<<"\n255\n";out.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));}
    {std::ofstream out(argv[16],std::ios::binary);out<<badge.result->credential;}
    lfc::hardware::ScanInput scanner;
    for(char c:badge.result->credential)assert(!scanner.feed(c));
    auto scanned=scanner.feed('\r');assert(scanned&&*scanned==badge.result->credential);
    assert(!scanner.feed('\n'));for(int i=0;i<2049;++i)assert(!scanner.feed('X'));assert(!scanner.feed('\r'));
    auto check=desk.check_in("aabbccdd-1234-4321-a123-abcde1234608",*scanned,"aabbccdd-1234-4321-a123-abcde1234609",proofs);
    assert(check.result.value()=="already-confirmed");
    assert(desk.check_in("aabbccdd-1234-4321-a123-abcde1234608",badge.result->credential,"aabbccdd-1234-4321-a123-abcde1234609",proofs).result.value()=="already-confirmed");
    assert(desk.check_in("aabbccdd-1234-4321-a123-abcde1234608",file(argv[14]),"aabbccdd-1234-4321-a123-abcde1234609",proofs).delivery=="conflict");
    bool wrong_proof=false;try{desk.lookup(argv[9],"aabbccdd-1234-4321-a123-abcde1234610",{staff,wrong});}catch(const std::exception&){wrong_proof=true;}assert(wrong_proof);
    std::string staff2=file(argv[17]);
    lfc::api::ProgramVendor programming(client,scope);
    const std::string room="aabbccdd-1234-4321-a123-abcde1234701",panel="aabbccdd-1234-4321-a123-abcde1234702",item="aabbccdd-1234-4321-a123-abcde1234703";
    assert(programming.room(room,"Synthetic room",50,staff)=="created");
    assert(programming.panel_apply(panel,"Synthetic panel","Fixture content",60,staff2)=="pending");
    bool self_review=false;try{programming.panel_review(panel,true,staff2);}catch(const std::exception&){self_review=true;}assert(self_review);
    lfc::api::WorkspaceActions manager(client,logistics,scope);
    lfc::api::ProgramWorkspace workspace(client,context);
    assert(lfc::api::canonical_program_time("2028-02-29T23:59:59.999Z")&&!lfc::api::canonical_program_time("2027-02-29T00:00:00.000Z")&&!lfc::api::canonical_program_time("2027-01-01T24:00:00.000Z"));
    ProjectionFixture malformed;lfc::api::ConsoleClient projected(malformed,file(argv[5]));lfc::api::ProgramVendor typed(projected,scope);
    for(std::string invalid:{"{}",R"({"rooms":[],"applications":[],"items":[],"truncated":false,"extra":0})",R"({"rooms":[{"id":"bad","name":"room","capacity":20}],"applications":[],"items":[],"truncated":false})"}){
        malformed.body=invalid;bool denied=false;try{typed.program(staff);}catch(const std::exception&){denied=true;}assert(denied);
    }
    malformed.body=R"({"rooms":[],"applications":[{"id":"aabbccdd-1234-4321-a123-abcde1234702","title":"Synthetic","state":"pending","minutes":30}],"items":[],"truncated":true})";
    lfc::api::ProgramWorkspace limited_snapshot(projected,context);
    auto fixed_clock=[](){return 1800000000LL;};
    assert(limited_snapshot.load("program-admin",staff,fixed_clock).find("Limited")!=std::string::npos);
    assert(limited_snapshot.choices("panel-review",0,1800000000).empty());

    std::int64_t display_now=1800000000;auto display_clock=[&]{return display_now;};
    auto action=[&](std::string_view command)->const lfc::api::WorkspaceAction&{
        auto& actions=lfc::api::actions();auto it=std::find_if(actions.begin(),actions.end(),[&](const auto& x){return x.command==command;});assert(it!=actions.end());return *it;
    };
    bool blocked=false;try{workspace.prepare(action("panel-review"),{panel,"true"},display_now);}catch(const std::exception&){blocked=true;}assert(blocked);
    assert(workspace.load("program-admin",staff,display_clock).find("Synthetic room")!=std::string::npos);
    assert(workspace.choices("panel-review",0,display_now).at(0).value==panel);
    blocked=false;try{workspace.prepare(action("panel-review"),{"aabbccdd-1234-4321-a123-abcde1234fff","true"},display_now);}catch(const std::exception&){blocked=true;}assert(blocked);
    auto checked=workspace.prepare(action("panel-review"),{panel,"true"},display_now);
    assert(workspace.review(action("panel-review"),checked,display_now).find("Synthetic panel")!=std::string::npos);
    assert(workspace.execute(manager,action("panel-review"),checked,proofs,display_clock).find("approved")!=std::string::npos);
    assert(!workspace.fresh("panel-schedule",display_now));
    workspace.load("program-admin",staff,display_clock);
    assert(workspace.choices("panel-schedule",1,display_now).at(0).value==panel);
    assert(workspace.choices("panel-schedule",2,display_now).at(0).value==room);
    auto schedule=workspace.prepare(action("panel-schedule"),{item,panel,room,"2027-01-15T09:00:00.000Z","2027-01-15T10:00:00.000Z"},display_now);
    display_now+=30;blocked=false;try{workspace.execute(manager,action("panel-schedule"),schedule,proofs,display_clock);}catch(const std::exception&){blocked=true;}assert(blocked);
    display_now=1800000000;workspace.load("program-admin",staff,display_clock);
    schedule=workspace.prepare(action("panel-schedule"),{item,panel,room,"2027-01-15T09:00:00.000Z","2027-01-15T10:00:00.000Z"},display_now);
    assert(workspace.execute(manager,action("panel-schedule"),schedule,proofs,display_clock).find("scheduled")!=std::string::npos);
    workspace.load("program-admin",staff,display_clock);
    auto publish=workspace.prepare(action("panel-publish"),{item,"999"},display_now);
    assert(publish.at("revision").as<std::int64_t>()==0&&workspace.revision("panel-publish",item,display_now)=="0");
    auto tampered=publish;tampered["revision"]=lfc::api::Json{std::int64_t{1}};
    blocked=false;try{workspace.execute(manager,action("panel-publish"),tampered,proofs,display_clock);}catch(const std::exception&){blocked=true;}assert(blocked);
    assert(workspace.execute(manager,action("panel-publish"),publish,proofs,display_clock).find("published")!=std::string::npos);
    const std::string collision="aabbccdd-1234-4321-a123-abcde1234709";
    assert(programming.panel_apply(collision,"Overlap panel","Fixture conflict",60,staff2)=="pending");
    assert(programming.panel_review(collision,true,staff)=="approved");
    assert(programming.panel_schedule("aabbccdd-1234-4321-a123-abcde1234710",collision,room,"2027-01-15T09:30:00.000Z","2027-01-15T10:30:00.000Z",staff)=="time-conflict");
    auto program=programming.program(staff);assert(program.rooms.size()==1&&program.items.size()==1&&program.items[0].state=="published");
    const std::string pool="aabbccdd-1234-4321-a123-abcde1234704",vendor="aabbccdd-1234-4321-a123-abcde1234705";
    assert(programming.vendor_pool(pool,"Synthetic booth",1,0,staff)=="created");
    assert(programming.vendor_apply(vendor,pool,"Synthetic artist","artist",1,staff2)=="pending");
    assert(workspace.load("vendor-admin",staff,display_clock).find("Synthetic artist")!=std::string::npos);
    assert(workspace.choices("vendor-review",0,display_now).at(0).value==vendor);
    auto vreview=workspace.prepare(action("vendor-review"),{vendor,"true"},display_now);
    assert(workspace.execute(manager,action("vendor-review"),vreview,proofs,display_clock).find("approved")!=std::string::npos);
    workspace.load("vendor-admin",staff,display_clock);assert(workspace.choices("vendor-publish",0,display_now).at(0).value==vendor);
    auto vpublish=workspace.prepare(action("vendor-publish"),{vendor},display_now);
    assert(workspace.execute(manager,action("vendor-publish"),vpublish,proofs,display_clock).find("published")!=std::string::npos);
    workspace.load("vendor-admin",staff,display_clock);
    assert(workspace.choices("vendor-verify",0,display_now).empty()); // free allocation not a settlement check
    auto limited_context=context;limited_context.hints.erase("staff.vendor.manage");lfc::api::ProgramWorkspace limited(client,limited_context);
    blocked=false;try{limited.load("vendor-admin",staff,display_clock);}catch(const std::exception&){blocked=true;}assert(blocked);
    assert(programming.vendors(staff).applications.at(0).name=="Synthetic artist");
    const std::string stock="aabbccdd-1234-4321-a123-abcde1234706",loan="aabbccdd-1234-4321-a123-abcde1234707";
    assert(ops.create_stock(stock,argv[11],"Synthetic radio",2,staff)=="created");
    assert(ops.checkout_stock(loan,stock,argv[12],2,staff)=="checked-out");
    assert(ops.dashboard(staff).inventory.at(0).available==0);
    bool oversell=false;try{ops.checkout_stock("aabbccdd-1234-4321-a123-abcde1234708",stock,argv[12],1,staff);}catch(const std::exception&){oversell=true;}assert(oversell);
    assert(ops.return_stock(loan,staff)=="returned");assert(ops.dashboard(staff).inventory.at(0).available==2);
    lfc::api::Finance finance(client,scope);lfc::api::DeskProof second{staff2,wrong};
    auto current=finance.report(proofs);assert(current&&current->reconciled&&current->net==1000&&current->pending_refund_count==0);
    const std::string refund="aabbccdd-1234-4321-a123-abcde1234801";
    assert(finance.request_refund(refund,argv[18],100,"aabbccdd-1234-4321-a123-abcde1234802",proofs).result.value()=="requested");
    assert(finance.report(proofs)->pending_refund_count==1);
    assert(finance.approve_refund(refund,"aabbccdd-1234-4321-a123-abcde1234803",proofs).result.value()=="denied");
    assert(finance.approve_refund(refund,"aabbccdd-1234-4321-a123-abcde1234804",second).result.value()=="approved");
    assert(finance.execute_refund(refund,"aabbccdd-1234-4321-a123-abcde1234805",proofs).result.value()=="settled");
    assert(finance.report(proofs)->net==900&&finance.report(proofs)->refunded==100);
    const std::string export_id="aabbccdd-1234-4321-a123-abcde1234806";
    assert(finance.request_export(export_id,"aabbccdd-1234-4321-a123-abcde1234807",proofs).result.value()=="requested");
    assert(!finance.export_once(export_id,"aabbccdd-1234-4321-a123-abcde1234808",proofs).result);
    assert(finance.approve_export(export_id,"aabbccdd-1234-4321-a123-abcde1234809",second).result.value()=="approved");
    auto roster=finance.export_once(export_id,"aabbccdd-1234-4321-a123-abcde1234810",proofs);assert(roster.result&&roster.result->size()==1);
    assert(!finance.export_once(export_id,"aabbccdd-1234-4321-a123-abcde1234811",proofs).result);
    const auto safety_proof=file(argv[19]);lfc::api::SafetyDesk safety(client,scope);
    const std::string incident="aabbccdd-1234-4321-a123-abcde1234901";
    assert(safety.report(incident,"urgent","Synthetic safety report","Fixture only",staff)=="reported");
    bool denied_safety=false;try{safety.read(incident,staff);}catch(const std::exception&){denied_safety=true;}assert(denied_safety);
    assert(safety.queue(10,safety_proof).at(0).id==incident);
    assert(safety.read(incident,safety_proof).title=="Synthetic safety report");
    assert(safety.transition(incident,0,"triaged",safety_proof)=="triaged");
    assert(safety.transition(incident,1,"resolved",safety_proof)=="escalation-required");
    assert(safety.transition(incident,1,"escalated",safety_proof)=="escalated");
    assert(safety.transition(incident,2,"resolved",safety_proof)=="resolved");
    assert(safety.queue(10,safety_proof).empty());
    const std::string announcement="aabbccdd-1234-4321-a123-abcde1234902";
    auto publish_notice=action("logistics:announcement-publish");
    DropNotice drop_notice(logistics);lfc::api::WorkboardWorkspace notice_workspace(client,drop_notice,context);
    notice_workspace.load("logistics:dashboard",staff,tc);
    bool notice_denied=false;
    try{notice_workspace.prepare(publish_notice,{announcement," ","No external delivery"},task_now);}catch(const std::exception&){notice_denied=true;}assert(notice_denied);
    auto no_manage=context;no_manage.hints.erase("staff.shift.manage");lfc::api::WorkboardWorkspace no_notice(client,logistics,no_manage);
    no_notice.load("logistics:dashboard",staff,tc);notice_denied=false;
    try{no_notice.prepare(publish_notice,{announcement,"Synthetic internal notice","No external delivery"},task_now);}catch(const std::exception&){notice_denied=true;}assert(notice_denied);
    auto post_notice=notice_workspace.prepare(publish_notice,{announcement,"Synthetic internal notice","No external delivery"},task_now);
    assert(notice_workspace.review(publish_notice,post_notice,task_now).find("No external delivery")!=std::string::npos);
    notice_denied=false;try{notice_workspace.execute(publish_notice,post_notice,staff,tc);}catch(const std::exception&){notice_denied=true;}assert(notice_denied);
    assert(!notice_workspace.fresh(publish_notice.command,task_now)&&ops.dashboard(staff).announcements.size()==1);
    notice_workspace.load("logistics:dashboard",staff,tc);
    auto same_notice=notice_workspace.prepare(publish_notice,{announcement,"Synthetic internal notice","No external delivery"},task_now);
    notice_denied=false;try{notice_workspace.prepare(publish_notice,{announcement,"Conflicting title","No external delivery"},task_now);}catch(const std::exception&){notice_denied=true;}assert(notice_denied);
    assert(notice_workspace.execute(publish_notice,same_notice,staff,tc).find("already contains")!=std::string::npos);
    assert(ops.dashboard(staff).announcements.size()==1&&ops.dashboard(staff).announcements.at(0).title=="Synthetic internal notice");
    workboard.load("logistics:dashboard",staff,tc);
    auto retract=action("logistics:announcement-retract");
    assert(workboard.choices(retract.command,0,task_now).at(0).value==announcement);
    auto removal=workboard.prepare(retract,{announcement},task_now);
    assert(workboard.review(retract,removal,task_now).find("Synthetic internal notice")!=std::string::npos);
    assert(workboard.execute(retract,removal,staff,tc).find("withdrawal")!=std::string::npos);assert(ops.dashboard(staff).announcements.empty());
    lfc::api::WorkspaceActions controls(client,logistics,scope);
    const auto& registry=lfc::api::actions();
    for(const auto& action:registry){
        assert(!lfc::api::workspace_category(action.command).empty());
        if(action.command=="shift-apply")assert(lfc::api::workspace_category(action.command)=="Shifts");
        if(action.command=="desk:checkin")assert(lfc::api::workspace_category(action.command)=="Registration desk");
        if(action.command=="finance")assert(lfc::api::workspace_category(action.command)=="Finance and privacy");
        if(action.command=="directory"){assert(lfc::api::allowed(action,context));assert(controls.invoke(action,lfc::api::parse_fields(action,{}),proofs).as<lfc::api::Object>().at("items").as<lfc::api::Array>().size()==3);}
        if(action.command=="logistics:dashboard"){assert(!lfc::api::present(controls.invoke(action,{},proofs)).empty());}
        if(action.command=="incident-queue"){assert(!lfc::api::allowed(action,context));auto safety_context=lfc::api::fetch_session(transport,scope,safety_proof,1800000000);assert(lfc::api::allowed(action,safety_context));assert(controls.invoke(action,lfc::api::parse_fields(action,{"10"}),{safety_proof,{}}).as<lfc::api::Object>().at("incidents").as<lfc::api::Array>().empty());}
        if(action.command=="privacy-queue"){assert(controls.invoke(action,lfc::api::parse_fields(action,{"aabbccdd-1234-4321-a123-abcde1234999"}),proofs).as<lfc::api::Object>().at("delivery").as<std::string>()=="responded");}
    }
    auto raw=lfc::api::encode_json(lfc::api::Json{lfc::api::Object{{"example",lfc::api::Json{std::string("quote \" slash \\ line\n")}}}});
    assert(lfc::api::parse_json(raw).as<lfc::api::Object>().at("example").as<std::string>()=="quote \" slash \\ line\n");
}
