#pragma once
#include "desk.hpp"

namespace lfc::api {
struct Reconciliation {
    std::int64_t captured,refunded,net,payment_count,pending_count,mismatch_count,pending_refund_count;
    std::string currency,as_of;
    bool reconciled;
};
struct RosterEntry {std::string attendee_id,display_name;};
class Finance {
    ConsoleClient& client_;
    Scope scope_;
    DeskResult<std::string> status(std::string action,std::string id,Object fields,std::string operation,DeskProof);
public:
    Finance(ConsoleClient& client,Scope scope):client_(client),scope_(std::move(scope)){}
    std::optional<Reconciliation> report(DeskProof);
    DeskResult<std::string> request_refund(std::string refund,std::string payment,std::int64_t cents,std::string operation,DeskProof);
    DeskResult<std::string> approve_refund(std::string refund,std::string operation,DeskProof);
    DeskResult<std::string> execute_refund(std::string refund,std::string operation,DeskProof);
    DeskResult<std::string> request_export(std::string request,std::string operation,DeskProof);
    DeskResult<std::string> approve_export(std::string request,std::string operation,DeskProof);
    DeskResult<std::vector<RosterEntry>> export_once(std::string request,std::string operation,DeskProof);
};
}
