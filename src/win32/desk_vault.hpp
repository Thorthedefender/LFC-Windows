#pragma once
#include "../offline/crypto.hpp"
#include "../api/session.hpp"
#include <memory>
namespace lfc::desktop {
// User-scoped Credential Manager storage for already DPAPI-sealed journal bytes.
// Intentionally separate from proof vault and venue offline cache.
std::unique_ptr<offline::DeviceStorage> desk_vault(const api::Scope&,std::string_view device);
}
