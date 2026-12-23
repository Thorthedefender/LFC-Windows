#pragma once
#include "program.hpp"
#include "workspace_actions.hpp"
#include "workboard_workspace.hpp"
#include "shift_workspace.hpp"
#include "hr_workspace.hpp"
#include "hr_identity_workspace.hpp"
#include "attendance_workspace.hpp"
#include "department_workspace.hpp"
#include "role_workspace.hpp"
#include <optional>
#include <functional>

namespace lfc::api {
using ProgramChoice=TargetChoice;
// Read snapshots and selectable management targets are transient and scoped.
// They are navigation aids, never authorization. Owning provider rechecks writes.
class ProgramWorkspace final {
    ProgramVendor provider_;
    Context context_;
    HrWorkspace hr_;
    IdentityWorkspace identity_;
    AttendanceWorkspace attendance_;
    DepartmentWorkspace departments_;
    RoleWorkspace roles_;
    std::optional<WorkboardWorkspace> workboard_;
    std::optional<ShiftWorkspace> shifts_;
    std::optional<ProgramView> program_;
    std::optional<VendorView> vendors_;
    std::int64_t program_until_=0,vendor_until_=0;
public:
    ProgramWorkspace(ConsoleClient& provider,Context context,Transport* logistics=nullptr);
    static bool read_command(std::string_view);
    static bool selection_command(std::string_view);
    static bool pick_field(std::string_view command,std::size_t index);
    static bool revision_field(std::string_view command,std::size_t index);
    bool fresh(std::string_view command,std::int64_t now)const;
    void clear() noexcept;
    void clear_roles()noexcept{roles_.clear();}
    void clear_departments()noexcept{departments_.clear();}
    void clear_attendance()noexcept{attendance_.clear();}
    void expire(std::int64_t now)noexcept;
    std::string load(std::string_view command,std::string_view proof,const std::function<std::int64_t()>& clock);
    std::vector<ProgramChoice> choices(std::string_view command,std::size_t index,std::int64_t now,std::string_view selected={})const;
    std::string revision(std::string_view command,std::string_view selected,std::int64_t now)const;
    // Verify exact selected IDs against current projection and normalize revision.
    Object prepare(const WorkspaceAction&,std::vector<std::string> values,std::int64_t now)const;
    std::string review(const WorkspaceAction&,const Object&,std::int64_t now)const;
    std::string execute(WorkspaceActions&,const WorkspaceAction&,const Object&,DeskProof,const std::function<std::int64_t()>& clock);
};
}
