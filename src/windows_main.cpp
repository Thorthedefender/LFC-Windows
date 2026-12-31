#include "win32/window.hpp"
#include "win32/fixture_workspace.hpp"
#include "win32/account_dialog.hpp"
#include "win32/local_staff_dialog.hpp"
#include "account/workspace_exit.hpp"
#include "fixture_update_config.hpp"
#include <iostream>

namespace {
// Called only after the old workspace and account session have been destroyed.
bool show_account_exit(int status) {
    if(!lfc::desktop::return_to_launcher(status))return false;
    MessageBoxW(nullptr,status==12
        ?L"Signed out. Pair a new test account to continue."
        :L"Local access cleared. Server logout unconfirmed; bounded expiry still applies. Pair a new test account to continue.",
        L"LFC Staff",MB_OK|(status==12?MB_ICONINFORMATION:MB_ICONWARNING));
    return true;
}
}

int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string_view(argv[1])=="--fixture"){lfc::desktop::Application app({"test"});return lfc::desktop::run_fixture_workspace(app,lfc::desktop::load_fixture(argv[2]));}
        if(argc==2&&std::string_view(argv[1])=="--check-update"){std::cout<<lfc_fixture_update_check()<<'\n';return 0;}
        if(argc>2)return 2;
        const std::string_view arg=argc==2?argv[1]:"local";
        if(arg!="test"&&arg!="local"&&arg!="--diagnostics"&&arg!="--legacy-profile"&&arg!="--local-account")return 2;
        lfc::desktop::Application app({arg=="test"?"test":"local"});
        if(arg=="--diagnostics"){std::cout<<app.diagnostics()<<'\n';return 0;}
        if(arg=="--local-account"){lfc::desktop::open_local_staff_account();return 0;}
        if(arg=="test"){
            try{auto account=lfc::desktop::connect_account(nullptr);if(account){lfc::desktop::Application test({"test"});auto status=lfc::desktop::run_fixture_workspace(test,lfc::desktop::from_account(std::move(account)));if(!show_account_exit(status))return status;}}
            catch(...){MessageBoxW(nullptr,L"Test account connection unavailable. No staff workspace was opened.",L"LFC Staff",MB_OK|MB_ICONERROR);}
        }
        if(arg=="--legacy-profile"){
            int choice=MessageBoxW(nullptr,L"Connect to a signed private synthetic LFC staff test bench? Select its public profile and independently confirm the Pi fingerprint. No production access.",L"LFC Staff Test",MB_YESNO|MB_ICONQUESTION);
            if(choice==IDYES){
                try{auto profile=lfc::bench::import_profile(nullptr,"staff-windows");if(profile){lfc::desktop::Application test({"test"});return lfc::desktop::run_fixture_workspace(test,lfc::desktop::from_bench(std::move(profile)));}}
                catch(...){MessageBoxW(nullptr,L"Test profile denied or unavailable. No connection was made.",L"LFC Staff",MB_OK|MB_ICONERROR);}
            }
        }
        for(;;){
            lfc::desktop::Application local({"local"});
            auto status=lfc::desktop::run_window(local);
            if(status==11){try{lfc::desktop::open_local_staff_account();}catch(...){MessageBoxW(nullptr,L"Invited Staff account unavailable.",L"LFC Staff",MB_OK|MB_ICONERROR);}continue;}
            if(status!=10)return status;
            try{auto account=lfc::desktop::connect_account(nullptr);if(account){lfc::desktop::Application test({"test"});auto status=lfc::desktop::run_fixture_workspace(test,lfc::desktop::from_account(std::move(account)));if(!show_account_exit(status))return status;}}
            catch(...){MessageBoxW(nullptr,L"Test account connection unavailable. No staff workspace was opened.",L"LFC Staff",MB_OK|MB_ICONERROR);}
        }
    }catch(...){return 2;}
}
