#pragma once
#include <stdexcept>
#include <string_view>

namespace lfc::desktop {
struct Config {
    std::string_view profile{"local"};
    void validate() const {
        if (profile!="local" && profile!="test")
            throw std::invalid_argument("Development configuration only");
    }
};
inline constexpr std::string_view version="0.1.0-dev.29";
inline constexpr std::string_view foundation_version="0.1.0-dev.18";
}
