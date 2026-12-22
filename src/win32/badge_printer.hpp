#pragma once
#include "window.hpp"
#include "../hardware/badge.hpp"
#include <functional>
namespace lfc::desktop {
/** Show native user printer picker; submit exactly one badge, never claim physical printing. */
bool print_badge(HWND owner,const hardware::BadgeLayout&,const std::function<bool()>& still_authorized);
}
