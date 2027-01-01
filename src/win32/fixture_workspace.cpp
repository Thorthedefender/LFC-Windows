#include "fixture_workspace.hpp"
#include "../account/workspace_exit.hpp"
#include "secure_transport.hpp"
#include "bench_transport.hpp"
#include <limits>
#include <shlobj.h>
#include "badge_printer.hpp"
#include "desk_vault.hpp"
#include "../api/desk_workspace.hpp"
#include "../api/program_workspace.hpp"
#include "fixture_contract.hpp"
#include "fixture_update_config.hpp"
#include "update_bench.hpp"
#include "update_cng.hpp"
#include "update_win_store.hpp"
#include "../api/session_controller.hpp"
#include "../hardware/badge.hpp"
#include <objbase.h>
#include <fstream>
#include <sstream>
#include <chrono>
#include <algorithm>
#include <memory>
#include <future>

namespace lfc::desktop {
using namespace api;
namespace {
std::string read_config(const std::filesystem::path& path){
    if(!std::filesystem::is_regular_file(path)||std::filesystem::file_size(path)>8192)throw std::invalid_argument("Invalid fixture configuration");
    std::ifstream in(path,std::ios::binary);std::ostringstream text;text<<in.rdbuf();return text.str();
}
std::wstring widen(std::string_view s){
    if(s.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(n<1)throw std::invalid_argument("Invalid text");
    std::wstring out(static_cast<std::size_t>(n),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n))throw std::invalid_argument("Invalid text");
    return out;
}
std::string narrow(std::wstring_view s){
    if(s.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);
    if(n<1)throw std::invalid_argument("Invalid text");
    std::string out(static_cast<std::size_t>(n),'\0');
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n,nullptr,nullptr))throw std::invalid_argument("Invalid text");
    return out;
}
std::string get(HWND e){
    int n=GetWindowTextLengthW(e);if(n<0||n>4096)throw std::invalid_argument("Invalid input length");
    std::wstring s(static_cast<std::size_t>(n+1),L'\0');GetWindowTextW(e,s.data(),n+1);s.resize(static_cast<std::size_t>(n));
    auto out=narrow(s);if(!s.empty())SecureZeroMemory(s.data(),s.size()*sizeof(wchar_t));return out;
}
void wipe(std::string& s){if(!s.empty())SecureZeroMemory(s.data(),s.size());s.clear();}
std::string uuid(){
    GUID id{};if(FAILED(CoCreateGuid(&id)))throw std::runtime_error("Identifier unavailable");
    wchar_t text[40]{};if(StringFromGUID2(id,text,40)!=39)throw std::runtime_error("Identifier unavailable");
    std::string out=narrow(std::wstring_view(text+1,36));for(char& c:out)if(c>='A'&&c<='F')c=static_cast<char>(c-'A'+'a');return out;
}
HWND child(HWND parent,const wchar_t* kind,const wchar_t* text,DWORD style,unsigned id=0,DWORD ex=0){
    return CreateWindowExW(ex,kind,text,WS_CHILD|WS_VISIBLE|style,0,0,0,0,parent,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
}
std::unique_ptr<api::Transport> transport(const FixtureConfig& cfg,std::string role,const std::string& origin){
    if(cfg.account_session)return std::make_unique<account::Transport>(cfg.account_session,std::move(role));
    if(cfg.bench_session)return std::make_unique<BenchTransport>(cfg.bench_session,std::move(role));
    return std::make_unique<WinHttpTransport>(origin);
}
struct State {
    Application& app;FixtureConfig cfg;
    std::unique_ptr<api::Transport> console_transport,logistics_transport;
    ConsoleClient console;WorkspaceActions ui;SessionController session;
    std::unique_ptr<api::Transport> offline_transport;
    std::unique_ptr<offline::Gateway> gateway;
    std::unique_ptr<offline::DpapiCrypto> crypto;
    std::unique_ptr<offline::FileStorage> storage;
    std::unique_ptr<offline::VenueQueue> queue;
    std::string device_id,staff,reg;
    std::unique_ptr<offline::DpapiCrypto> desk_crypto;
    std::unique_ptr<offline::DeviceStorage> desk_storage;
    std::unique_ptr<ReplacementJournal> desk_journal;
    std::unique_ptr<DeskWorkspace> desk;
    std::unique_ptr<ProgramWorkspace> program;
    std::array<HWND,6> program_picks{};
    std::array<std::vector<ProgramChoice>,6> program_options{};
    bool program_visible=false,receipt_allowed=false;
    std::int64_t receipt_until=0;
    std::optional<BadgePrintCredential> print;
    std::string print_label;
    std::int64_t print_until=0;
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
    std::int64_t base_elapsed_ms=0;
    HWND title{},staff_label{},reg_label{},staff_edit{},reg_edit{},sign_in{},sign_out{},category{},selector{},run{},newid{},output{},print_button{},badge_label{},badge_name{},offline_button{},update_button{},stage_button{},badge_select{},refresh_targets{};
    std::array<HWND,6> labels{},fields{};
    std::vector<std::size_t> visible;
    std::vector<std::string> categories;
    std::future<std::string> pending;
    WorkspaceExit workspace_exit;int exit_code=0;
    bool busy=false,close_pending=false,active=true,offline_only=false,update_read=false,signing_in=false;
    explicit State(Application& a,FixtureConfig f):app(a),cfg(std::move(f)),console_transport(transport(cfg,"console",cfg.console_origin)),logistics_transport(transport(cfg,"logistics",cfg.logistics_origin)),console(*console_transport,fixture_console_contract),ui(console,*logistics_transport,cfg.scope),session(*console_transport,app.workspace()){base_elapsed_ms=std::max<std::int64_t>(0,std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()-cfg.created_ms);}
    bool bench_active()const{return cfg.account_session?cfg.account_session->active():!cfg.bench_session||cfg.bench_session->active(bench::wall_seconds(),bench::monotonic_millis());}
    std::int64_t now()const{if(cfg.account_session){try{return cfg.account_session->fixture_clock();}catch(...){return 4102444800LL;}}if(cfg.bench_session){try{return cfg.bench_session->fixture_clock(bench::wall_seconds(),bench::monotonic_millis());}catch(...){return 4102444800LL;}}return cfg.epoch+(base_elapsed_ms+std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count())/1000;}
    ~State(){if(pending.valid())pending.wait();clear();if(cfg.account_session)cfg.account_session->logout();}
    void clear_print(){if(print){wipe(print->credential);print.reset();}wipe(print_label);print_until=0;}
    void clear(){
        session.clear();wipe(staff);wipe(reg);clear_print();receipt_until=0;receipt_allowed=false;
        desk.reset();program.reset();program_visible=false;for(auto& options:program_options)options.clear();desk_journal.reset();desk_storage.reset();desk_crypto.reset();
        queue.reset();storage.reset();crypto.reset();gateway.reset();offline_transport.reset();device_id.clear();offline_only=false;
    }
};
void result(State& s,std::string_view text){s.receipt_until=0;auto value=widen(text);SetWindowTextW(s.output,value.c_str());if(!value.empty())SecureZeroMemory(value.data(),value.size()*sizeof(wchar_t));}
void clear_fields(State& s){s.receipt_until=0;s.receipt_allowed=false;for(HWND field:s.fields)if(field)SetWindowTextW(field,L"");SetWindowTextW(s.output,L"");}
bool offline_ready(State& s){return s.session.context()&&!s.cfg.offline_origin.empty()&&!s.reg.empty()&&s.session.context()->hints.contains("reg.badge.checkin");}
std::string active_category(State& s){
    auto row=SendMessageW(s.category,CB_GETCURSEL,0,0);if(row<0||static_cast<std::size_t>(row)>=s.categories.size())return {};
    return s.categories[static_cast<std::size_t>(row)];
}
void list_categories(State& s){
    s.categories.clear();SendMessageW(s.category,CB_RESETCONTENT,0,0);
    if(s.offline_only)s.categories.push_back("Offline device");
    else if(s.session.context()){
        s.categories.push_back("All operations");
        for(std::string_view group:{"Registration desk","Shifts","Workboard and inventory","Program and rooms","Vendor applications","Personnel and event","Finance and privacy","Safety"}){
            bool eligible=std::any_of(actions().begin(),actions().end(),[&](const auto& a){return workspace_category(a.command)==group&&(!(AttendanceWorkspace::selection_command(a.command)||DepartmentWorkspace::command(a.command)||RoleWorkspace::command(a.command))||s.cfg.account_session)&&allowed(a,*s.session.context())&&(!a.reg||!s.reg.empty());});
            if(eligible)s.categories.emplace_back(group);
        }
        if(offline_ready(s))s.categories.push_back("Offline device");
    }else s.categories.push_back("Sign in to view workspaces");
    for(auto& group:s.categories)SendMessageW(s.category,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(widen(group).c_str()));
    SendMessageW(s.category,CB_SETCURSEL,0,0);
    EnableWindow(s.category,!s.busy&&s.session.context()&&s.categories.size()>1);
}
void list(State& s){
    SendMessageW(s.selector,CB_RESETCONTENT,0,0);s.visible.clear();
    if(s.offline_only){
        SendMessageW(s.selector,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Recover previous encrypted test cache"));
        s.visible.push_back(actions().size()+1);
        SendMessageW(s.selector,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Queue offline scan (pending only)"));
        s.visible.push_back(actions().size()+2);
        SendMessageW(s.selector,CB_SETCURSEL,0,0);return;
    }
    if(!s.session.context())return;
    auto group=active_category(s);
    for(std::size_t i=0;i<actions().size();++i){const auto& a=actions()[i];if((group=="All operations"||workspace_category(a.command)==group)&&(!(AttendanceWorkspace::selection_command(a.command)||DepartmentWorkspace::command(a.command)||RoleWorkspace::command(a.command))||s.cfg.account_session)&&allowed(a,*s.session.context())&&(!a.reg||!s.reg.empty())){
        SendMessageW(s.selector,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(widen(a.label).c_str()));s.visible.push_back(i);}}
    if((group=="All operations"||group=="Offline device")&&offline_ready(s)){
        std::size_t offset=0;for(const auto* n:{L"Offline enroll and lease",L"Offline load existing cache",L"Offline queue scan",L"Offline reconcile",L"Offline revoke"}){
            SendMessageW(s.selector,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(n));s.visible.push_back(actions().size()+offset++);
        }
    }
    if(!s.visible.empty())SendMessageW(s.selector,CB_SETCURSEL,0,0);
}
std::optional<std::size_t> selected(State& s){auto index=SendMessageW(s.selector,CB_GETCURSEL,0,0);if(index==CB_ERR||static_cast<std::size_t>(index)>=s.visible.size())return std::nullopt;return s.visible[static_cast<std::size_t>(index)];}
std::string command(State& s){auto choice=selected(s);return choice&&*choice<actions().size()?actions()[*choice].command:std::string{};}
void configure_desk_controls(State& s){
    auto cmd=command(s);const bool lookup=cmd=="desk:lookup",replace=cmd=="desk:reissue";
    ShowWindow(s.badge_select,replace?SW_SHOW:SW_HIDE);
    if(replace){
        SendMessageW(s.badge_select,CB_RESETCONTENT,0,0);
        if(s.desk&&s.desk->current()&&!s.desk->pending()){
            for(const auto& b:s.desk->current()->badges){
                auto label=widen(b.id+" / revision "+std::to_string(b.revision)+(b.checked_in?" / admitted":" / not admitted"));
                SendMessageW(s.badge_select,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            }
            SendMessageW(s.badge_select,CB_SETCURSEL,0,0);
        }
        bool retry=s.desk&&s.desk->pending().has_value();
        SetWindowTextW(s.run,retry?L"Retry exact replacement":L"Review replacement");
        EnableWindow(s.badge_select,!s.busy&&!retry&&s.desk&&s.desk->can_prepare(s.now()));
        EnableWindow(s.run,!s.busy&&s.desk&&(retry?s.desk->can_retry(s.now()):s.desk->can_prepare(s.now())&&s.desk->current()&&!s.desk->current()->badges.empty()));
        EnableWindow(s.newid,FALSE);
    }else if(lookup){
        SetWindowTextW(s.run,L"Look up registration");EnableWindow(s.run,!s.busy&&s.desk&&s.desk->can_lookup(s.now()));
        EnableWindow(s.newid,FALSE);
    }else SetWindowTextW(s.run,L"Run test operation");
    EnableWindow(s.print_button,!s.busy&&s.active&&s.print.has_value()&&s.now()<s.print_until);
    SetWindowTextW(s.badge_name,s.print?widen(s.print_label).c_str():L"");
}
std::string selected_program_value(State& s,std::size_t i){
    auto row=SendMessageW(s.program_picks.at(i),CB_GETCURSEL,0,0);const auto& options=s.program_options.at(i);
    if(row==CB_ERR||static_cast<std::size_t>(row)>=options.size())throw std::runtime_error("Select current owning target");
    return options[static_cast<std::size_t>(row)].value;
}
void program_revision(State& s){
    if(!s.program||!ProgramWorkspace::revision_field(command(s),1))return;
    try{SetWindowTextW(s.fields[1],widen(s.program->revision(command(s),selected_program_value(s,0),s.now())).c_str());}
    catch(...){SetWindowTextW(s.fields[1],L"");}
}
void configure_program_controls(State& s){
    auto cmd=command(s);bool selecting=ProgramWorkspace::selection_command(cmd),reading=ProgramWorkspace::read_command(cmd);
    const bool fresh=s.program&&(selecting||reading)&&s.program->fresh(cmd,s.now());
    s.program_visible=fresh;bool ready=fresh;
    for(std::size_t i=0;i<s.program_picks.size();++i){
        auto& options=s.program_options[i];options.clear();auto box=s.program_picks[i];if(!box)continue;
        SendMessageW(box,CB_RESETCONTENT,0,0);
        const bool pick=selecting&&ProgramWorkspace::pick_field(cmd,i);
        ShowWindow(box,pick?SW_SHOW:SW_HIDE);
        if(!pick)continue;
        ShowWindow(s.fields[i],SW_HIDE);
        if(fresh){
            if((DepartmentWorkspace::selection_command(cmd)||RoleWorkspace::member_command(cmd))&&i==1){try{options=s.program->choices(cmd,i,s.now(),selected_program_value(s,0));}catch(...){}}
            else if(cmd=="hr-attendance-transition"&&i==3){try{options=s.program->choices(cmd,i,s.now(),selected_program_value(s,1));}catch(...){}}
            else if(cmd=="logistics:task-advance"&&i==2){try{options=s.program->choices(cmd,i,s.now(),selected_program_value(s,0));}catch(...){}}
            else options=s.program->choices(cmd,i,s.now());
        }
        bool inserted=true;
        for(std::size_t index=0;index<options.size();++index){auto& option=options[index];auto label=widen((HrWorkspace::selection_command(cmd)||IdentityWorkspace::selection_command(cmd)||AttendanceWorkspace::selection_command(cmd)||DepartmentWorkspace::selection_command(cmd)||RoleWorkspace::selection_command(cmd))?option.label:option.label+" ["+option.value+"]");auto actual=SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            if((DepartmentWorkspace::selection_command(cmd)||RoleWorkspace::selection_command(cmd))&&actual!=static_cast<LRESULT>(index)){inserted=false;break;}}
        if(!inserted){SendMessageW(box,CB_RESETCONTENT,0,0);options.clear();}
        if(!options.empty())SendMessageW(box,CB_SETCURSEL,0,0);
        else ready=false;
        EnableWindow(box,!s.busy&&!options.empty());
    }
    if(s.refresh_targets){ShowWindow(s.refresh_targets,selecting?SW_SHOW:SW_HIDE);EnableWindow(s.refresh_targets,selecting&&!s.busy&&s.program!=nullptr);}
    if(selecting){
        if(cmd=="hr-attendance-transition"||cmd=="hr-department-confirm"||cmd=="hr-role-request"){ShowWindow(s.fields[2],SW_HIDE);ShowWindow(s.labels[2],SW_HIDE);SetWindowTextW(s.fields[2],L"");}
        if(cmd=="hr-role-approve"||cmd=="hr-role-commit"){ShowWindow(s.fields[1],SW_HIDE);ShowWindow(s.labels[1],SW_HIDE);SetWindowTextW(s.fields[1],L"");}
        if(ProgramWorkspace::revision_field(cmd,1)){SendMessageW(s.fields[1],EM_SETREADONLY,TRUE,0);program_revision(s);if(HrWorkspace::selection_command(cmd)||IdentityWorkspace::selection_command(cmd)){ShowWindow(s.fields[1],SW_HIDE);ShowWindow(s.labels[1],SW_HIDE);}}
        SetWindowTextW(s.run,cmd=="hr-attendance-roster"?L"Read selected shift roster":cmd=="hr-department-preview"?L"Read exact department preview":cmd=="hr-department-confirm"?L"Confirm exact department":L"Review exact target");EnableWindow(s.run,!s.busy&&ready);
        if(!fresh)EnableWindow(s.newid,FALSE);
        if(cmd!="panel-schedule"&&cmd!="logistics:announcement-publish")EnableWindow(s.newid,FALSE);
    }else if(reading){SetWindowTextW(s.run,L"Refresh owning view");EnableWindow(s.newid,FALSE);}
}
void initialize_desk(State& s){
    if(!s.session.context())return;
    if(s.cfg.account_session&&s.cfg.account_session->profile().paired_available()){
        try{
            const auto& p=s.cfg.account_session->profile();
            s.desk_crypto=std::make_unique<offline::DpapiCrypto>();s.desk_storage=desk_vault(s.cfg.scope,p.device);
            s.desk_journal=std::make_unique<ReplacementJournal>(*s.desk_crypto,*s.desk_storage,s.cfg.scope,s.session.context()->actor,p.device,p.trust_fingerprint);
        }catch(...){s.desk_journal.reset();s.desk_storage.reset();s.desk_crypto.reset();}
    }else if(s.cfg.bench_session){
        try{
            const auto& p=s.cfg.bench_session->profile();
            s.desk_crypto=std::make_unique<offline::DpapiCrypto>();s.desk_storage=desk_vault(s.cfg.scope,p.device);
            s.desk_journal=std::make_unique<ReplacementJournal>(*s.desk_crypto,*s.desk_storage,s.cfg.scope,s.session.context()->actor,p.device,p.fingerprint);
        }catch(...){s.desk_journal.reset();s.desk_storage.reset();s.desk_crypto.reset();}
    }
    s.desk=std::make_unique<DeskWorkspace>(s.console,*s.session.context(),s.desk_journal.get());
    s.program=std::make_unique<ProgramWorkspace>(s.console,*s.session.context(),s.logistics_transport.get());
}
std::string fixed_device(const State& s){if(s.cfg.account_session)return s.cfg.account_session->profile().device;if(s.cfg.bench_session)return s.cfg.bench_session->profile().device;return {};}
void show_fields(State& s){
    clear_fields(s);auto choice=selected(s);auto cmd=command(s);std::vector<InputField> spec;
    if(choice&&*choice<actions().size())spec=actions()[*choice].fields;
    else if(choice){
        switch(*choice-actions().size()){
        case 0:spec={{"device_id",InputKind::text}};break;
        case 1:spec=s.offline_only?std::vector<InputField>{{"actor_id",InputKind::text},{"device_id",InputKind::text}}:std::vector<InputField>{{"device_id",InputKind::text}};break;
        case 2:spec={{"credential",InputKind::secret},{"operation_id",InputKind::text}};break;
        default:break;
        }
    }
    if(cmd=="desk:lookup")spec={{"Registration reference",InputKind::text}};
    else if(cmd=="desk:reissue")spec.clear();
    else if(s.desk)s.desk->clear_lookup();
    if(s.program&&!AttendanceWorkspace::selection_command(cmd))s.program->clear_attendance();
    if(s.program&&!RoleWorkspace::command(cmd))s.program->clear_roles();
    if(s.program&&!DepartmentWorkspace::command(cmd))s.program->clear_departments();
    if(s.program&&!ProgramWorkspace::read_command(cmd)&&!ProgramWorkspace::selection_command(cmd))s.program->clear();
    for(std::size_t i=0;i<s.fields.size();++i){
        bool show=i<spec.size();ShowWindow(s.fields[i],show?SW_SHOW:SW_HIDE);ShowWindow(s.labels[i],show?SW_SHOW:SW_HIDE);
        SendMessageW(s.fields[i],EM_SETREADONLY,FALSE,0);
        if(show){SetWindowTextW(s.labels[i],widen(cmd=="hr-invite-request"&&i==3?"Valid duration (minutes)":cmd=="hr-invite-request"&&i==0?"Exact issuer subject UUID":spec[i].name).c_str());SendMessageW(s.fields[i],EM_SETPASSWORDCHAR,spec[i].kind==InputKind::secret?L'●':0,0);
            if(!fixed_device(s).empty()&&spec[i].name=="device_id"){SetWindowTextW(s.fields[i],widen(fixed_device(s)).c_str());SendMessageW(s.fields[i],EM_SETREADONLY,TRUE,0);}}
    }
    EnableWindow(s.run,choice.has_value());EnableWindow(s.newid,choice.has_value());configure_desk_controls(s);configure_program_controls(s);
    if(cmd=="desk:reissue"&&s.desk){
        if(s.desk->pending())result(s,s.desk->pending_reference());
        else if(!s.desk->journal_ready())result(s,"Replacement disabled: protected journal unavailable. Read-only lookup remains available.");
        else if(s.desk->current())result(s,describe_attendee(*s.desk->current())+"\r\nChoose a badge, then review the replacement.");
        else result(s,"Look up the exact attendee registration reference before selecting a badge.");
    }else if(cmd=="desk:lookup"&&s.desk&&s.desk->pending())result(s,s.desk->pending_reference());
    else if(ProgramWorkspace::selection_command(cmd)){
        if(s.program&&s.program->fresh(cmd,s.now())&&cmd=="logistics:announcement-publish")result(s,"Fill a blank stable notice ID, enter internal test title and text, then review exact publication. If uncertain keep the same ID and content before refreshing.");
        else if(s.program&&s.program->fresh(cmd,s.now()))result(s,"Choose current owning targets from the populated lists. Review before submitting.");
        else result(s,"Refresh eligible targets to load the owning view. Selection expires after 30 seconds.");
    }
}
void signout(State& s){
    s.clear();SetWindowTextW(s.staff_edit,L"");SetWindowTextW(s.reg_edit,L"");SetWindowTextW(s.badge_name,L"");list_categories(s);list(s);show_fields(s);
    result(s,"Signed out. No local protected result retained.");
}
void enable_controls(State& s,bool enabled);
void sign_in(State& s){
    if(s.busy)return;
    s.clear();try{
        if(s.cfg.account_session){if(!s.cfg.account_session->active())throw std::runtime_error("Account expired");s.staff=account::bound_proof;if(s.cfg.account_session->profile().paired_available())s.reg=account::bound_proof;}else{s.staff=get(s.staff_edit);s.reg=get(s.reg_edit);}SetWindowTextW(s.staff_edit,L"");SetWindowTextW(s.reg_edit,L"");
        s.busy=true;s.signing_in=true;enable_controls(s,false);result(s,"Verifying staff identity and event permissions…");
        s.pending=std::async(std::launch::async,[&s]{
            if(!s.session.refresh(s.cfg.scope,s.staff,s.now()))return std::string("Staff MFA/session denied. Check profile, provider and scope.");
            initialize_desk(s);
            return std::string("Verified synthetic staff session: ")+s.session.context()->event_label+" / "+s.session.context()->role;
        });
    }catch(...){s.busy=false;s.signing_in=false;signout(s);enable_controls(s,true);result(s,"Verified fixture staff session unavailable.");}
}
void bind_offline(State& s,std::string device,std::string actor){
    if((!fixed_device(s).empty()&&device!=fixed_device(s))||!offline::identifier(device)||!offline::identifier(actor)||s.cfg.cache_root.empty())throw std::invalid_argument("Invalid offline device");
    std::filesystem::create_directories(s.cfg.cache_root);
    s.queue.reset();s.storage.reset();s.gateway.reset();s.offline_transport=transport(s.cfg,"offline",s.cfg.offline_origin);
    offline::Device scope{s.cfg.scope,actor,device};
    s.gateway=std::make_unique<offline::Gateway>(*s.offline_transport,scope);s.crypto=std::make_unique<offline::DpapiCrypto>();
    auto file=s.cfg.cache_root/widen(device+".lfc");
    s.storage=std::make_unique<offline::FileStorage>(file);s.queue=std::make_unique<offline::VenueQueue>(scope,*s.crypto,*s.storage);s.device_id=device;
}
std::string run_offline(State& s,std::size_t operation,std::vector<std::string>& values){
    DeskProof proofs{s.staff,s.reg};
    if(operation==0||operation==1){
        if(s.offline_only){
            if(operation!=1)throw std::runtime_error("Online authorization required");
            bind_offline(s,values.at(1),values.at(0));
        }else{
            if(!s.session.context())throw std::runtime_error("Online authorization required");
            bind_offline(s,values.at(0),s.session.context()->actor);
        }
        if(operation==0){
            if(s.storage->exists())throw std::runtime_error("Recover existing cache instead");
            if(s.gateway->enroll(proofs)!="enrolled")throw std::runtime_error("Enrollment denied");
            auto data=s.gateway->lease(300,proofs);s.queue->create(data,s.now());
            return "Verified five-minute fixture offline cache created. Actor: "+s.session.context()->actor+"; device: "+s.device_id+". Record these synthetic IDs for isolated offline recovery. Scans remain pending.";
        }
        s.queue->load();return "Encrypted cache recovered. Pending: "+std::to_string(s.queue->pending());
    }
    if(!s.queue||!s.gateway)throw std::runtime_error("Load or create cache first");
    if(operation==2){
        auto op=s.queue->scan(values.at(0),values.at(1),s.now());
        return op?("Local receipt: "+op->status+"; "+op->id):"No current eligible cached match. No admission confirmed.";
    }
    if(operation>=3&&s.offline_only)throw std::runtime_error("Fresh online authorization required");
    if(operation==3)return "Authoritative reconciliation complete; still pending: "+std::to_string(s.queue->sync(*s.gateway,proofs));
    if(operation==4){
        if(s.gateway->revoke(proofs)!="revoked")throw std::runtime_error("Revocation denied");
        s.queue->mark_revoked();return "Device revoked by owning provider; cache invalidated. Pending receipts retained for review.";
    }
    throw std::invalid_argument("Invalid offline action");
}
void enable_controls(State& s,bool enabled){
    for(HWND control:{s.staff_edit,s.reg_edit,s.sign_in,s.sign_out,s.category,s.selector,s.run,s.newid,s.badge_name,s.print_button,s.offline_button,s.update_button,s.stage_button,s.badge_select,s.refresh_targets})EnableWindow(control,enabled);
    for(HWND control:s.fields)EnableWindow(control,enabled);
    for(HWND control:s.program_picks)EnableWindow(control,enabled);
    if(s.cfg.account_session){for(HWND control:{s.staff_edit,s.reg_edit,s.sign_in,s.offline_button,s.update_button,s.stage_button})EnableWindow(control,FALSE);}
    if(enabled){EnableWindow(s.category,s.session.context()&&s.categories.size()>1);EnableWindow(s.run,selected(s).has_value());EnableWindow(s.newid,selected(s).has_value());configure_desk_controls(s);configure_program_controls(s);}
}
void end_account(HWND window,State& s,bool return_to_signin=false){
    if(return_to_signin)s.workspace_exit.request_signout();else s.workspace_exit.request_close();
    signout(s);s.busy=true;s.close_pending=true;enable_controls(s,false);
    result(s,"Signing out of the account and clearing protected access…");
    try{s.pending=std::async(std::launch::async,[session=s.cfg.account_session]{return session->logout()?std::string("Signed out"):std::string("Local access cleared; server expiry remains bounded");});}
    catch(...){s.exit_code=s.workspace_exit.complete(s.cfg.account_session->logout());DestroyWindow(window);}
}
void refresh_program_targets(State& s){
    if(s.busy||!s.program||!s.session.current(s.now())||!s.bench_active()||!ProgramWorkspace::selection_command(command(s)))return;
    const auto selected=command(s);
    const std::string read=RoleWorkspace::selection_command(selected)?"hr-role-roster":DepartmentWorkspace::selection_command(selected)?"hr-department-roster":AttendanceWorkspace::selection_command(selected)?"attendance-shifts":IdentityWorkspace::selection_command(selected)?"hr-identity-roster":HrWorkspace::selection_command(selected)?"hr-roster":ShiftWorkspace::selection_command(selected)?"shifts":WorkboardWorkspace::selection_command(selected)?"logistics:dashboard":selected.starts_with("panel-")?"program-admin":"vendor-admin";
    try{
        s.busy=true;enable_controls(s,false);result(s,"Refreshing exact eligible targets from owning Staff…");
        s.pending=std::async(std::launch::async,[&s,read]()->std::string{
            try{return s.program->load(read,s.staff,[&s]{return s.now();})+"\r\nChoose the exact target and review before submitting.";}
            catch(...){s.program->clear();return "Owning projection unavailable. No authorized targets retained.";}
        });
    }catch(...){s.busy=false;enable_controls(s,true);result(s,"Owning projection unavailable.");}
}
void run(State& s){
    if(s.busy)return;
    if(!s.bench_active()){signout(s);result(s,"Test connection expired. Reconnect with a fresh account code or signed profile.");return;}
    if(!s.offline_only&&!s.session.current(s.now())){signout(s);return;}
    auto idx=selected(s);if(!idx)return;
    s.clear_print();EnableWindow(s.print_button,FALSE);
    auto cmd=command(s);
    if(cmd=="desk:lookup"||cmd=="desk:reissue"){
        try{
            if(!s.desk)throw std::runtime_error("Verified desk unavailable");
            std::string attendee,badge,request,operation;
            bool retry=s.desk->pending().has_value();
            if(cmd=="desk:lookup"){
                if(!s.desk->can_lookup(s.now()))throw std::runtime_error("Lookup unavailable");
                attendee=get(s.fields[0]);operation=uuid();
            }else{
                std::wstring message;
                if(retry){if(!s.desk->can_retry(s.now()))throw std::runtime_error("Recovery unavailable");message=widen(s.desk->pending_reference()+"\r\nRetry the same replacement?");}
                else{
                    if(!s.desk->can_prepare(s.now())||!s.desk->current())throw std::runtime_error("Lookup required");
                    auto row=SendMessageW(s.badge_select,CB_GETCURSEL,0,0);const auto& badges=s.desk->current()->badges;
                    if(row==CB_ERR||static_cast<std::size_t>(row)>=badges.size())throw std::runtime_error("Badge selection required");
                    const auto& chosen=badges[static_cast<std::size_t>(row)];badge=chosen.id;request=uuid();operation=uuid();
                    message=widen("Replace the owning Reg badge "+badge+" at observed revision "+std::to_string(chosen.revision)+"? Prior credential will be revoked; admission is not changed.");
                }
                if(MessageBoxW(GetAncestor(s.output,GA_ROOT),message.c_str(),L"Confirm synthetic badge replacement",MB_YESNO|MB_ICONWARNING)!=IDYES)return;
            }
            s.busy=true;enable_controls(s,false);result(s,"Waiting for verified owning provider response…");
            s.pending=std::async(std::launch::async,[&s,cmd,attendee=std::move(attendee),badge=std::move(badge),request=std::move(request),operation=std::move(operation),retry]()->std::string{
                try{
                    DeskProof proofs{s.staff,s.reg};
                    if(cmd=="desk:lookup"){
                        auto row=s.desk->lookup(attendee,operation,proofs,s.now());
                        if(!s.desk->valid(s.now())){s.desk->clear_lookup();return "Staff session expired; no retained result.";}
                        return describe_attendee(row);
                    }
                    if(!retry)s.desk->prepare(badge,request,operation,s.now());
                    auto confirmed=s.desk->submit(proofs,[&s]{return s.now();});
                    s.print=std::move(confirmed.badge);s.print_label=std::move(confirmed.label);s.print_until=confirmed.expires_epoch;
                    return "Owning provider confirmed replacement revision "+std::to_string(s.print->revision)+". Prior credential revoked; admission unchanged. Select printer within the confirmation window.";
                }catch(...){
                    auto pending=s.desk?s.desk->pending_reference():std::string{};
                    return std::string("Owning provider or protected journal unavailable; no success inferred. ")+pending;
                }
            });
        }catch(...){s.busy=false;enable_controls(s,true);result(s,"Lookup or exact replacement unavailable. Verify profile and authorized selection.");}
        return;
    }
    if(ProgramWorkspace::read_command(cmd)||ProgramWorkspace::selection_command(cmd)){
        try{
            if(!s.program||*idx>=actions().size())throw std::runtime_error("Verified operations unavailable");
            const auto& action=actions()[*idx];Object fields;
            const bool reading=ProgramWorkspace::read_command(cmd);
            if(!reading){
                std::vector<std::string> values;for(std::size_t i=0;i<action.fields.size();++i){
                    if(ProgramWorkspace::pick_field(cmd,i))values.push_back(selected_program_value(s,i));
                    else values.push_back(get(s.fields[i]));
                }
                fields=s.program->prepare(action,std::move(values),s.now());
                auto message=widen(s.program->review(action,fields,s.now()));
                if(cmd!="hr-attendance-roster"&&cmd!="hr-department-preview"&&!RoleWorkspace::read_review(cmd)&&MessageBoxW(GetAncestor(s.output,GA_ROOT),message.c_str(),L"Review synthetic operation",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
                if(!s.bench_active()||!s.program->fresh(cmd,s.now()))throw std::runtime_error("Reviewed snapshot expired");
            }
            s.receipt_allowed=cmd=="hr-invite-issue";s.busy=true;enable_controls(s,false);result(s,"Waiting for owning Staff provider…");
            s.pending=std::async(std::launch::async,[&s,idx=*idx,fields=std::move(fields),reading]()->std::string{
                try{
                    const auto& selected=actions()[idx];auto clock=[&s]{return s.now();};
                    if(reading)return s.program->load(selected.command,s.staff,clock);
                    auto out=s.program->execute(s.ui,selected,fields,{s.staff,s.reg},clock);
                    return (selected.command=="hr-attendance-roster"||selected.command=="hr-department-preview"||RoleWorkspace::read_review(selected.command))?out:out+"\r\nRefresh the owning view before another operation.";
                }catch(...){s.program->clear();return "Owning Staff provider denied, expired or unavailable. No success inferred. Refresh the current owning state before retrying.";}
            });
        }catch(...){s.busy=false;enable_controls(s,true);result(s,"Current authorized selection unavailable. Refresh the owning projection and review again.");}
        return;
    }
    std::vector<std::string> values;
    try{
        std::size_t count=*idx<actions().size()?actions()[*idx].fields.size():(*idx-actions().size()==1&&s.offline_only?2:*idx-actions().size()<2?1:*idx-actions().size()==2?2:0);
        for(std::size_t i=0;i<count;++i){values.push_back(get(s.fields[i]));if(SendMessageW(s.fields[i],EM_GETPASSWORDCHAR,0,0))SetWindowTextW(s.fields[i],L"");}
        if(*idx<actions().size()&&!allowed(actions()[*idx],*s.session.context()))throw std::runtime_error("Role denied");
        s.busy=true;enable_controls(s,false);result(s,"Waiting for verified owning provider response…");
        s.pending=std::async(std::launch::async,[&s,idx=*idx,values=std::move(values)]() mutable -> std::string {
            struct Wipe {std::vector<std::string>& values;~Wipe(){for(auto& value:values)wipe(value);}} cleanup{values};
            try{
                if(idx>=actions().size())return run_offline(s,idx-actions().size(),values);
                const auto& a=actions()[idx];auto fields=parse_fields(a,values);DeskProof proofs{s.staff,s.reg};
                return present(s.ui.invoke(a,fields,proofs));
            }catch(...){
                if(idx<actions().size()&&actions()[idx].command=="desk:refund-request")
                    return "No owning refund state confirmed. Retain the exact request reference, payment reference, submitted amount and operation ID; do not create a replacement request blindly.";
                return "Owning provider denied or unavailable. No success inferred; check scope and preserve operation ID for reconciliation.";
            }
        });
    }catch(...){for(auto& value:values)wipe(value);s.busy=false;enable_controls(s,true);result(s,"Invalid or unavailable fixture operation.");}
}
void layout(HWND w,State& s){
    RECT r{};GetClientRect(w,&r);UINT dpi=GetDpiForWindow(w);if(dpi==0)dpi=96;
    auto px=[&](int n){return MulDiv(n,static_cast<int>(dpi),96);};
    int margin=px(12),width=std::max(px(200),static_cast<int>(r.right)-2*margin),y=margin;
    auto move=[&](HWND h,int x,int yy,int ww,int hh){MoveWindow(h,x,yy,std::max(1,ww),hh,TRUE);};
    int lab=px(135),edit=px(26),gap=px(6);
    move(s.title,margin,y,width,px(28));y+=px(32);
    if(!s.cfg.account_session){
        move(s.staff_label,margin,y,lab,edit);move(s.staff_edit,margin+lab+gap,y,width-lab-gap,edit);y+=edit+gap;
        move(s.reg_label,margin,y,lab,edit);move(s.reg_edit,margin+lab+gap,y,width-lab-gap,edit);y+=edit+gap;
    }
    if(s.cfg.account_session){move(s.sign_out,margin,y,px(160),px(30));y+=px(36);}
    else{
        move(s.sign_in,margin,y,px(120),px(30));move(s.sign_out,margin+px(126),y,px(120),px(30));move(s.offline_button,margin+px(252),y,px(200),px(30));y+=px(36);
        move(s.update_button,margin,y,(width-gap)/2,px(30));move(s.stage_button,margin+(width-gap)/2+gap,y,(width-gap)/2,px(30));y+=px(36);
    }
    int category_width=std::max(px(175),width*36/100);move(s.category,margin,y,category_width,px(220));move(s.selector,margin+category_width+gap,y,width-category_width-gap,px(220));SendMessageW(s.selector,CB_SETDROPPEDWIDTH,static_cast<WPARAM>(width),0);y+=px(34);
    const bool two=width>=px(620);
    int cell=two?(width-gap)/2:width,small_label=two?px(105):lab;
    for(std::size_t i=0;i<s.fields.size();++i){
        int x=margin+(two?static_cast<int>(i%2)*(cell+gap):0);
        int row=y+static_cast<int>(two?i/2:i)*(edit+gap);
        move(s.labels[i],x,row,small_label,edit);move(s.fields[i],x+small_label+gap,row,cell-small_label-gap,edit);
        if(i==0)move(s.badge_select,x,row,cell,px(180));
        move(s.program_picks[i],x+small_label+gap,row,cell-small_label-gap,px(180));SendMessageW(s.program_picks[i],CB_SETDROPPEDWIDTH,static_cast<WPARAM>(width),0);
    }
    y+=(two?3:6)*(edit+gap);
    move(s.run,margin,y,px(145),px(30));move(s.newid,margin+px(151),y,px(135),px(30));move(s.refresh_targets,margin+px(292),y,px(220),px(30));y+=px(36);
    move(s.badge_label,margin,y,lab,edit);move(s.badge_name,margin+lab+gap,y,width-lab-gap,edit);y+=edit+gap;
    move(s.print_button,margin,y,px(225),px(30));y+=px(36);
    move(s.output,margin,y,width,std::max(px(70),static_cast<int>(r.bottom)-y-margin));
}
LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    switch(msg){
    case WM_NCCREATE:{auto* c=reinterpret_cast<CREATESTRUCTW*>(lp);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(c->lpCreateParams));return TRUE;}
    case WM_CREATE:if(!s)return -1;
        s->title=child(w,L"STATIC",s->cfg.account_session?L"LFC Staff · secure test account":s->cfg.bench_session?L"LFC Staff · signed private test bench":L"LFC Staff · synthetic development fixture",SS_LEFT);
        s->staff_label=child(w,L"STATIC",L"Staff fixture proof",SS_LEFT);s->reg_label=child(w,L"STATIC",L"Reg fixture proof",SS_LEFT);
        s->staff_edit=child(w,L"EDIT",L"",WS_TABSTOP|ES_PASSWORD|ES_AUTOHSCROLL,201,WS_EX_CLIENTEDGE);s->reg_edit=child(w,L"EDIT",L"",WS_TABSTOP|ES_PASSWORD|ES_AUTOHSCROLL,202,WS_EX_CLIENTEDGE);
        SendMessageW(s->staff_edit,EM_SETLIMITTEXT,4096,0);SendMessageW(s->reg_edit,EM_SETLIMITTEXT,4096,0);
        s->sign_in=child(w,L"BUTTON",L"Sign in",WS_TABSTOP,203);s->sign_out=child(w,L"BUTTON",L"Sign out",WS_TABSTOP,204);s->offline_button=child(w,L"BUTTON",L"Offline cache recovery",WS_TABSTOP,206);
        s->update_button=child(w,L"BUTTON",L"Check signed staff offer",WS_TABSTOP,207);
        s->stage_button=child(w,L"BUTTON",L"Stage signed test EXE",WS_TABSTOP,208);
        s->category=child(w,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,236);
        s->selector=child(w,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,205);
        for(std::size_t i=0;i<s->fields.size();++i){
            s->labels[i]=child(w,L"STATIC",L"",SS_LEFT);s->fields[i]=child(w,L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,210+static_cast<unsigned>(i),WS_EX_CLIENTEDGE);
            SendMessageW(s->fields[i],EM_SETLIMITTEXT,4096,0);
            s->program_picks[i]=child(w,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,230+static_cast<unsigned>(i));
        }
        s->badge_select=child(w,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,225);
        s->run=child(w,L"BUTTON",L"Run test operation",WS_TABSTOP,220);s->newid=child(w,L"BUTTON",L"Fill blank IDs",WS_TABSTOP,221);s->refresh_targets=child(w,L"BUTTON",L"Refresh eligible targets",WS_TABSTOP,226);
        s->badge_label=child(w,L"STATIC",L"Badge print label",SS_LEFT);s->badge_name=child(w,L"EDIT",L"Synthetic attendee",WS_TABSTOP|ES_READONLY|ES_AUTOHSCROLL,222,WS_EX_CLIENTEDGE);SendMessageW(s->badge_name,EM_SETLIMITTEXT,100,0);
        s->print_button=child(w,L"BUTTON",L"Print reissued test badge",WS_TABSTOP,223);
        s->output=child(w,L"EDIT",L"Local test issuer only. No live access.",ES_MULTILINE|ES_READONLY|WS_VSCROLL|WS_TABSTOP,224,WS_EX_CLIENTEDGE);
        list_categories(*s);list(*s);show_fields(*s);layout(w,*s);SetTimer(w,1,100,nullptr);
        if(s->cfg.account_session){
            for(HWND control:{s->staff_label,s->reg_label,s->staff_edit,s->reg_edit,s->sign_in,s->offline_button,s->update_button,s->stage_button}){ShowWindow(control,SW_HIDE);EnableWindow(control,FALSE);}
            PostMessageW(w,WM_COMMAND,203,0);
        }
        return 0;
    case WM_SIZE:if(s&&s->output)layout(w,*s);return 0;
    case WM_GETMINMAXINFO:{auto* info=reinterpret_cast<MINMAXINFO*>(lp);UINT dpi=GetDpiForWindow(w);if(!dpi)dpi=96;info->ptMinTrackSize.x=MulDiv(650,static_cast<int>(dpi),96);info->ptMinTrackSize.y=MulDiv(620,static_cast<int>(dpi),96);return 0;}
    case WM_DPICHANGED:{auto* suggested=reinterpret_cast<RECT*>(lp);SetWindowPos(w,nullptr,suggested->left,suggested->top,suggested->right-suggested->left,suggested->bottom-suggested->top,SWP_NOZORDER|SWP_NOACTIVATE);if(s)layout(w,*s);return 0;}
    case WM_ACTIVATEAPP:if(s){s->active=wp!=0;if(!s->active&&s->output){s->receipt_allowed=false;s->receipt_until=0;SetWindowTextW(s->output,L"");if(!s->busy){s->clear_print();if(s->desk)s->desk->clear_lookup();if(s->program)s->program->clear();configure_desk_controls(*s);configure_program_controls(*s);}for(HWND edit:s->fields)if(edit&&SendMessageW(edit,EM_GETPASSWORDCHAR,0,0))SetWindowTextW(edit,L"");}}return 0;
    case WM_TIMER:if(s){
        if(s->busy&&s->pending.valid()&&s->pending.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            auto status=s->pending.get();struct StatusWipe{std::string& s;~StatusWipe(){wipe(s);}} status_wipe{status};s->busy=false;
            bool receipt=status.starts_with("One-time invitation: ");bool receipt_allowed=s->receipt_allowed;s->receipt_allowed=false;
            if(s->close_pending){s->exit_code=s->workspace_exit.complete(status=="Signed out");DestroyWindow(w);return 0;}
            if(!s->bench_active()){s->signing_in=false;signout(*s);enable_controls(*s,false);result(*s,"Test connection expired. Reconnect with a fresh account code or signed profile.");return 0;}
            if(s->signing_in){s->signing_in=false;if(!s->session.current(s->now())){if(s->cfg.account_session){end_account(w,*s);return 0;}signout(*s);}else{list_categories(*s);list(*s);show_fields(*s);}
                enable_controls(*s,true);if(s->active)result(*s,status);return 0;}
            if(s->update_read){s->update_read=false;if(s->session.context()&&!s->session.current(s->now()))signout(*s);enable_controls(*s,true);if(s->active)result(*s,status);return 0;}
            if(!s->offline_only&&!s->session.current(s->now()))signout(*s);
            else{if(!s->active){s->clear_print();if(s->desk)s->desk->clear_lookup();if(s->program)s->program->clear();}enable_controls(*s,true);if(s->active&&(!receipt||receipt_allowed)){result(*s,status);if(receipt&&s->session.context())s->receipt_until=std::min(s->session.context()->expires,s->now()+30);}else result(*s,receipt?"Invitation issued; private receipt suppressed. Check current authority before any retry.":"Operation finished while inactive. Check current authority before continuing.");}
        }else if(!s->busy&&!s->bench_active()){signout(*s);enable_controls(*s,false);result(*s,"Test connection expired. Reconnect with a fresh account code or signed profile.");}
        else if(!s->busy&&s->session.context()&&!s->session.current(s->now())){if(s->cfg.account_session){end_account(w,*s);return 0;}signout(*s);}
        else if(!s->busy&&s->receipt_until&&s->now()>=s->receipt_until){result(*s,"Private invitation receipt cleared. Refresh the owning view.");}
        else if(!s->busy&&s->program_visible&&s->program&&!s->program->fresh(command(*s),s->now())){s->program->expire(s->now());configure_program_controls(*s);result(*s,"Owning projection expired. Refresh before any further management operation.");}
        else if(!s->busy&&s->print&&s->now()>=s->print_until){s->clear_print();configure_desk_controls(*s);result(*s,"Print confirmation window ended. Attendee can refresh their own badge.");}
        }return 0;
    case WM_CLOSE:if(s&&s->busy){s->workspace_exit.request_close();s->close_pending=true;result(*s,"Closing after the owning provider operation returns.");return 0;}if(s&&s->cfg.account_session){end_account(w,*s);return 0;}break;
    case WM_COMMAND:if(!s||s->busy)break;try{
        if(!s->bench_active()){signout(*s);enable_controls(*s,false);result(*s,"Test connection expired. Reconnect with a fresh account code or signed profile.");return 0;}
        switch(LOWORD(wp)){
        case 203:sign_in(*s);return 0;
        case 204:if(s->cfg.account_session){end_account(w,*s,true);return 0;}signout(*s);return 0;
        case 206:if(s->cfg.account_session)return 0;signout(*s);s->offline_only=true;list_categories(*s);list(*s);show_fields(*s);result(*s,"Offline recovery only. Enter prior synthetic actor/device IDs and recover the DPAPI-protected cache. No new lease, data read, admission confirmation or reconciliation without fresh online authorization.");return 0;
        case 207:case 208:{
            if(s->cfg.account_session)return 0;
            bool stage=LOWORD(wp)==208;
            if(stage&&MessageBoxW(w,L"Verify and stage the signed staff TEST EXE only? No installation or execution.",L"Stage test package",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;
            s->busy=true;s->update_read=true;enable_controls(*s,false);result(*s,stage?"Verifying and staging signed test EXE…":"Checking signed test offer…");try{s->pending=std::async(std::launch::async,[stage,session=s->cfg.bench_session]{
                try{
                    if(!session)return stage?lfc_fixture_update_stage():lfc_fixture_update_check();
                    if(!session->profile().update)return std::string("Imported profile has no signed update channel. Import a fresh v2 test profile.");
                    lfc::update::BenchOfferSource source(*session,bench::wall_seconds,bench::monotonic_millis);lfc::update::CngP256 crypto;
                    if(stage){auto store=lfc::update::native_test_stage_store("staff-windows");auto r=source.stage_bound(*store,crypto,crypto);return "Synthetic fixture baseline: dev.0\nStaging: "+r.status+"\nArtifact: "+r.name+"\nVersion: "+r.version+"\nNo installation.";}
                    auto r=source.check_bound(crypto);return "Synthetic fixture baseline: dev.0\nVerified offer: "+r.version+"\n"+r.status+"\nSequence: "+std::to_string(r.sequence)+"\nNo installation.";
                }catch(...){return std::string("No verified current test update offer. Installation disabled.");}
            });}catch(...){s->busy=false;s->update_read=false;enable_controls(*s,true);result(*s,"Test update unavailable.");}return 0;}
        case 236:if(HIWORD(wp)==CBN_SELCHANGE){if(s->program)s->program->clear();list(*s);show_fields(*s);}return 0;
        case 205:if(HIWORD(wp)==CBN_SELCHANGE)show_fields(*s);return 0;
        case 220:run(*s);return 0;
        case 226:refresh_program_targets(*s);return 0;
        case 230:case 231:case 232:case 233:case 234:case 235:
            if(HIWORD(wp)==CBN_SELCHANGE){
                program_revision(*s);
                if(LOWORD(wp)==230&&(command(*s)=="hr-department-preview"||RoleWorkspace::member_command(command(*s)))){
                    auto box=s->program_picks[1];auto& options=s->program_options[1];options.clear();SendMessageW(box,CB_RESETCONTENT,0,0);
                    try{options=s->program->choices(command(*s),1,s->now(),selected_program_value(*s,0));}catch(...){}
                    bool inserted=true;for(std::size_t index=0;index<options.size();++index){auto label=widen(options[index].label);if(SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))!=static_cast<LRESULT>(index)){inserted=false;break;}}
                    if(!inserted){SendMessageW(box,CB_RESETCONTENT,0,0);options.clear();}
                    if(!options.empty())SendMessageW(box,CB_SETCURSEL,0,0);
                    EnableWindow(box,!options.empty());EnableWindow(s->run,!options.empty());
                }
                if(LOWORD(wp)==231&&command(*s)=="hr-attendance-transition"){
                    auto box=s->program_picks[3];auto& options=s->program_options[3];options.clear();SendMessageW(box,CB_RESETCONTENT,0,0);
                    try{options=s->program->choices(command(*s),3,s->now(),selected_program_value(*s,1));}catch(...){}
                    for(auto& option:options){auto label=widen(option.label);SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));}
                    if(!options.empty())SendMessageW(box,CB_SETCURSEL,0,0);
                    EnableWindow(box,!options.empty());EnableWindow(s->run,!options.empty());
                }
                if(LOWORD(wp)==230&&command(*s)=="logistics:task-advance"){
                    auto box=s->program_picks[2];auto& options=s->program_options[2];options.clear();SendMessageW(box,CB_RESETCONTENT,0,0);
                    try{options=s->program->choices(command(*s),2,s->now(),selected_program_value(*s,0));}catch(...){}
                    for(auto& option:options){auto label=widen(option.label+" ["+option.value+"]");SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));}
                    if(!options.empty())SendMessageW(box,CB_SETCURSEL,0,0);
                    EnableWindow(box,!options.empty());EnableWindow(s->run,!options.empty());
                }
            }return 0;
        case 221:{
            auto choice=selected(*s);
            if(!choice)return 0;
            std::string command=*choice<actions().size()?actions()[*choice].command:"offline-"+std::to_string(*choice-actions().size());
            for(std::size_t i=0;i<s->fields.size();++i)if(IsWindowVisible(s->fields[i])&&get(s->fields[i]).empty()){
                auto key=get(s->labels[i]);bool create=key=="operation_id"||
                    (key=="resource_id"&&(command=="desk:checkin"||command=="desk:refund-request"||command=="desk:export-request"))||
                    (key=="request_id"&&command=="desk:reissue")||(key=="device_id"&&command=="offline-0"&&fixed_device(*s).empty())||
                    (key=="shift_id"&&command=="shift-create")||(key=="room_id"&&command=="room-create")||
                    (key=="item_id"&&command=="panel-schedule")||(key=="application"&&(command=="panel-apply"||command=="vendor-apply"))||
                    (key=="pool"&&command=="vendor-pool")||(key=="incident"&&command=="incident-report")||
                    (key=="announcement"&&command=="logistics:announcement-publish")||
                    (key=="task"&&command=="logistics:task-create")||(key=="loan"&&command=="logistics:equipment-checkout")||
                    (key=="item"&&command=="logistics:item-create");
                if(create)SetWindowTextW(s->fields[i],widen(uuid()).c_str());
            }
            return 0;}
        case 223:if(s->print&&s->active&&s->session.current(s->now())&&s->bench_active()&&s->now()<s->print_until){
            auto badge=hardware::layout_badge(*s->print,s->print_label);
            auto deadline=s->print_until;bool accepted=print_badge(w,badge,[s,deadline]{return s->bench_active()&&s->session.current(s->now())&&s->now()<deadline;});
            s->clear_print();configure_desk_controls(*s);
            result(*s,accepted?"Submitted one provider-confirmed test badge to selected print queue; physical print not confirmed.":"Print cancelled, expired or unavailable. Attendee can refresh their own badge.");}
            return 0;
        }
    }catch(...){result(*s,"Test operation unavailable.");return 0;}break;
    case WM_DESTROY:if(s){KillTimer(w,1);s->clear();s->app.close();}PostQuitMessage(s?s->exit_code:0);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
}
FixtureConfig load_fixture(const std::filesystem::path& path){
    auto value=parse_json(read_config(path));const auto& o=value.as<Object>();
    if(o.size()!=8||o.at("profile").as<std::string>()!="synthetic-test")throw std::invalid_argument("Fixture only");
    FixtureConfig cfg{o.at("console_origin").as<std::string>(),o.at("logistics_origin").as<std::string>(),o.at("offline_origin").as<std::string>(),
        {o.at("org_id").as<std::string>(),o.at("event_id").as<std::string>()},o.at("fixture_epoch").as<std::int64_t>(),o.at("fixture_created_epoch_ms").as<std::int64_t>(),std::filesystem::absolute(path).parent_path()/"encrypted-device"};
    auto wall=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    if(cfg.created_ms<1||cfg.created_ms>wall+1000||wall-cfg.created_ms>86400000)throw std::invalid_argument("Expired fixture configuration");
    if(!local_origin(cfg.console_origin)||!local_origin(cfg.logistics_origin)||(!cfg.offline_origin.empty()&&!local_origin(cfg.offline_origin))||!offline::identifier(cfg.scope.org)||!offline::identifier(cfg.scope.event)||cfg.epoch<1)throw std::invalid_argument("Invalid fixture");
    return cfg;
}
FixtureConfig from_bench(std::shared_ptr<bench::BenchTls> session){
    if(!session||session->profile().audience!="staff-windows")throw std::invalid_argument("Staff profile required");
    const auto& p=session->profile();PWSTR local=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DEFAULT,nullptr,&local))||!local)throw std::runtime_error("Private cache location unavailable");
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> owned(local,CoTaskMemFree);
    auto cache=std::filesystem::path(local)/L"LFC"/L"StaffSyntheticTest"/widen(p.org)/widen(p.event)/widen(p.device);
    return {p.origin("console"),p.origin("logistics"),p.origin("offline"),{p.org,p.event},p.fixture_epoch,p.issued_epoch*1000,std::move(cache),std::move(session)};
}
FixtureConfig from_account(std::shared_ptr<account::Session> session){
    if(!session||!session->active()||!session->profile().lanes.contains("windows-logistics"))throw std::invalid_argument("Verified staff account required");
    const auto& p=session->profile();
    // The verified account profile advertises a fixed offline device and
    // independent trust only when the paired workspace can be offered.
    // The actual owning provider still authorizes every paired operation.
    std::filesystem::path cache;
    if(p.paired_available()){
        PWSTR local=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DEFAULT,nullptr,&local))||!local)throw std::runtime_error("Private cache location unavailable");
        std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> owned(local,CoTaskMemFree);
        cache=std::filesystem::path(local)/L"LFC"/L"StaffSyntheticTest"/widen(p.scope.org)/widen(p.scope.event)/widen(p.actor)/widen(p.device)/widen(p.trust_fingerprint);
    }
    return {"account","account",p.paired_available()?"account":"",p.scope,p.fixture_epoch,bench::wall_seconds()*1000,std::move(cache),nullptr,std::move(session)};
}
int run_fixture_workspace(Application& app,FixtureConfig config){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    State state(app,std::move(config));auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=L"LFCFixtureWorkspace";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW+1));
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return 2;
    HWND w=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"LFC Staff Test Workspace",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,840,780,nullptr,nullptr,instance,&state);
    if(!w)return 2;
    ShowWindow(w,SW_SHOW);UpdateWindow(w);MSG m{};
    for(;;){BOOL ok=GetMessageW(&m,nullptr,0,0);if(ok<=0)return ok==0?static_cast<int>(m.wParam):2;if(!IsDialogMessageW(w,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
}
}
