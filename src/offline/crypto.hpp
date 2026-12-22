#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <filesystem>
#include <cstdint>
namespace lfc::offline {
class Crypto {
public:
    virtual ~Crypto()=default;
    virtual std::string seal(std::string_view plain,std::string_view context)=0;
    virtual std::string open(std::string_view sealed,std::string_view context)=0;
    virtual std::string digest(std::string_view value)=0;
};
class DeviceStorage {
public:
    virtual ~DeviceStorage()=default;
    virtual bool exists()=0;
    virtual std::string read()=0;
    virtual void write(std::string_view bytes)=0;
};
class FileStorage final:public DeviceStorage {
    std::filesystem::path path_;
    std::intptr_t lock_=-1;
public:
    explicit FileStorage(std::filesystem::path path);
    ~FileStorage() override;
    FileStorage(const FileStorage&)=delete;
    FileStorage& operator=(const FileStorage&)=delete;
    bool exists() override;
    std::string read() override;
    void write(std::string_view bytes) override;
};
class OpenSslCrypto final:public Crypto {
    std::vector<unsigned char> key_;
public:
    explicit OpenSslCrypto(std::vector<unsigned char> key);
    ~OpenSslCrypto() override;
    std::string seal(std::string_view plain,std::string_view context) override;
    std::string open(std::string_view sealed,std::string_view context) override;
    std::string digest(std::string_view value) override;
};
class DpapiCrypto final:public Crypto {
public:
    std::string seal(std::string_view plain,std::string_view context) override;
    std::string open(std::string_view sealed,std::string_view context) override;
    std::string digest(std::string_view value) override;
};
}
