#pragma once
#include "../api/transport.hpp"
#include <string>

namespace lfc::desktop {
class WinHttpTransport final:public api::Transport {
    std::wstring host_;unsigned short port_;
public:
    explicit WinHttpTransport(std::string origin);
    std::string post(std::string_view path,std::string_view body,std::string_view proof,std::string_view reg={}) override;
};
}
