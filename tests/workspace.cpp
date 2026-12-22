#include "workspace.hpp"
#include <cassert>

int main(){
    lfc::desktop::Workspace view;
    using lfc::presentation::Route;
    using lfc::presentation::Lifecycle;
    assert(!view.route(Route::workspace));assert(!view.route(Route::operations));
    assert(view.title()=="Workspace unavailable");
    assert(!view.controls()[0].enabled&&!view.controls()[1].enabled&&view.controls()[2].enabled);
    view.resize(360,100);assert(view.compact());
    view.resize(1400,100);assert(!view.compact());
    view.resize(1200,200);assert(view.compact());
    view.suspend();assert(view.state()==Lifecycle::suspended&&!view.route(Route::workspace));
    view.resume();assert(!view.route(Route::operations));
    view.close();assert(view.state()==Lifecycle::closed&&!view.controls()[2].enabled);
}
