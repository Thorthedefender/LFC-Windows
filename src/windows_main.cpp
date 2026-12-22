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
        return lfc::desktop::run_window(app);
    }catch(...){return 2;}
}
