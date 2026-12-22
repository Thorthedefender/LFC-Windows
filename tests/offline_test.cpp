#include "offline/queue.hpp"
#include "api/session.hpp"
#include <cassert>
#include <fstream>
#include <sstream>
#include <filesystem>
using namespace lfc::api;
using namespace lfc::offline;
std::string read_file(const char* p){std::ifstream f(p,std::ios::binary);std::ostringstream out;out<<f.rdbuf();return out.str();}
class LostReply final:public Transport {
    Transport& remote_;
public:
    explicit LostReply(Transport& t):remote_(t){}
    std::string get(std::string_view p,std::string_view s)override{return remote_.get(p,s);}
    std::string post(std::string_view path,std::string_view body,std::string_view staff,std::string_view reg)override{
        auto result=remote_.post(path,body,staff,reg);
        if(path.ends_with("/sync"))throw std::runtime_error("Synthetic lost response");
        return result;
    }
};
int main(int argc,char** argv){
    assert(argc==12);
    CurlTransport transport(argv[1],argv[5]);
    Device device{{argv[2],argv[3]},argv[4],argv[6]};
    auto staff=read_file(argv[7]),reg=read_file(argv[8]),wrong=read_file(argv[9]),credential=read_file(argv[10]);
    DeskProof p{staff,reg};Gateway gateway(transport,device);
    bool denied=false;try{gateway.enroll({staff,wrong});}catch(const std::exception&){denied=true;}assert(denied);
    assert(gateway.enroll(p)=="enrolled");
    auto data=gateway.lease(300,p);
    assert(data.as<Object>().at("badges").as<Array>().size()==1);
    auto path=std::filesystem::path(argv[11])/"encrypted-device.lfc";
    // A second lease is revoked while a candidate scan is queued; owning rejection invalidates cache.
    Device revoked=device;revoked.id="aabbccdd-1234-4321-a123-abcde1235106";
    Gateway revoked_gateway(transport,revoked);assert(revoked_gateway.enroll(p)=="enrolled");
    OpenSslCrypto revoked_crypto(std::vector<unsigned char>(32,43));
    FileStorage revoked_storage(std::filesystem::path(argv[11])/"revoked-device.lfc");
    VenueQueue revoked_queue(revoked,revoked_crypto,revoked_storage);
    revoked_queue.create(revoked_gateway.lease(300,p),1800000000);
    assert(revoked_queue.scan(credential,"aabbccdd-1234-4321-a123-abcde1235107",1800000000)->status=="pending");
    assert(revoked_gateway.revoke(p)=="revoked");
    assert(revoked_queue.sync(revoked_gateway,p)==0);
    assert(!revoked_queue.scan(credential,"aabbccdd-1234-4321-a123-abcde1235108",1800000000));
    OpenSslCrypto crypto(std::vector<unsigned char>(32,42));
    FileStorage storage(path);
    VenueQueue initial(device,crypto,storage);
    initial.create(data,1800000000);
    assert(!initial.scan(credential,"aabbccdd-1234-4321-a123-abcde1235101",1800000300));
    auto waiting=initial.scan(credential,"aabbccdd-1234-4321-a123-abcde1235101",1800000000);
    assert(waiting&&waiting->status=="pending");
    assert(initial.scan(credential,"aabbccdd-1234-4321-a123-abcde1235102",1800000000)->id==waiting->id);
    assert(initial.pending()==1);
    auto encrypted=read_file(path.string().c_str());assert(encrypted.find(credential)==std::string::npos);
    assert(encrypted.find(device.id)==std::string::npos);
    bool exclusive=false;try{FileStorage other(path);}catch(const std::exception&){exclusive=true;}assert(exclusive);
    VenueQueue reloaded(device,crypto,storage);reloaded.load();assert(reloaded.pending()==1);
    LostReply lost(transport);Gateway unreliable(lost,device);
    assert(reloaded.sync(unreliable,p)==1); // provider committed, acknowledgement lost
    VenueQueue after_loss(device,crypto,storage);after_loss.load();assert(after_loss.pending()==1);
    assert(after_loss.sync(gateway,p)==0);
    auto confirmed=after_loss.scan(credential,"aabbccdd-1234-4321-a123-abcde1235103",1800000000);assert(confirmed&&confirmed->status=="confirmed"&&confirmed->id==waiting->id);
    assert(gateway.revoke(p)=="revoked");after_loss.mark_revoked();
    assert(!after_loss.scan(credential,"aabbccdd-1234-4321-a123-abcde1235104",1800000000));
    bool bad_scope=false;try{auto wrongdev=device;wrongdev.id="aabbccdd-1234-4321-a123-abcde1235105";VenueQueue other(wrongdev,crypto,storage);other.load();}catch(const std::exception&){bad_scope=true;}assert(bad_scope);
    auto tampered=read_file(path.string().c_str());tampered.back()^=1;storage.write(tampered);
    bool bad=false;try{VenueQueue invalid(device,crypto,storage);invalid.load();}catch(const std::exception&){bad=true;}assert(bad);
}
