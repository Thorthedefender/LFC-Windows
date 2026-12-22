#pragma once
#include <string>
#include <string_view>
namespace lfc::desktop {
/** Native Windows user-bound generic credential adapter; never called by preview. */
class CredentialVault final {
public:
    static void save(std::wstring_view target,std::string_view proof);
    static std::string load(std::wstring_view target);
    static void remove(std::wstring_view target);
};
}
