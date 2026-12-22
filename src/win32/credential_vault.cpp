#include "window.hpp"
#include "credential_vault.hpp"
#include "../api/transport.hpp"
#include <wincred.h>
#include <stdexcept>
#include <memory>

namespace lfc::desktop {
namespace {
std::wstring target_key(std::wstring_view suffix){
    if(suffix.empty()||suffix.size()>128||suffix.find(L'\0')!=std::wstring_view::npos)throw std::invalid_argument("Invalid credential label");
    return L"LFC/Staff/"+std::wstring(suffix);
}
struct Free {void operator()(CREDENTIALW* p)const noexcept {if(p){if(p->CredentialBlob&&p->CredentialBlobSize)SecureZeroMemory(p->CredentialBlob,p->CredentialBlobSize);CredFree(p);}}};
}
void CredentialVault::save(std::wstring_view label,std::string_view proof){
    if(!api::safe_proof(proof))throw std::invalid_argument("Invalid proof");
    auto target=target_key(label);
    CREDENTIALW value{};value.Type=CRED_TYPE_GENERIC;value.TargetName=target.data();
    value.CredentialBlobSize=static_cast<DWORD>(proof.size());value.CredentialBlob=reinterpret_cast<LPBYTE>(const_cast<char*>(proof.data()));
    value.Persist=CRED_PERSIST_LOCAL_MACHINE;
    if(!CredWriteW(&value,0))throw std::runtime_error("Secure credential save failed");
}
std::string CredentialVault::load(std::wstring_view label){
    auto target=target_key(label);PCREDENTIALW raw=nullptr;
    if(!CredReadW(target.c_str(),CRED_TYPE_GENERIC,0,&raw))throw std::runtime_error("Secure credential unavailable");
    std::unique_ptr<CREDENTIALW,Free> value(raw);
    if(!value||!value->CredentialBlob||value->CredentialBlobSize>4096)throw std::runtime_error("Invalid stored credential");
    std::string result(reinterpret_cast<char*>(value->CredentialBlob),value->CredentialBlobSize);
    if(!api::safe_proof(result))throw std::runtime_error("Invalid stored credential");
    return result;
}
void CredentialVault::remove(std::wstring_view label){
    auto target=target_key(label);
    if(!CredDeleteW(target.c_str(),CRED_TYPE_GENERIC,0)&&GetLastError()!=ERROR_NOT_FOUND)throw std::runtime_error("Credential removal failed");
}
}
