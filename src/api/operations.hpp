#pragma once
#include "console.hpp"

namespace lfc::api {
struct Member {std::string id,role,state,actor;};
struct Shift {std::string id,department,name,starts,ends;std::int64_t capacity;};
struct Task {std::string id,title,state;std::int64_t revision;};
struct Notice {std::string id,title,body;};
struct Stock {std::string id,name;std::int64_t total,available;};
struct Dashboard {std::vector<Task> tasks;std::vector<Notice> announcements;std::vector<Stock> inventory;bool truncated;};
class Operations {
    ConsoleClient& console_;
    Transport& logistics_;
    Scope scope_;
    std::string route(std::string_view command) const;
    std::string change(std::string_view command,Object fields,std::string_view proof);
public:
    Operations(ConsoleClient&,Transport&,Scope);
    std::vector<Member> members(std::string_view proof);
    std::vector<Shift> shifts(std::string_view proof);
    std::string create_shift(const Shift&,std::string_view proof);
    std::string assign_shift(std::string shift,std::string member,std::string_view proof);
    Dashboard dashboard(std::string_view proof);
    std::string create_task(std::string id,std::string dept,std::string assignee,std::string title,std::string_view proof);
    std::string advance_task(std::string id,std::int64_t revision,std::string target,std::string_view proof);
    std::string create_stock(std::string id,std::string dept,std::string name,std::int64_t quantity,std::string_view proof);
    std::string checkout_stock(std::string loan,std::string item,std::string member,std::int64_t quantity,std::string_view proof);
    std::string return_stock(std::string loan,std::string_view proof);
    std::string publish_notice(std::string id,std::string title,std::string body,std::string_view proof);
    std::string retract_notice(std::string id,std::string_view proof);
};
}
