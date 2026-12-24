#include "window.hpp"
#include <algorithm>
#include <future>
#include "fixture_update_config.hpp"

namespace lfc::desktop {
namespace {
constexpr wchar_t CLASS_NAME[]=L"LFCStaffDesktop";
struct State {
    Application* app;
    HWND heading{},message{},workspace{},operations{},close{},update{},stage{};
    std::future<std::string> pending{};bool busy=false,closing=false;int connection=0;
    UINT dpi=96;
};

int px(int n,UINT dpi) {return MulDiv(n,static_cast<int>(dpi),96);}
HWND child(HWND parent,const wchar_t* type,const wchar_t* text,DWORD style,unsigned id=0) {
    return CreateWindowExW(0,type,text,WS_CHILD|WS_VISIBLE|style,0,0,0,0,parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
}

void layout(HWND window,State& s) {
    RECT rect{};GetClientRect(window,&rect);
    UINT width=static_cast<UINT>(std::max<LONG>(240,rect.right));
    UINT scale=std::clamp<UINT>(s.dpi*100U/96U,100,500);
    try{s.app->workspace().resize(std::min(width,16384U),scale);}catch(...){return;}
    const int gap=px(12,s.dpi),margin=px(20,s.dpi),height=px(38,s.dpi);
    int w=static_cast<int>(std::max<LONG>(1,rect.right-2*margin)),y=margin;
    MoveWindow(s.heading,margin,y,w,height,TRUE);y+=height+gap;
    MoveWindow(s.message,margin,y,w,2*height,TRUE);y+=2*height+gap;
    const bool compact=s.app->workspace().compact();
    int button=compact?w:std::max(1,(w-2*gap)/3);
    MoveWindow(s.workspace,margin,y,button,height,TRUE);
    MoveWindow(s.operations,compact?margin:margin+button+gap,compact?y+height+gap:y,button,height,TRUE);
    MoveWindow(s.close,compact?margin:margin+2*(button+gap),compact?y+2*(height+gap):y,button,height,TRUE);
    y+=compact?3*(height+gap):height+gap;MoveWindow(s.update,margin,y,std::max(1,(w-gap)/2),height,TRUE);
    MoveWindow(s.stage,margin+(w-gap)/2+gap,y,std::max(1,(w-gap)/2),height,TRUE);
}

LRESULT CALLBACK proc(HWND w,UINT message,WPARAM wp,LPARAM lp) {
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    switch(message) {
    case WM_NCCREATE:{
        auto* create=reinterpret_cast<CREATESTRUCTW*>(lp);
        s=static_cast<State*>(create->lpCreateParams);
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(s));return TRUE;}
    case WM_CREATE:
        if(!s)return -1;
        s->heading=child(w,L"STATIC",L"Louisiana Furry Convention — Staff",SS_LEFT);
        s->message=child(w,L"STATIC",L"Development preview. Verified staff session unavailable.",SS_LEFT);
        s->workspace=child(w,L"BUTTON",L"Staff account sign-in",WS_TABSTOP|BS_PUSHBUTTON,101);
        s->operations=child(w,L"BUTTON",L"Pair test account",WS_TABSTOP|BS_PUSHBUTTON,102);
        s->close=child(w,L"BUTTON",L"Close",WS_TABSTOP|BS_PUSHBUTTON,103);
        s->update=child(w,L"BUTTON",L"Check signed offer",WS_TABSTOP|BS_PUSHBUTTON,104);
        s->stage=child(w,L"BUTTON",L"Stage test EXE",WS_TABSTOP|BS_PUSHBUTTON,105);
        if(!s->heading||!s->message||!s->workspace||!s->operations||!s->close||!s->update||!s->stage)return -1;
        EnableWindow(s->workspace,TRUE);EnableWindow(s->operations,TRUE);
        SetFocus(s->close);layout(w,*s);SetTimer(w,1,100,nullptr);return 0;
    case WM_SIZE:if(s&&s->close)layout(w,*s);return 0;
    case WM_DPICHANGED:
        if(s){s->dpi=HIWORD(wp);auto* r=reinterpret_cast<RECT*>(lp);
            SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            layout(w,*s);}
        return 0;
    case WM_ACTIVATEAPP:
        if(s){try{auto& view=s->app->workspace();if(!wp&&view.state()==presentation::Lifecycle::active)view.suspend();
            else if(wp&&view.state()==presentation::Lifecycle::suspended)view.resume();}catch(...){}}
        return 0;
    case WM_TIMER:if(s&&s->busy&&s->pending.valid()&&s->pending.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        auto report=s->pending.get();s->busy=false;
        if(s->closing){DestroyWindow(w);return 0;}
        EnableWindow(s->workspace,TRUE);EnableWindow(s->operations,TRUE);EnableWindow(s->update,TRUE);EnableWindow(s->stage,TRUE);std::wstring text(report.begin(),report.end());MessageBoxW(w,text.c_str(),L"Signed test update offer",MB_OK|MB_ICONINFORMATION);
        return 0;}break;
    case WM_COMMAND:if((LOWORD(wp)==101||LOWORD(wp)==102)&&s&&!s->busy){s->connection=LOWORD(wp)==101?11:10;DestroyWindow(w);return 0;}if(LOWORD(wp)==103){if(s&&s->busy){s->closing=true;return 0;}DestroyWindow(w);return 0;}
        if(s&&(LOWORD(wp)==104||LOWORD(wp)==105)&&!s->busy){
            bool stage=LOWORD(wp)==105;
            if(stage&&MessageBoxW(w,L"Verify and stage the exact signed staff TEST EXE? It will not be run or installed.",L"Stage signed test package",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;
            s->busy=true;EnableWindow(s->workspace,FALSE);EnableWindow(s->operations,FALSE);EnableWindow(s->update,FALSE);EnableWindow(s->stage,FALSE);
            try{s->pending=std::async(std::launch::async,[stage]{try{return stage?lfc_fixture_update_stage():lfc_fixture_update_check();}catch(...){return std::string("No verified current test update offer. Installation disabled.");}});}catch(...){s->busy=false;EnableWindow(s->workspace,TRUE);EnableWindow(s->operations,TRUE);EnableWindow(s->update,TRUE);EnableWindow(s->stage,TRUE);MessageBoxW(w,L"Test update unavailable.",L"Update offer",MB_OK);}return 0;}break;
    case WM_CLOSE:if(s&&s->busy){s->closing=true;return 0;}break;
    case WM_DESTROY:KillTimer(w,1);if(s)s->app->close();PostQuitMessage(s?s->connection:0);return 0;
    default:break;
    }
    return DefWindowProcW(w,message,wp,lp);
}
}

int run_window(Application& app) {
    auto instance=GetModuleHandleW(nullptr);State state{&app};
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=CLASS_NAME;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW+1));
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return 2;
    HWND window=CreateWindowExW(WS_EX_CONTROLPARENT,CLASS_NAME,L"LFC Staff Workspace",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,800,480,nullptr,nullptr,instance,&state);
    if(!window)return 2;
    ShowWindow(window,SW_SHOW);UpdateWindow(window);
    MSG message{};
    for(;;){BOOL result=GetMessageW(&message,nullptr,0,0);if(result<=0)return result==0?static_cast<int>(message.wParam):2;
        if(!IsDialogMessageW(window,&message)){TranslateMessage(&message);DispatchMessageW(&message);}}
}
}
