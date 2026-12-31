#pragma once
#include "console.hpp"
#include <optional>

namespace lfc::api {
bool canonical_program_time(std::string_view);
struct ProgramRoom {std::string id,name;std::int64_t capacity;bool operator==(const ProgramRoom&)const=default;};
struct PanelApplication {std::string id,title,state;std::int64_t minutes;bool operator==(const PanelApplication&)const=default;};
struct ProgramItem {std::string id,application,room,starts,ends,state;std::int64_t revision;bool operator==(const ProgramItem&)const=default;};
struct ProgramView {std::vector<ProgramRoom> rooms;std::vector<PanelApplication> applications;std::vector<ProgramItem> items;bool truncated;};
struct VendorApplication {std::string id,name,kind,review_state;std::optional<std::string> allocation;std::optional<std::int64_t> fee;bool operator==(const VendorApplication&)const=default;};
struct VendorView {std::vector<VendorApplication> applications;bool truncated;};
class ProgramVendor {
    ConsoleClient& client_;
    Scope scope_;
    std::string state(std::string_view,Object,std::string_view);
public:
    ProgramVendor(ConsoleClient& client,Scope scope):client_(client),scope_(std::move(scope)){}
    ProgramView program(std::string_view proof);
    VendorView vendors(std::string_view proof);
    std::string room(std::string id,std::string name,std::int64_t capacity,std::string_view proof);
    std::string panel_apply(std::string id,std::string title,std::string description,std::int64_t minutes,std::string_view proof);
    std::string panel_review(std::string id,bool approve,std::string_view proof);
    std::string panel_schedule(std::string id,std::string app,std::string room,std::string starts,std::string ends,std::string_view proof);
    std::string panel_publish(std::string id,std::int64_t revision,std::string_view proof);
    std::string panel_cancel(std::string id,std::int64_t revision,std::string_view proof);
    std::string vendor_pool(std::string id,std::string name,std::int64_t capacity,std::int64_t fee,std::string_view proof);
    std::string vendor_apply(std::string id,std::string pool,std::string name,std::string kind,std::int64_t booths,std::string_view proof);
    std::string vendor_review(std::string id,bool approve,std::string_view proof);
    std::string vendor_publish(std::string id,std::string_view proof);
    std::string vendor_cancel(std::string id,std::string_view proof);
};
}
