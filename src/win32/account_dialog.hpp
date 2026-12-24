#pragma once
#include "window.hpp"
#include "../account/session.hpp"
#include <vector>
namespace lfc::desktop {
// Obtain one explicit test account session before constructing protected views.
std::shared_ptr<account::Session> connect_account(HWND parent);
// Shared local-only public DER selection for the separate Staff account dialog.
std::vector<unsigned char> select_test_certificate(HWND parent);
}
