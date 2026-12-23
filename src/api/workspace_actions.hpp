#pragma once
#include "console.hpp"
#include "desk.hpp"
#include <optional>

namespace lfc::api {
enum class InputKind {text,integer,boolean,secret};
struct TargetChoice {std::string value,label;};
struct InputField {std::string name;InputKind kind;};
struct WorkspaceAction {
    std::string label,command,permission;
    std::vector<InputField> fields;
    bool reg;
};
const std::vector<WorkspaceAction>& actions();
bool allowed(const WorkspaceAction&,const Context&);
std::string_view workspace_category(std::string_view command);
Object parse_fields(const WorkspaceAction&,const std::vector<std::string>&);
std::string present(const Json&,std::size_t limit=60000);
/** Actual fixture UI controller uses the same exact reviewed provider API. */
class WorkspaceActions {
    ConsoleClient& console_;
    Transport& logistics_;
    Scope scope_;
public:
    WorkspaceActions(ConsoleClient& c,Transport& logistics,Scope s):console_(c),logistics_(logistics),scope_(std::move(s)){}
    Json invoke(const WorkspaceAction&,const Object&,DeskProof);
};
}
