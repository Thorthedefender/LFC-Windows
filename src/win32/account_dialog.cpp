#include "account_dialog.hpp"
#include "../account/tls.hpp"
#include "../bench/bench_profile_cng.hpp"
#include "../bench/bench_import.hpp"
#include <commdlg.h>
#include <array>
#include <chrono>
#include <future>
#include <stdexcept>
namespace lfc::desktop {
namespace {
struct File{HANDLE value=INVALID_HANDLE_VALUE;~File(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}};
std::vector<unsigned char> pick_certificate(HWND parent){
    std::array<wchar_t,32768> path{};
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=parent;
    dialog.lpstrFilter=L"Public LFC test certificate (*.der)\0*.der\0\0";
    dialog.lpstrFile=path.data();dialog.nMaxFile=static_cast<DWORD>(path.size());
    dialog.lpstrTitle=L"Select the public certificate exported by the LFC test server";
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_HIDEREADONLY;
    if(!GetOpenFileNameW(&dialog))return {};
    std::wstring name(path.data());if(name.size()<4||name[1]!=L':'||name[2]!=L'\\'||name.find(L':',2)!=std::wstring::npos)throw std::runtime_error("Local certificate required");
    wchar_t root[]={name[0],L':',L'\\',0};auto kind=GetDriveTypeW(root);
    if(kind!=DRIVE_FIXED&&kind!=DRIVE_REMOVABLE)throw std::runtime_error("Local certificate required");
    File file{CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    BY_HANDLE_FILE_INFORMATION info{};
    if(file.value==INVALID_HANDLE_VALUE||GetFileType(file.value)!=FILE_TYPE_DISK||!GetFileInformationByHandle(file.value,&info)
       ||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||info.nFileSizeHigh||info.nFileSizeLow<1||info.nFileSizeLow>4096)throw std::runtime_error("Invalid certificate");
    std::vector<unsigned char> bytes(info.nFileSizeLow);DWORD count=0;
    if(!ReadFile(file.value,bytes.data(),info.nFileSizeLow,&count,nullptr)||count!=info.nFileSizeLow)throw std::runtime_error("Certificate read failed");
    return bytes;
}
std::string read_ascii(HWND edit,int max){
    int length=GetWindowTextLengthW(edit);if(length<1||length>max)throw std::invalid_argument("Required field");
    std::wstring text(static_cast<std::size_t>(length+1),L'\0');GetWindowTextW(edit,text.data(),length+1);text.resize(static_cast<std::size_t>(length));
    struct Wipe{std::wstring& value;~Wipe(){SecureZeroMemory(value.data(),value.size()*sizeof(wchar_t));}}wipe{text};
    std::string result;for(auto c:text){if(c<33||c>126){account::erase(result);throw std::invalid_argument("Invalid input");}result+=static_cast<char>(c);}return result;
}
struct Dialog {
    HWND address{},fingerprint{},code{},choose{},cert_status{},status{},connect{},cancel{};
    std::vector<unsigned char> cert;
    std::future<std::shared_ptr<account::Session>> pending;
    std::shared_ptr<account::Session> result;
    bool busy=false,closing=false,done=false;
};
void controls(Dialog& d,bool enabled){for(auto h:{d.address,d.fingerprint,d.code,d.choose,d.connect})EnableWindow(h,enabled);}
constexpr wchar_t ClassName[]=L"LFC.Staff.AccountConnect.v1";
LRESULT CALLBACK proc(HWND w,UINT message,WPARAM wp,LPARAM lp){
    auto* d=reinterpret_cast<Dialog*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(message==WM_NCCREATE){d=static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(d));return TRUE;}
    if(!d)return DefWindowProcW(w,message,wp,lp);
    if(message==WM_CREATE){
        auto add=[&](const wchar_t* kind,const wchar_t* text,DWORD style,int x,int y,int width,int height,int id){
            auto hwnd=CreateWindowExW(0,kind,text,WS_VISIBLE|WS_CHILD|style,x,y,width,height,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            if(hwnd)SendMessageW(hwnd,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            return hwnd;
        };
        add(L"STATIC",L"Connect to one private LFC test server. No real account or payment.",0,14,12,620,26,0);
        add(L"STATIC",L"Server HTTPS address",0,14,42,620,22,0);
        d->address=add(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,14,65,620,26,301);
        d->choose=add(L"BUTTON",L"Select public test certificate (.der)",WS_TABSTOP,14,100,250,30,302);
        d->cert_status=add(L"STATIC",L"No certificate selected.",0,278,105,355,25,0);
        add(L"STATIC",L"Independent SHA-256 fingerprint from the server operator",0,14,142,620,22,0);
        d->fingerprint=add(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,14,167,620,26,303);
        add(L"STATIC",L"One-time staff pairing code (9-digit or long)",0,14,204,620,22,0);
        d->code=add(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_PASSWORD|ES_AUTOHSCROLL,14,229,620,26,304);
        d->connect=add(L"BUTTON",L"Connect securely",WS_TABSTOP|BS_DEFPUSHBUTTON,14,270,157,32,IDOK);
        d->cancel=add(L"BUTTON",L"Cancel",WS_TABSTOP,180,270,110,32,IDCANCEL);
        d->status=add(L"STATIC",L"Only a verified account session opens staff workspaces.",0,14,313,620,44,0);
        if(!d->address||!d->choose||!d->cert_status||!d->fingerprint||!d->code||!d->connect||!d->cancel||!d->status)return -1;
        SendMessageW(d->address,EM_SETLIMITTEXT,30,0);SendMessageW(d->fingerprint,EM_SETLIMITTEXT,64,0);SendMessageW(d->code,EM_SETLIMITTEXT,43,0);
        SetFocus(d->address);SetTimer(w,1,100,nullptr);return 0;
    }
    if(message==WM_COMMAND){
        if(LOWORD(wp)==IDCANCEL){if(d->busy){d->closing=true;SetWindowTextW(d->status,L"Closing after the bounded connection attempt.");}else DestroyWindow(w);return 0;}
        if(d->busy)return 0;
        if(LOWORD(wp)==302){
            try{auto selected=pick_certificate(w);if(!selected.empty()){d->cert=std::move(selected);SetWindowTextW(d->cert_status,L"Public certificate selected.");}}
            catch(...){d->cert.clear();SetWindowTextW(d->cert_status,L"Invalid certificate file.");}
            return 0;
        }
        if(LOWORD(wp)==IDOK){
            std::string code;
            try{
                if(d->cert.empty())throw std::runtime_error("Certificate required");
                auto address=read_ascii(d->address,30),fingerprint=read_ascii(d->fingerprint,64);code=read_ascii(d->code,43);
                // Verify the independent fingerprint and origin before sending any code.
                bench::CngProfile crypto;auto wire=std::make_shared<account::PinnedWire>(address,d->cert,fingerprint,crypto);
                if(!account::pairing_format(code))throw std::invalid_argument("Invalid code");
                SetWindowTextW(d->code,L"");controls(*d,false);d->busy=true;SetWindowTextW(d->status,L"Verifying HTTPS and pairing the staff account…");
                d->pending=std::async(std::launch::async,[wire,secret=std::move(code)]() mutable{
                    struct Wipe{std::string& value;~Wipe(){account::erase(value);}}wipe{secret};
                    auto session=account::Session::pair(wire,secret,bench::wall_seconds,bench::monotonic_millis);
                    if(!session->profile().lanes.contains("windows-logistics")){session->logout();throw std::runtime_error("Incomplete staff account profile");}
                    return session;
                });
            }catch(...){account::erase(code);SetWindowTextW(d->code,L"");d->busy=false;controls(*d,true);SetWindowTextW(d->status,L"Connection denied. Check the server address, certificate, independent fingerprint and one-time code.");}
            return 0;
        }
    }
    if(message==WM_TIMER&&d->busy&&d->pending.valid()&&d->pending.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        try{
            auto pair=d->pending.get();d->busy=false;
            if(d->closing){pair->logout();DestroyWindow(w);return 0;}
            d->result=std::move(pair);DestroyWindow(w);return 0;
        }catch(...){d->busy=false;if(d->closing){DestroyWindow(w);return 0;}controls(*d,true);SetWindowTextW(d->status,L"TLS or account verification failed. No staff workspace opened. Obtain a fresh code if needed.");}
        return 0;
    }
    if(message==WM_CLOSE){if(d->busy){d->closing=true;SetWindowTextW(d->status,L"Closing after the bounded connection attempt.");}else DestroyWindow(w);return 0;}
    if(message==WM_DESTROY){KillTimer(w,1);d->done=true;return 0;}
    return DefWindowProcW(w,message,wp,lp);
}
}
std::vector<unsigned char> select_test_certificate(HWND parent){return pick_certificate(parent);}
std::shared_ptr<account::Session> connect_account(HWND parent){
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=ClassName;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Account dialog unavailable");
    Dialog dialog;
    HWND window=CreateWindowExW(WS_EX_DLGMODALFRAME,ClassName,L"LFC Staff • secure test account",
        WS_CAPTION|WS_SYSMENU,CW_USEDEFAULT,CW_USEDEFAULT,666,398,parent,nullptr,wc.hInstance,&dialog);
    if(!window)throw std::runtime_error("Account dialog unavailable");
    if(parent)EnableWindow(parent,FALSE);
    ShowWindow(window,SW_SHOW);SetForegroundWindow(window);
    MSG msg{};int status=1;
    while(!dialog.done&&(status=GetMessageW(&msg,nullptr,0,0))>0)if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(IsWindow(window))DestroyWindow(window);
    if(dialog.pending.valid()){try{auto pair=dialog.pending.get();if(pair)pair->logout();}catch(...){}}
    if(parent){EnableWindow(parent,TRUE);SetActiveWindow(parent);}
    if(status==0)PostQuitMessage(static_cast<int>(msg.wParam));
    return dialog.result;
}
}
