#pragma once
#include "config.hpp"
#include "workspace.hpp"
#include <string>

namespace lfc::desktop {
class Application final {
    Config config_;
    Workspace view_;
public:
    explicit Application(Config config):config_(config){config_.validate();}
    std::string diagnostics() const;
    std::string_view title() const noexcept {return view_.title();}
    bool staff_available() const noexcept {return false;}
    Workspace& workspace() noexcept {return view_;}
    void close() noexcept {view_.close();}
};
}
