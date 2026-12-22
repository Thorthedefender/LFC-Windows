#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincred.h>
#include "desk_vault.hpp"
#include <optional>
#include <regex>
#include <stdexcept>
namespace lfc::desktop {
namespace {
[[noreturn]] void fail(){throw std::runtime_error("Protected badge replacement journal unavailable");}
bool id(std::string_view value){static const std::regex r("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");return std::regex_match(value.begin(),value.end(),r);}
struct Credential {PCREDENTIALW value=nullptr;~Credential(){if(value){if(value->CredentialBlob)SecureZeroMemory(value->CredentialBlob,value->CredentialBlobSize);CredFree(value);}}};
struct Mutex {
    HANDLE handle=nullptr;bool held=false;
    explicit Mutex(const std::wstring& name){handle=CreateMutexW(nullptr,FALSE,name.c_str());if(!handle)fail();
        auto result=WaitForSingleObject(handle,0);held=result==WAIT_OBJECT_0||result==WAIT_ABANDONED;
        if(!held){CloseHandle(handle);handle=nullptr;fail();}}
    ~Mutex(){if(handle){if(held)ReleaseMutex(handle);CloseHandle(handle);}}
};
class Store final:public offline::DeviceStorage {
    std::wstring key_,lock_;
    std::optional<std::string> observed_;
    bool initialized_=false;
    std::optional<std::string> read_slot()const{
        Credential c;
        if(!CredReadW(key_.c_str(),CRED_TYPE_GENERIC,0,&c.value)){if(GetLastError()==ERROR_NOT_FOUND)return std::nullopt;fail();}
        if(!c.value->CredentialBlob||!c.value->CredentialBlobSize||c.value->CredentialBlobSize>CRED_MAX_CREDENTIAL_BLOB_SIZE)fail();
        return std::string(reinterpret_cast<const char*>(c.value->CredentialBlob),c.value->CredentialBlobSize);
    }
public:
    Store(const api::Scope& scope,std::string_view device){
        if(!id(scope.org)||!id(scope.event)||!id(device))fail();
        auto key="LFC/Staff/BadgeReplacement/v1/"+scope.org+"/"+scope.event+"/"+std::string(device);
        key_.assign(key.begin(),key.end());
        // Global namespace is shared across desktop sessions on this PC. No
        // process can replace a pending record based on a stale observation.
        auto lock="Global\\LFC-Staff-BadgeReplacement-"+scope.org+"-"+scope.event+"-"+std::string(device);
        lock_.assign(lock.begin(),lock.end());
    }
    bool exists()override{observed_=read_slot();initialized_=true;return observed_.has_value();}
    std::string read()override{observed_=read_slot();initialized_=true;if(!observed_)fail();return *observed_;}
    void write(std::string_view sealed)override{
        if(!initialized_||sealed.empty()||sealed.size()>CRED_MAX_CREDENTIAL_BLOB_SIZE)fail();
        Mutex lock(lock_);if(read_slot()!=observed_)fail();
        CREDENTIALW c{};c.Type=CRED_TYPE_GENERIC;c.TargetName=key_.data();c.Persist=CRED_PERSIST_LOCAL_MACHINE;
        c.CredentialBlob=reinterpret_cast<LPBYTE>(const_cast<char*>(sealed.data()));c.CredentialBlobSize=static_cast<DWORD>(sealed.size());
        if(!CredWriteW(&c,0))fail();
        auto verified=read_slot();if(!verified||*verified!=sealed)fail();
        observed_=std::move(verified);
    }
};
}
std::unique_ptr<offline::DeviceStorage> desk_vault(const api::Scope& scope,std::string_view device){return std::make_unique<Store>(scope,device);}
}
