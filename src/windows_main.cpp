#include "win32/window.hpp"
#include <iostream>

int main(int argc,char** argv) {
    try {
        if(argc>2)return 2;
        const std::string_view arg=argc==2?argv[1]:"local";
        if(arg!="test"&&arg!="local"&&arg!="--diagnostics")return 2;
        lfc::desktop::Application app({arg=="test"?"test":"local"});
        if(arg=="--diagnostics"){std::cout<<app.diagnostics()<<'\n';return 0;}
        return lfc::desktop::run_window(app);
    }catch(...){return 2;}
}
