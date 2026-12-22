#pragma once
#include <stdexcept>
#include "../api/transport.hpp"
#include "../bench/bench_import.hpp"
namespace lfc::desktop {
class BenchTransport final:public api::Transport {
    std::shared_ptr<bench::BenchTls> session_;
    std::string role_;
public:
    BenchTransport(std::shared_ptr<bench::BenchTls> session,std::string role):session_(std::move(session)),role_(std::move(role)){
        if(!session_||session_->profile().audience!="staff-windows"||!session_->profile().ports.contains(role_))throw std::invalid_argument("Staff test profile denied");
    }
    std::string get(std::string_view path,std::string_view proof)override{
        return session_->request(role_,true,path,{},proof,{},bench::wall_seconds(),bench::monotonic_millis());
    }
    std::string post(std::string_view path,std::string_view body,std::string_view proof,std::string_view reg={})override{
        return session_->request(role_,false,path,body,proof,reg,bench::wall_seconds(),bench::monotonic_millis());
    }
};
}
