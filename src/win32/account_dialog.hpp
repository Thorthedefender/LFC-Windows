#pragma once
#include "window.hpp"
#include "../account/session.hpp"
namespace lfc::desktop {
// Obtain one explicit test account session before constructing protected views.
std::shared_ptr<account::Session> connect_account(HWND parent);
}
