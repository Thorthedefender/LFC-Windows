#include "win32/window.hpp"
#include "win32/fixture_workspace.hpp"
#include "fixture_update_config.hpp"
#include <iostream>

int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string_view(argv[1])=="--fixture"){lfc::desktop::Application app({"test"});return lfc::desktop::run_fixture_workspace(app,lfc::desktop::load_fixture(argv[2]));}
        if(argc==2&&std::string_view(argv[1])=="--check-update"){std::cout<<lfc_fixture_update_check()<<'\n';return 0;}
        if(argc>2)return 2;
        const std::string_view arg=argc==2?argv[1]:"local";
        if(arg!="test"&&arg!="local"&&arg!="--diagnostics")return 2;
        lfc::desktop::Application app({arg=="test"?"test":"local"});
        if(arg=="--diagnostics"){std::cout<<app.diagnostics()<<'\n';return 0;}
        if(arg=="test"||argc==1){
            int choice=MessageBoxW(nullptr,L"Connect to a signed private synthetic LFC staff test bench? Select its public profile and independently confirm the Pi fingerprint. No production access.",L"LFC Staff Test",MB_YESNO|MB_ICONQUESTION);
            if(choice==IDYES){
                try{auto profile=lfc::bench::import_profile(nullptr,"staff-windows");if(profile){lfc::desktop::Application test({"test"});return lfc::desktop::run_fixture_workspace(test,lfc::desktop::from_bench(std::move(profile)));}}
                catch(...){MessageBoxW(nullptr,L"Test profile denied or unavailable. No connection was made.",L"LFC Staff",MB_OK|MB_ICONERROR);}
            }
        }
        return lfc::desktop::run_window(app);
    }catch(...){return 2;}
}
