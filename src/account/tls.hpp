#pragma once
#include "session.hpp"
#include "../bench/bench_profile.hpp"
namespace lfc::account {
// Exact public DER from the operator plus separately obtained SHA-256.
// No OS trust-store edits, redirect, proxy, certificate skip or fallback.
class PinnedWire final:public Wire {
    const std::string origin_,ca_,spki_,fingerprint_;
public:
    PinnedWire(std::string origin,std::span<const unsigned char> certificate,std::string_view fingerprint,
               const bench::ProfileCrypto&,bool loopback_test=false);
    std::string trust_fingerprint()const override{return fingerprint_;}
    std::string request(bool get,std::string_view path,std::string_view body,std::string_view bearer)override;
};
}
