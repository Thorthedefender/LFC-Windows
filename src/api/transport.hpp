#pragma once
#include <string>
#include <string_view>

namespace lfc::api {
class Transport {
public:
    virtual ~Transport()=default;
    virtual std::string get(std::string_view relative_path,std::string_view staff_proof)=0;
    virtual std::string post(std::string_view relative_path,std::string_view body,std::string_view staff_proof,std::string_view reg_proof={})=0;
};

// Portable test transport uses system libcurl with verified TLS; native adapter is WinHTTP.
class CurlTransport final:public Transport {
    std::string origin_,ca_;
    std::string request(bool get,std::string_view path,std::string_view body,std::string_view staff,std::string_view reg);
public:
    CurlTransport(std::string origin,std::string ca);
    std::string get(std::string_view path,std::string_view staff) override;
    std::string post(std::string_view relative_path,std::string_view body,std::string_view staff_proof,std::string_view reg_proof={}) override;
};
bool safe_proof(std::string_view);
bool safe_path(std::string_view);
bool local_origin(std::string_view);
}
