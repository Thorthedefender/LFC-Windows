#pragma once
#include "../api/desk.hpp"
#include <optional>
#include <vector>

namespace lfc::hardware {
/** QR pixels are generated from owning Reg's signed credential, never mint credentials here. */
struct BadgeLayout {
    std::string label;
    std::int64_t revision;
    int modules;
    std::vector<unsigned char> black;
    bool dark(int x,int y) const;
};
BadgeLayout layout_badge(const api::BadgePrintCredential&,std::string label);
std::vector<unsigned char> raster(const BadgeLayout&,int scale);
/** Keyboard-wedge scanner capture. Enter completes; controls/oversize clear and reject. */
class ScanInput {
    std::string buffer_;
    bool rejected_=false;
public:
    std::optional<std::string> feed(char c);
    void clear() noexcept;
};
}
