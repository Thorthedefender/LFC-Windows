#pragma once
#include "desk.hpp"
#include "../offline/crypto.hpp"
#include <optional>
#include <functional>

namespace lfc::api {
struct ReplacementRecord {
    std::string badge,request,operation;
    std::int64_t prior_revision=0,completed_revision=0;
    bool operator==(const ReplacementRecord&)const=default;
    bool pending()const{return completed_revision==0;}
};
class ReplacementJournal final {
    offline::Crypto& crypto_;
    offline::DeviceStorage& storage_;
    std::string context_;
public:
    ReplacementJournal(offline::Crypto&,offline::DeviceStorage&,const Scope&,std::string actor,std::string device,std::string trust);
    std::optional<ReplacementRecord> load();
    void ensure(const ReplacementRecord&);
    void settle(const ReplacementRecord&,std::int64_t confirmed_revision);
};
struct DeskPrint {
    BadgePrintCredential badge;
    std::string label;
    std::int64_t expires_epoch;
};
// Validates canonical credential shape and provider-attested scope/revision/expiry.
// Admission is always decided by the owning service; this is not an Ed25519
// signature verifier and never claims local admission or offline authority.
std::int64_t provider_credential_expiry(const BadgePrintCredential&,const Scope&,std::int64_t now);
std::string describe_attendee(const AttendeeSummary&);
class DeskWorkspace final {
    RegistrationDesk desk_;
    Context context_;
    ReplacementJournal* journal_;
    bool journal_ready_=false;
    std::optional<AttendeeSummary> current_;
    std::optional<ReplacementRecord> pending_;
public:
    DeskWorkspace(ConsoleClient&,Context,ReplacementJournal*);
    bool valid(std::int64_t now)const;
    bool can_lookup(std::int64_t now)const;
    bool can_prepare(std::int64_t now)const;
    bool can_retry(std::int64_t now)const;
    bool journal_ready()const{return journal_ready_;}
    const std::optional<AttendeeSummary>& current()const{return current_;}
    const std::optional<ReplacementRecord>& pending()const{return pending_;}
    std::string pending_reference()const;
    AttendeeSummary lookup(std::string attendee,std::string operation,DeskProof,std::int64_t now);
    void prepare(std::string badge,std::string request,std::string operation,std::int64_t now);
    DeskPrint submit(DeskProof,const std::function<std::int64_t()>& clock);
    void clear_lookup(){current_.reset();}
};
}
