#pragma once
#include "foundation/presentation.hpp"
#include <array>
#include <string_view>

namespace lfc::desktop {
struct Control {
    unsigned id;
    std::string_view label;
    bool enabled;
};

class SessionController;
class Workspace final {
    friend class SessionController;
    presentation::StaffView view_;
    void set_verified_availability(bool state){view_.availability(state);}
public:
    void resize(unsigned width,unsigned scale) {view_.resize(width,scale);}
    void suspend() {view_.suspend();}
    void resume() {view_.resume();}
    void close() noexcept {view_.close();}
    bool compact() const noexcept {return view_.compact();}
    bool route(presentation::Route target) noexcept {return view_.navigate(target);}
    presentation::Lifecycle state() const noexcept {return view_.state();}
    std::string_view title() const noexcept {return view_.accessible_title();}
    // Only SessionController refreshes availability from actual owning provider evidence.
    std::array<Control,3> controls() const noexcept {
        bool available=view_.route()!=presentation::Route::none;
        return {{{101,"Staff workspace",available},{102,"Operations",available},{103,"Close",view_.state()==presentation::Lifecycle::active}}};
    }
};
}
