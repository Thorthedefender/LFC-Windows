#include "crypto.hpp"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <memory>
#include <stdexcept>

namespace lfc::offline {
namespace {
using Context=std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)>;
void check(int result){if(result!=1)throw std::runtime_error("Protected device storage unavailable");}
const unsigned char* bytes(std::string_view v){return reinterpret_cast<const unsigned char*>(v.data());}
}
OpenSslCrypto::OpenSslCrypto(std::vector<unsigned char> key):key_(std::move(key)){if(key_.size()!=32)throw std::invalid_argument("Invalid fixture key");}
OpenSslCrypto::~OpenSslCrypto(){OPENSSL_cleanse(key_.data(),key_.size());}
std::string OpenSslCrypto::seal(std::string_view plain,std::string_view aad){
    if(plain.empty()||plain.size()>262144||aad.empty()||aad.size()>512)throw std::invalid_argument("Invalid envelope");
    Context c(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);if(!c)throw std::runtime_error("Cipher unavailable");
    unsigned char nonce[12],tag[16];check(RAND_bytes(nonce,sizeof(nonce)));
    check(EVP_EncryptInit_ex(c.get(),EVP_aes_256_gcm(),nullptr,key_.data(),nonce));
    int n=0,total=0;check(EVP_EncryptUpdate(c.get(),nullptr,&n,bytes(aad),static_cast<int>(aad.size())));
    std::string out(plain.size()+16,'\0');check(EVP_EncryptUpdate(c.get(),reinterpret_cast<unsigned char*>(out.data()),&n,bytes(plain),static_cast<int>(plain.size())));total=n;
    check(EVP_EncryptFinal_ex(c.get(),reinterpret_cast<unsigned char*>(out.data()+total),&n));total+=n;out.resize(static_cast<std::size_t>(total));
    check(EVP_CIPHER_CTX_ctrl(c.get(),EVP_CTRL_GCM_GET_TAG,sizeof(tag),tag));
    return std::string("LFCG1")+std::string(reinterpret_cast<char*>(nonce),sizeof(nonce))+out+std::string(reinterpret_cast<char*>(tag),sizeof(tag));
}
std::string OpenSslCrypto::open(std::string_view sealed,std::string_view aad){
    if(sealed.size()<=33||sealed.size()>262177||!sealed.starts_with("LFCG1")||aad.empty()||aad.size()>512)throw std::invalid_argument("Invalid envelope");
    Context c(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);if(!c)throw std::runtime_error("Cipher unavailable");
    check(EVP_DecryptInit_ex(c.get(),EVP_aes_256_gcm(),nullptr,key_.data(),bytes(sealed.substr(5,12))));
    int n=0,total=0;check(EVP_DecryptUpdate(c.get(),nullptr,&n,bytes(aad),static_cast<int>(aad.size())));
    auto cipher=sealed.substr(17,sealed.size()-33);std::string out(cipher.size()+16,'\0');
    check(EVP_DecryptUpdate(c.get(),reinterpret_cast<unsigned char*>(out.data()),&n,bytes(cipher),static_cast<int>(cipher.size())));total=n;
    check(EVP_CIPHER_CTX_ctrl(c.get(),EVP_CTRL_GCM_SET_TAG,16,const_cast<unsigned char*>(bytes(sealed.substr(sealed.size()-16)))));
    if(EVP_DecryptFinal_ex(c.get(),reinterpret_cast<unsigned char*>(out.data()+total),&n)!=1){OPENSSL_cleanse(out.data(),out.size());throw std::runtime_error("Device cache integrity denied");}
    total+=n;out.resize(static_cast<std::size_t>(total));return out;
}
std::string OpenSslCrypto::digest(std::string_view v){
    unsigned char out[32];unsigned int n=0;check(EVP_Digest(v.data(),v.size(),out,&n,EVP_sha256(),nullptr));if(n!=32)throw std::runtime_error("Digest unavailable");
    static const char hex[]="0123456789abcdef";std::string result;for(auto b:out){result+=hex[b>>4];result+=hex[b&15];}return result;
}
}
