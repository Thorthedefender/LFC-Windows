#pragma once
#include "crypto.hpp"
#include "gateway.hpp"
#include <optional>

namespace lfc::offline {
struct PendingReceipt {std::string id,status,code;};
/** Offline cache contains only lease and resource fingerprint/index. Provider remains authoritative. */
class VenueQueue {
    Device device_;
    Crypto& crypto_;
    DeviceStorage& storage_;
    api::Object root_;
    std::string aad() const;
    void validate() const;
    void commit(api::Object state);
    PendingReceipt receipt(const api::Json&) const;
public:
    VenueQueue(Device,Crypto&,DeviceStorage&);
    void create(const api::Json& provider_projection,std::int64_t now);
    void load();
    std::optional<PendingReceipt> scan(std::string_view credential,std::string operation,std::int64_t now);
    std::size_t sync(Gateway&,api::DeskProof);
    std::size_t pending() const;
    void mark_revoked();
};
}
