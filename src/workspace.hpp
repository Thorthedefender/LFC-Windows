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

class Workspace final {
    presentation::StaffView view_;
public:
    void resize(unsigned width,unsigned scale) {view_.resize(width,scale);}
    void suspend() {view_.suspend();}
    void resume() {view_.resume();}
    void close() noexcept {view_.close();}
    bool compact() const noexcept {return view_.compact();}
    bool route(presentation::Route target) noexcept {return view_.navigate(target);}
    presentation::Lifecycle state() const noexcept {return view_.state();}
    std::string_view title() const noexcept {return view_.accessible_title();}
    // This increment has no verified session provider. Navigation must remain unavailable.
    std::array<Control,3> controls() const noexcept {
        return {{{101,"Staff workspace",false},{102,"Operations",false},{103,"Close",view_.state()==presentation::Lifecycle::active}}};
    }
};
}
