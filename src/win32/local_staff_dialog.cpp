#include "local_staff_dialog.hpp"
#include "account_dialog.hpp"
#include "../account/local_staff.hpp"
#include "../account/tls.hpp"
#include "../bench/bench_profile_cng.hpp"
#include "../bench/bench_import.hpp"
#include <algorithm>
#include <chrono>
#include <future>
#include <stdexcept>
#include <vector>

namespace lfc::desktop {
namespace {
constexpr wchar_t CLASS_NAME[]=L"LFC.Staff.InvitedAccount.v1";
enum Id {Choose=401,SignIn,Refresh,Apply,Change,SignOut,Close,Select,RecoveryMode,Recover,Issue,CopyCode};
struct Wipe{std::string text;~Wipe(){account::erase(text);}};
struct Secrets{Wipe first,second,third;};
std::wstring wide(const std::string& value){
    if(value.empty())return {};
    int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
    if(length<=0)throw std::runtime_error("Invalid display text");
    std::wstring out(static_cast<std::size_t>(length),L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),length)!=length)
        throw std::runtime_error("Invalid display text");
    return out;
}
std::string read_edit(HWND edit,int maximum){
    auto len=GetWindowTextLengthW(edit);
    if(len<1||len>maximum)throw std::runtime_error("Required input");
    std::wstring source(static_cast<std::size_t>(len+1),L'\0');
    struct W{std::wstring& s;~W(){SecureZeroMemory(s.data(),s.size()*sizeof(wchar_t));}}wipe{source};
    if(GetWindowTextW(edit,source.data(),len+1)!=len)throw std::runtime_error("Input changed");
    auto size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,source.data(),len,nullptr,0,nullptr,nullptr);
    if(size<=0||size>512)throw std::runtime_error("Invalid input");
    std::string out(static_cast<std::size_t>(size),'\0');
    if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,source.data(),len,out.data(),size,nullptr,nullptr)!=size){
        account::erase(out);throw std::runtime_error("Invalid input");
    }
    return out;
}
std::wstring shift_label(const api::Shift& shift){
    return wide(shift.name+" — "+shift.starts.substr(0,10)+" "+shift.starts.substr(11,5)+" UTC / capacity "+std::to_string(shift.capacity));
}
struct Reply{
    std::shared_ptr<account::LocalStaff> signed_in;
    account::LocalShiftView shifts;
    std::wstring message;
    std::shared_ptr<Wipe> recovery_code;
    bool returns_login=false;
    bool replace_rows=false;
};
struct Dialog {
    HWND address{},pin{},handle{},password{},otp{},choose{},cert_label{},sign_in{},identity{},list{},refresh{},apply{},current{},next{},repeat{},change_otp{},change{},signout{},status{},close{},recover_password{},recover_repeat{},recover_code{},recover_otp{},code_display{},copy_code{},mode_button{};
    std::vector<HWND> login_controls,work_controls,signin_fields,recovery_fields;
    std::vector<unsigned char> cert;
    std::shared_ptr<account::LocalStaff> session;
    account::LocalShiftView shifts;
    std::future<Reply> pending;
    bool busy=false,closing=false,done=false,recover_mode=false;
    ULONGLONG code_until=0;
};
void show(std::vector<HWND>& controls,bool value){for(auto h:controls)ShowWindow(h,value?SW_SHOW:SW_HIDE);}
void clear_passwords(Dialog& d){
    for(auto h:{d.password,d.otp,d.current,d.next,d.repeat,d.change_otp,d.recover_password,d.recover_repeat,d.recover_code,d.recover_otp})if(h)SetWindowTextW(h,L"");
}
void clear_recovery(Dialog& d){
    if(d.code_display){SetWindowTextW(d.code_display,L"");ShowWindow(d.code_display,SW_HIDE);}
    if(d.copy_code)ShowWindow(d.copy_code,SW_HIDE);
    d.code_until=0;
}
void mode(Dialog& d,bool recovery){
    d.recover_mode=recovery;clear_passwords(d);clear_recovery(d);
    show(d.signin_fields,!recovery);show(d.recovery_fields,recovery);
    SetWindowTextW(d.mode_button,recovery?L"Back to sign in":L"Recover with Windows Staff code");
}
void status(Dialog& d,const wchar_t* message){SetWindowTextW(d.status,message);}
void enable(Dialog& d,bool value){
    for(auto h:d.login_controls)EnableWindow(h,value);
    for(auto h:d.work_controls)EnableWindow(h,value);
    for(auto h:d.signin_fields)EnableWindow(h,value);
    for(auto h:d.recovery_fields)EnableWindow(h,value);
    if(value&&d.session){
        bool allowed=d.session->shift_access();EnableWindow(d.list,allowed);
        EnableWindow(d.apply,allowed&&!d.shifts.limited&&!d.shifts.rows.empty());
    }
}
void login_view(Dialog& d){
    d.session.reset();d.shifts={};clear_passwords(d);
    SendMessageW(d.list,LB_RESETCONTENT,0,0);show(d.work_controls,false);show(d.login_controls,true);mode(d,false);enable(d,true);
}
void work_view(Dialog& d){
    clear_passwords(d);show(d.login_controls,false);show(d.signin_fields,false);show(d.recovery_fields,false);show(d.work_controls,true);clear_recovery(d);
    auto profile=d.session->profile();
    auto identity=wide(profile.handle+" • "+profile.role+" • MFA verified (disposable TEST)");
    SetWindowTextW(d.identity,identity.c_str());
    d.shifts={};SendMessageW(d.list,LB_RESETCONTENT,0,0);enable(d,true);
}
void populate(Dialog& d,account::LocalShiftView result){
    d.shifts=std::move(result);SendMessageW(d.list,LB_RESETCONTENT,0,0);
    for(const auto& row:d.shifts.rows){auto label=shift_label(row);if(SendMessageW(d.list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))==LB_ERR)throw std::runtime_error("Shift display unavailable");}
    if(!d.shifts.rows.empty())SendMessageW(d.list,LB_SETCURSEL,0,0);
}
template<typename F> void launch(Dialog& d,const wchar_t* message,F f){
    clear_recovery(d);d.busy=true;enable(d,false);status(d,message);
    try{d.pending=std::async(std::launch::async,std::move(f));}
    catch(...){d.busy=false;enable(d,true);status(d,L"Request could not be started.");}
}
LRESULT CALLBACK proc(HWND w,UINT message,WPARAM wp,LPARAM lp){
    auto* d=reinterpret_cast<Dialog*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(message==WM_NCCREATE){d=static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(d));return TRUE;}
    if(!d)return DefWindowProcW(w,message,wp,lp);
    if(message==WM_CREATE){
        auto add=[&](const wchar_t* kind,const wchar_t* text,DWORD style,int x,int y,int width,int height,int id=0,std::vector<HWND>* group=nullptr){
            auto h=CreateWindowExW(0,kind,text,WS_CHILD|WS_VISIBLE|style,x,y,width,height,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            if(group)group->push_back(h);
            return h;
        };
        constexpr DWORD edit=WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL, secret=edit|ES_PASSWORD;
        auto* l=&d->login_controls;auto* v=&d->work_controls;auto* si=&d->signin_fields;auto* re=&d->recovery_fields;
        add(L"STATIC",L"LFC Staff • Invited training account",0,18,12,720,24);
        add(L"STATIC",L"TEST only. Enrollment is local to the disposable bench; never use real passwords or MFA.",0,18,40,720,25);
        add(L"STATIC",L"Private HTTPS address",0,18,78,720,20,0,l);
        d->address=add(L"EDIT",L"",edit,18,101,720,28,0,l);
        d->choose=add(L"BUTTON",L"Select public certificate (.der)",WS_TABSTOP,18,140,252,32,Choose,l);
        d->cert_label=add(L"STATIC",L"No certificate selected",0,283,147,450,24,0,l);
        add(L"STATIC",L"Independent certificate SHA-256",0,18,188,720,20,0,l);
        d->pin=add(L"EDIT",L"",edit,18,211,720,27,0,l);
        add(L"STATIC",L"Invited test login (test-name)",0,18,250,720,20,0,l);
        d->handle=add(L"EDIT",L"",edit,18,273,720,27,0,l);
        add(L"STATIC",L"Synthetic passphrase (15+ characters)",0,18,312,720,20,0,si);
        d->password=add(L"EDIT",L"",secret,18,335,720,27,0,si);
        add(L"STATIC",L"Current six-digit authenticator code",0,18,373,720,20,0,si);
        d->otp=add(L"EDIT",L"",secret|ES_NUMBER,18,396,250,27,0,si);
        d->sign_in=add(L"BUTTON",L"Sign in securely",WS_TABSTOP|BS_DEFPUSHBUTTON,18,444,180,35,SignIn,si);
        add(L"STATIC",L"Saved Windows Staff recovery code",0,18,307,720,20,0,re);
        d->recover_code=add(L"EDIT",L"",secret,18,329,720,27,0,re);
        add(L"STATIC",L"New passphrase",0,18,365,340,20,0,re);
        d->recover_password=add(L"EDIT",L"",secret,18,387,343,27,0,re);
        add(L"STATIC",L"Repeat new passphrase",0,380,365,340,20,0,re);
        d->recover_repeat=add(L"EDIT",L"",secret,380,387,358,27,0,re);
        add(L"STATIC",L"Fresh existing authenticator code (MFA retained)",0,18,423,720,20,0,re);
        d->recover_otp=add(L"EDIT",L"",secret|ES_NUMBER,18,445,220,27,0,re);
        add(L"BUTTON",L"Recover password",WS_TABSTOP,250,445,180,30,Recover,re);
        d->mode_button=add(L"BUTTON",L"Recover with Windows Staff code",WS_TABSTOP,18,486,320,32,RecoveryMode,l);

        d->identity=add(L"STATIC",L"",0,18,78,720,26,0,v);
        d->refresh=add(L"BUTTON",L"Refresh account / shifts",WS_TABSTOP,18,110,220,33,Refresh,v);
        d->apply=add(L"BUTTON",L"Request selected shift",WS_TABSTOP,250,110,220,33,Apply,v);
        d->signout=add(L"BUTTON",L"Sign out",WS_TABSTOP,482,110,120,33,SignOut,v);
        d->list=add(L"LISTBOX",L"",WS_TABSTOP|WS_BORDER|WS_VSCROLL|LBS_NOTIFY,18,154,720,160,Select,v);
        add(L"STATIC",L"Change password (revokes both Staff native sessions; use fresh authenticator code)",0,18,324,720,24,0,v);
        add(L"STATIC",L"Current passphrase",0,18,355,340,20,0,v);
        d->current=add(L"EDIT",L"",secret,18,378,343,27,0,v);
        add(L"STATIC",L"New passphrase",0,380,355,340,20,0,v);
        d->next=add(L"EDIT",L"",secret,380,378,358,27,0,v);
        add(L"STATIC",L"Repeat new passphrase",0,18,418,343,20,0,v);
        d->repeat=add(L"EDIT",L"",secret,18,440,343,27,0,v);
        add(L"STATIC",L"Fresh six-digit authenticator code",0,380,418,358,20,0,v);
        d->change_otp=add(L"EDIT",L"",secret|ES_NUMBER,380,440,210,27,0,v);
        d->change=add(L"BUTTON",L"Change password",WS_TABSTOP,380,478,180,33,Change,v);
        add(L"BUTTON",L"Generate recovery code",WS_TABSTOP,18,478,250,33,Issue,v);
        d->code_display=add(L"EDIT",L"",edit|ES_READONLY,18,517,510,27,0,v);
        d->copy_code=add(L"BUTTON",L"Copy displayed code",WS_TABSTOP,535,517,202,27,CopyCode,v);
        d->status=add(L"STATIC",L"Enroll a synthetic training account on the bench first. No account credentials are saved.",0,18,558,720,58);
        d->close=add(L"BUTTON",L"Close / back",WS_TABSTOP,18,620,150,34,Close);
        if(!d->status||!d->close||std::find(l->begin(),l->end(),nullptr)!=l->end()||std::find(v->begin(),v->end(),nullptr)!=v->end()||std::find(si->begin(),si->end(),nullptr)!=si->end()||std::find(re->begin(),re->end(),nullptr)!=re->end())return -1;
        for(auto h:{d->password,d->current,d->next,d->repeat,d->recover_password,d->recover_repeat})SendMessageW(h,EM_SETLIMITTEXT,256,0);
        for(auto h:{d->otp,d->change_otp,d->recover_otp})SendMessageW(h,EM_SETLIMITTEXT,6,0);
        SendMessageW(d->address,EM_SETLIMITTEXT,30,0);SendMessageW(d->pin,EM_SETLIMITTEXT,64,0);SendMessageW(d->handle,EM_SETLIMITTEXT,37,0);
        SendMessageW(d->recover_code,EM_SETLIMITTEXT,43,0);show(d->work_controls,false);mode(*d,false);SetFocus(d->address);SetTimer(w,1,100,nullptr);
        (void)SetWindowDisplayAffinity(w,0x00000011);return 0;
    }
    if(message==WM_COMMAND){
        unsigned cmd=LOWORD(wp);
        if(cmd==Close||cmd==IDCANCEL){SendMessageW(w,WM_CLOSE,0,0);return 0;}
        if(d->busy)return 0;
        if(cmd==Choose){
            try{auto cert=select_test_certificate(w);if(!cert.empty()){d->cert=std::move(cert);SetWindowTextW(d->cert_label,L"Public certificate selected.");}}
            catch(...){d->cert.clear();SetWindowTextW(d->cert_label,L"Certificate denied.");}
            return 0;
        }
        if(cmd==RecoveryMode&&!d->session){mode(*d,!d->recover_mode);return 0;}
        if(cmd==CopyCode&&d->code_until&&GetTickCount64()<d->code_until){
            SendMessageW(d->code_display,EM_SETSEL,0,-1);SendMessageW(d->code_display,WM_COPY,0,0);
            status(*d,L"Copied by request. Keep this one-use code privately; clear your clipboard when finished.");return 0;
        }
        if(cmd==Recover&&!d->session&&d->recover_mode){
            try{
                if(d->cert.empty())throw std::runtime_error("Certificate required");
                auto endpoint=read_edit(d->address,30),hash=read_edit(d->pin,64),handle=read_edit(d->handle,37);
                Wipe saved{read_edit(d->recover_code,43)},next{read_edit(d->recover_password,256)},repeat{read_edit(d->recover_repeat,256)},otp{read_edit(d->recover_otp,6)};
                clear_passwords(*d);
                if(next.text!=repeat.text||next.text.size()<15||otp.text.size()!=6||!account::proof_format(saved.text)){status(*d,L"Enter the Windows-issued code, matching new passphrases and fresh existing MFA.");return 0;}
                bench::CngProfile crypto;auto wire=std::make_shared<account::PinnedWire>(endpoint,d->cert,hash,crypto);
                auto secret=std::make_shared<Secrets>();secret->first.text=std::move(saved.text);secret->second.text=std::move(next.text);secret->third.text=std::move(otp.text);
                launch(*d,L"Recovering the verified Staff account…",[wire,handle=std::move(handle),secret]()mutable{
                    Reply r;r.returns_login=true;
                    try{account::LocalStaff::recover(wire,handle,std::move(secret->first.text),std::move(secret->second.text),std::move(secret->third.text),bench::wall_seconds,bench::monotonic_millis);
                        r.message=L"Recovered. Sign in with new password and next authenticator code.";}
                    catch(...){r.message=L"Recovery not confirmed. Verify the applicable passphrase before trying another code.";}
                    return r;});
            }catch(...){clear_passwords(*d);status(*d,L"Check private server, certificate, handle and recovery inputs.");}
            return 0;
        }
        if(cmd==Issue&&d->session){
            try{
                Wipe current{read_edit(d->current,256)},otp{read_edit(d->change_otp,6)};clear_passwords(*d);clear_recovery(*d);
                auto active=d->session;auto secret=std::make_shared<Secrets>();secret->first.text=std::move(current.text);secret->second.text=std::move(otp.text);
                launch(*d,L"Requesting a one-use code…",[active,secret]()mutable{
                    Reply r;
                    try{r.recovery_code=std::make_shared<Wipe>();r.recovery_code->text=active->issue_recovery(std::move(secret->first.text),std::move(secret->second.text));r.message=L"Code works once for up to 24 hours with existing MFA. Display clears after one minute.";}
                    catch(...){r.recovery_code.reset();r.message=L"Recovery unavailable or unconfirmed. Verify current passphrase and fresh authenticator.";}
                    return r;});
            }catch(...){clear_passwords(*d);status(*d,L"Current passphrase and fresh authenticator required in the account fields.");}
            return 0;
        }
        if(cmd==SignIn&&!d->session&&!d->recover_mode){
            try{
                if(d->cert.empty())throw std::runtime_error("Certificate required");
                auto endpoint=read_edit(d->address,30),hash=read_edit(d->pin,64),handle=read_edit(d->handle,37);
                Wipe pass{read_edit(d->password,256)},otp{read_edit(d->otp,6)};clear_passwords(*d);
                bench::CngProfile crypto;
                auto wire=std::make_shared<account::PinnedWire>(endpoint,d->cert,hash,crypto);
                auto secret=std::make_shared<Secrets>();secret->first.text=std::move(pass.text);secret->second.text=std::move(otp.text);
                launch(*d,L"Verifying private TLS and invited Staff account…",
                    [wire,handle=std::move(handle),secret]()mutable{
                        Wipe password{std::move(secret->first.text)},code{std::move(secret->second.text)};
                        Reply r;
                        try{r.signed_in=account::LocalStaff::login(wire,handle,std::move(password.text),std::move(code.text),bench::wall_seconds,bench::monotonic_millis);
                            r.message=L"Verified invited account. Refresh to view current role-scoped shifts.";}
                        catch(...){r.message=L"Sign-in denied. Confirm certificate and account, then use a fresh authenticator code.";}
                        return r;
                    });
            }catch(...){clear_passwords(*d);status(*d,L"Check the private address, selected certificate, SHA-256, test login, passphrase and code.");}
            return 0;
        }
        if(cmd==Refresh&&d->session){
            auto active=d->session;
            launch(*d,L"Checking current membership and shifts…",[active]{
                Reply r;
                try{active->verify();if(active->shift_access()){r.shifts=active->shifts();r.replace_rows=true;r.message=r.shifts.limited?L"Bounded shift list; request actions disabled.":L"Verified current shifts. Capacity is the maximum, not open places.";}
                    else{r.replace_rows=true;r.message=L"Verified account; this role has no volunteer shift access. Paired admission/HR remains separate.";}}
                catch(...){active->logout();r.returns_login=true;r.message=L"Current account could not be verified. Sign in again.";}
                return r;
            });return 0;
        }
        if(cmd==Apply&&d->session&&!d->shifts.limited){
            auto index=SendMessageW(d->list,LB_GETCURSEL,0,0);
            if(index<0||static_cast<std::size_t>(index)>=d->shifts.rows.size())return 0;
            auto choice=d->shifts.rows[static_cast<std::size_t>(index)];
            auto prompt=shift_label(choice)+L"\r\nRequest this shift? A request is not a confirmed assignment.";
            if(MessageBoxW(w,prompt.c_str(),L"Review exact synthetic shift",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;
            auto active=d->session;
            launch(*d,L"Rechecking selected shift and submitting request…",[active,choice]{
                Reply r;
                try{auto result=active->apply(choice);r.message=wide("Owning request: "+result.state+" / "+result.id);}
                catch(...){r.message=L"Request outcome unconfirmed. Refresh current shifts before retry.";}
                return r;
            });return 0;
        }
        if(cmd==Change&&d->session){
            try{
                Wipe current{read_edit(d->current,256)},next{read_edit(d->next,256)},repeat{read_edit(d->repeat,256)},otp{read_edit(d->change_otp,6)};
                clear_passwords(*d);
                if(next.text!=repeat.text||next.text.size()<15||otp.text.size()!=6){status(*d,L"Match the new passphrases and use a fresh six-digit authenticator code.");return 0;}
                if(MessageBoxW(w,L"Change this synthetic account password and revoke both native access sessions?",L"Review password change",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;
                auto active=d->session;
                auto secret=std::make_shared<Secrets>();secret->first.text=std::move(current.text);secret->second.text=std::move(next.text);secret->third.text=std::move(otp.text);
                launch(*d,L"Changing the owning Staff password…",[active,secret]()mutable{
                    Wipe current{std::move(secret->first.text)},next{std::move(secret->second.text)},code{std::move(secret->third.text)};
                    Reply r;r.returns_login=true;
                    try{active->change_password(std::move(current.text),std::move(next.text),std::move(code.text));r.message=L"Password changed. Wait for the next authenticator code, then sign in.";}
                    catch(...){r.message=L"Password change not confirmed. Local access cleared; sign in again.";}
                    active->logout();return r;
                });
            }catch(...){clear_passwords(*d);status(*d,L"Current/new passphrases and fresh code required.");}
            return 0;
        }
        if(cmd==SignOut&&d->session){
            auto active=d->session;clear_passwords(*d);
            launch(*d,L"Closing local Staff account…",[active]{Reply r;r.returns_login=true;
                r.message=active->logout()?L"Signed out.":L"Local access cleared. Remote logout unconfirmed; bounded expiry still applies.";return r;});
            return 0;
        }
    }
    if(message==WM_TIMER){
        if(d->code_until&&GetTickCount64()>=d->code_until)clear_recovery(*d);
        if(d->busy&&d->pending.valid()&&d->pending.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto reply=d->pending.get();d->busy=false;
                if(reply.signed_in)d->session=std::move(reply.signed_in);
                if(d->closing){if(d->session)d->session->logout();DestroyWindow(w);return 0;}
                if(reply.returns_login)login_view(*d);
                else if(d->session){
                    if(!d->session->active()){login_view(*d);status(*d,L"Session expired. Sign in again.");return 0;}
                    if(IsWindowVisible(d->sign_in))work_view(*d);
                    if(reply.replace_rows)populate(*d,std::move(reply.shifts));
                }
                if(reply.recovery_code&&!reply.recovery_code->text.empty()&&d->session&&GetForegroundWindow()==w){
                    auto value=wide(reply.recovery_code->text);SetWindowTextW(d->code_display,value.c_str());
                    SecureZeroMemory(value.data(),value.size()*sizeof(wchar_t));
                    account::erase(reply.recovery_code->text);ShowWindow(d->code_display,SW_SHOW);ShowWindow(d->copy_code,SW_SHOW);d->code_until=GetTickCount64()+60000;
                }else if(reply.recovery_code){reply.message=L"Code not shown because the window lost focus. Generate a replacement when ready.";}
                enable(*d,true);status(*d,reply.message.c_str());
            }catch(...){if(d->session)d->session->logout();login_view(*d);status(*d,L"Staff account unavailable. Sign in again.");}
        }else if(!d->busy&&d->session&&!d->session->active()){login_view(*d);status(*d,L"Session expired. Sign in again.");}
        return 0;
    }
    if(message==WM_ACTIVATE&&LOWORD(wp)==WA_INACTIVE){clear_recovery(*d);return 0;}
    if(message==WM_CLOSE){
        clear_recovery(*d);
        clear_passwords(*d);
        if(d->busy){d->closing=true;status(*d,L"Closing after the bounded request.");return 0;}
        if(d->session){d->closing=true;auto active=d->session;launch(*d,L"Closing local Staff account…",[active]{active->logout();return Reply{};});return 0;}
        DestroyWindow(w);return 0;
    }
    if(message==WM_DESTROY){KillTimer(w,1);clear_recovery(*d);clear_passwords(*d);d->done=true;return 0;}
    return DefWindowProcW(w,message,wp,lp);
}
}
void open_local_staff_account(HWND parent){
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=CLASS_NAME;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Staff account window unavailable");
    Dialog d;
    HWND window=CreateWindowExW(WS_EX_DLGMODALFRAME,CLASS_NAME,L"LFC Staff • invited account",WS_CAPTION|WS_SYSMENU,
        CW_USEDEFAULT,CW_USEDEFAULT,774,715,parent,nullptr,wc.hInstance,&d);
    if(!window)throw std::runtime_error("Staff account window unavailable");
    if(parent)EnableWindow(parent,FALSE);
    ShowWindow(window,SW_SHOW);SetForegroundWindow(window);MSG msg{};int result=1;
    while(!d.done&&(result=GetMessageW(&msg,nullptr,0,0))>0)if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(IsWindow(window))DestroyWindow(window);
    if(d.pending.valid())try{auto reply=d.pending.get();if(reply.signed_in)reply.signed_in->logout();}catch(...){}
    if(d.session)d.session->logout();
    if(parent){EnableWindow(parent,TRUE);SetActiveWindow(parent);}
    if(result==0)PostQuitMessage(static_cast<int>(msg.wParam));
}
}
