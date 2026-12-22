// Native Win32 scaffold. No network, authentication or credential persistence.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "application.hpp"
#include <iostream>

namespace {
constexpr wchar_t CLASS_NAME[]=L"LFCStaffDesktop";
LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    switch(message) {
    case WM_CREATE:
        CreateWindowExW(0,L"STATIC",L"Louisiana Furry Convention — Staff",WS_CHILD|WS_VISIBLE,
            20,20,500,30,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        CreateWindowExW(0,L"STATIC",L"Development preview. Authentication unavailable.",WS_CHILD|WS_VISIBLE,
            20,65,500,30,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    default:return DefWindowProcW(window,message,wp,lp);
    }
}
}

int main(int argc,char** argv) {
    try {
        lfc::desktop::Application app({argc==2 && std::string_view(argv[1])=="test"?"test":"local"});
        if(argc==2 && std::string_view(argv[1])=="--diagnostics") {std::cout<<app.diagnostics()<<'\n';return 0;}
        if(argc>2 || (argc==2 && std::string_view(argv[1])!="test" && std::string_view(argv[1])!="local"))return 2;
        auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};wc.lpfnWndProc=window_proc;wc.hInstance=instance;wc.lpszClassName=CLASS_NAME;
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW+1));
        if(!RegisterClassW(&wc))return 2;
        HWND window=CreateWindowExW(0,CLASS_NAME,L"LFC Staff Workspace",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,640,320,nullptr,nullptr,instance,nullptr);
        if(!window)return 2;
        ShowWindow(window,SW_SHOW);UpdateWindow(window);
        MSG message{};
        for(;;) {
            const BOOL result=GetMessageW(&message,nullptr,0,0);
            if(result<=0){app.close();return result==0?0:2;}
            TranslateMessage(&message);DispatchMessageW(&message);
        }
    } catch(...) {return 2;}
}
