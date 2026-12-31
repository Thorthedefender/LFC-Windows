#include "../src/account/workspace_exit.hpp"
#include <cassert>
#include <iostream>
using namespace lfc::desktop;
int main(){
    // Successful explicit sign-out returns to a fresh launcher.
    WorkspaceExit exit;
    assert(exit.complete(true)==0);
    exit.request_signout();
    assert(exit.complete(true)==12);
    assert(exit.complete(false)==13);
    assert(return_to_launcher(12)&&return_to_launcher(13));
    // Closing the window wins even if logout is still in flight.
    exit.request_close();
    assert(exit.complete(true)==0&&exit.complete(false)==0);
    assert(!return_to_launcher(0)&&!return_to_launcher(2));
    WorkspaceExit automatic;
    assert(automatic.complete(false)==0); // Expiry/failure is not explicit sign-out.
    assert(!return_to_launcher(10)&&!return_to_launcher(11));
    std::cout<<"Windows logout navigation: navigation checks passed\n";
}
