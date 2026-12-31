#pragma once
namespace lfc::desktop {
// Only an explicit account sign-out returns to the unauthenticated launcher.
// A window close wins while logout is pending; expiry and failures stay closed.
class WorkspaceExit {
    bool signout_=false;
public:
    void request_signout() noexcept { signout_=true; }
    void request_close() noexcept { signout_=false; }
    int complete(bool remote_confirmed) const noexcept {
        return signout_ ? (remote_confirmed ? 12 : 13) : 0;
    }
};
inline constexpr bool return_to_launcher(int status) noexcept {
    return status==12 || status==13;
}
}
