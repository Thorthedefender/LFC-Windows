#pragma once
#include "../api/session.hpp"
#include <functional>
#include <memory>
#include <mutex>
#include <set>

namespace lfc::account {
// Wire is implemented by a fixed-origin, independently pinned TLS adapter.
class Wire {
public:
    virtual ~Wire()=default;
    virtual std::string request(bool get,std::string_view path,std::string_view body,std::string_view bearer)=0;
    virtual std::string trust_fingerprint()const{return {};}
};
using Clock=std::function<std::int64_t()>;
struct Profile {
    api::Scope scope;
    std::string actor,device,badge_key,trust_fingerprint;
    std::set<std::string> lanes;
    std::int64_t expires=0,fixture_epoch=0;
    bool paired_available()const noexcept{return lanes.contains("windows-offline")&&!device.empty()&&badge_key.size()==64&&trust_fingerprint.size()==64;}
};
inline constexpr std::string_view bound_proof="gateway-account-bound";
class Session final {
    std::shared_ptr<Wire> wire_;
    Clock wall_,tick_;
    Profile profile_;
    std::mutex mutex_,request_mutex_;
    std::string token_;
    std::int64_t last_wall_=0,last_tick_=0,deadline_=0,fixture_tick_=0;
    Session(std::shared_ptr<Wire>,Clock,Clock);
    bool active_locked();
    void exchange(std::string_view);
public:
    ~Session();
    Session(const Session&)=delete;
    Session& operator=(const Session&)=delete;
    static std::shared_ptr<Session> pair(std::shared_ptr<Wire>,std::string_view code,Clock wall,Clock tick);
    const Profile& profile()const noexcept{return profile_;}
    bool active();
    std::int64_t fixture_clock();
    bool logout()noexcept; // local proof cleared even if network delivery fails
    std::string provider(std::string_view role,bool get,std::string_view path,std::string_view body,
                         std::string_view staff,std::string_view registration={});
};
// Existing typed desktop clients use a local marker, never raw provider proofs.
// The only actual credential transmitted is the session's private gateway token.
class Transport final:public api::Transport {
    std::shared_ptr<Session> session_;
    std::string role_;
public:
    Transport(std::shared_ptr<Session>,std::string role);
    std::string get(std::string_view path,std::string_view proof)override;
    std::string post(std::string_view path,std::string_view body,std::string_view proof,std::string_view registration={})override;
};
bool proof_format(std::string_view)noexcept;
bool pairing_format(std::string_view)noexcept;
void erase(std::string&)noexcept;
}
