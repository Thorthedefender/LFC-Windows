#include "application.hpp"
#include <iostream>

int main(int argc,char** argv) {
    try {
        if(argc>2)return 2;
        lfc::desktop::Application app({argc==2?std::string_view(argv[1]):"local"});
        std::cout<<app.diagnostics()<<'\n';
        return 0;
    } catch(const std::exception&) {
        std::cerr<<"Invalid development configuration\n";
        return 2;
    }
}
