#include "finance.hpp"
#include <stdexcept>

namespace lfc::api {
namespace {
const std::string& str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t num(const Object& o,const char* k){auto n=o.at(k).as<std::int64_t>();if(n<0||n>9007199254740991LL)throw std::runtime_error("Invalid financial value");return n;}
template<class T,class F> DeskResult<T> receipt(const Json& j,F decode){
    const auto& o=j.as<Object>();auto delivery=str(o,"delivery");auto r=o.find("result");
    if(delivery!="responded"&&delivery!="conflict"&&delivery!="pending"&&delivery!="unknown"&&delivery!="rejected")throw std::runtime_error("Invalid delivery");
    if(r==o.end())return {delivery,std::nullopt};
    if(delivery!="responded"||o.size()!=2)throw std::runtime_error("Invalid receipt");
    return {delivery,decode(r->second.as<Object>())};
}
}
std::optional<Reconciliation> Finance::report(DeskProof p){
    auto j=client_.invoke(scope_,"finance",{},p.staff,p.reg);const auto& o=j.as<Object>();
    if(str(o,"state")!="current")return std::nullopt;
    const auto& r=o.at("report").as<Object>();
    auto captured=num(r,"captured_minor"),refund=num(r,"refunded_minor"),net=num(r,"net_minor");
    if(str(r,"currency")!="USD"||refund>captured||net!=captured-refund)throw std::runtime_error("Inconsistent financial report");
    return Reconciliation{captured,refund,net,num(r,"payment_count"),num(r,"pending_count"),num(r,"mismatch_count"),num(r,"pending_refund_count"),str(r,"currency"),str(r,"as_of"),r.at("reconciled").as<bool>()};
}
DeskResult<std::string> Finance::status(std::string action,std::string id,Object fields,std::string operation,DeskProof p){return receipt<std::string>(client_.desk(scope_,action,id,fields,operation,p.staff,p.reg),[](const Object& o){return str(o,"status");});}
DeskResult<std::string> Finance::request_refund(std::string id,std::string payment,std::int64_t amount,std::string op,DeskProof p){if(amount<=0||amount>9007199254740991LL)throw std::invalid_argument("Invalid amount");return status("refund-request",id,{{"payment_id",Json{payment}},{"amount_minor",Json{amount}}},op,p);}
DeskResult<std::string> Finance::approve_refund(std::string id,std::string op,DeskProof p){return status("refund-approve",id,{},op,p);}
DeskResult<std::string> Finance::execute_refund(std::string id,std::string op,DeskProof p){return status("refund-execute",id,{},op,p);}
DeskResult<std::string> Finance::request_export(std::string id,std::string op,DeskProof p){return status("export-request",id,{},op,p);}
DeskResult<std::string> Finance::approve_export(std::string id,std::string op,DeskProof p){return status("export-approve",id,{},op,p);}
DeskResult<std::vector<RosterEntry>> Finance::export_once(std::string id,std::string op,DeskProof p){
    return receipt<std::vector<RosterEntry>>(client_.desk(scope_,"export",id,{},op,p.staff,p.reg),[&](const Object& o){
        if(str(o,"request_id")!=id)throw std::runtime_error("Wrong export");
        const auto& rows=o.at("attendees").as<Array>();if(rows.size()>100)throw std::runtime_error("Too many rows");
        std::vector<RosterEntry> result;for(const auto& v:rows){const auto& item=v.as<Object>();result.push_back({str(item,"attendee_id"),str(item,"display_name")});}return result;
    });
}
}
