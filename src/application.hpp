#pragma once
#include "config.hpp"
#include "foundation/presentation.hpp"
#include <string>

namespace lfc::desktop {
class Application final {
    Config config_;
    presentation::StaffView view_;
public:
    explicit Application(Config config):config_(config){config_.validate();}
    std::string diagnostics() const;
    std::string_view title() const noexcept {return view_.accessible_title();}
    bool staff_available() const noexcept {return false;}
    void close() noexcept {view_.close();}
};
}
