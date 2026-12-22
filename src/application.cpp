#include "application.hpp"

namespace lfc::desktop {
std::string Application::diagnostics() const {
    return "{\"service\":\"LFC-Windows\",\"version\":\""+std::string(version)+
        "\",\"foundation_version\":\""+std::string(foundation_version)+
        "\",\"profile\":\""+std::string(config_.profile)+
        "\",\"audience\":\"staff-only\",\"authenticated\":false,\"network\":\"disabled\"}";
}
}
