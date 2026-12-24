#pragma once
#include "session.hpp"
#include "../api/json.hpp"
#include "../api/operations.hpp"
#include <vector>

namespace lfc::account {
// Separate memory-only Staff credentials; never a paired account Transport.
struct LocalStaffProfile {
    api::Scope scope;
    std::string actor,handle,role;
    std::set<std::string> hints;
    std::int64_t expires=0;
};
struct LocalShiftView {
    std::vector<api::Shift> rows;
    bool limited=false;
};
struct LocalShiftRequest {std::string id,state;};

class LocalStaff final {
    std::shared_ptr<Wire> wire_;
    Clock wall_,tick_;
    LocalStaffProfile profile_;
    std::mutex mutex_;
    std::string token_;
    std::int64_t wall_last_=0,tick_last_=0,deadline_=0;
    LocalStaff(std::shared_ptr<Wire>,Clock,Clock);
    bool active_locked();
    api::Json call(std::string_view route,api::Object fields={},bool unauth=false,bool get=false,bool recovery=false);
    void recovery_status();
    void status();
    void accept(api::Object&,bool initial);
    void verify_locked();
    LocalShiftView shifts_locked();
    bool logout_locked()noexcept;
public:
    ~LocalStaff();
    LocalStaff(const LocalStaff&)=delete;
    LocalStaff& operator=(const LocalStaff&)=delete;
    static std::shared_ptr<LocalStaff> login(std::shared_ptr<Wire>,std::string handle,std::string password,std::string otp,Clock wall,Clock tick);
    std::string issue_recovery(std::string current,std::string otp);
    static void recover(std::shared_ptr<Wire>,std::string handle,std::string recovery_code,std::string next,std::string otp,Clock wall,Clock tick);
    bool active();
    LocalStaffProfile profile();
    bool shift_access();
    void verify();
    LocalShiftView shifts();
    LocalShiftRequest apply(const api::Shift& selected);
    void change_password(std::string current,std::string next,std::string otp);
    bool logout()noexcept;
};
}
