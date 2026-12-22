#include "queue.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace lfc::offline {
using namespace api;
namespace {
const std::string& str(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t number(const Object& o,const char* k){auto n=o.at(k).as<std::int64_t>();if(n<0||n>9007199254740991LL)throw std::runtime_error("Invalid cache value");return n;}
bool is_null(const Json& j){return std::holds_alternative<std::nullptr_t>(j.value);}
bool active(const Object& lease,std::int64_t now){return number(lease,"issued_at")<=now&&now<number(lease,"expires_at");}
bool hash(std::string_view s){return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return (c>='a'&&c<='f')||(c>='0'&&c<='9');});}
void keys(const Object& o,std::initializer_list<const char*> fields){if(o.size()!=fields.size())throw std::runtime_error("Invalid cache fields");for(auto field:fields)if(!o.contains(field))throw std::runtime_error("Invalid cache field");}
bool outcome(const std::string& s,const std::string& c,const Json& revision){
    if(s=="confirmed"||s=="conflict")return c==(s=="confirmed"?"CONFIRMED":"REVISION_CONFLICT")&&std::holds_alternative<std::int64_t>(revision.value)&&revision.as<std::int64_t>()>=0;
    return s=="rejected"&&(c=="LEASE_REVOKED"||c=="LEASE_EXPIRED"||c=="RESOURCE_DENIED"||c=="KEY_CONFLICT")&&is_null(revision);
}
}
VenueQueue::VenueQueue(Device device,Crypto& crypto,DeviceStorage& storage):device_(std::move(device)),crypto_(crypto),storage_(storage){
    if(!identifier(device_.id)||!identifier(device_.actor)||!identifier(device_.scope.org)||!identifier(device_.scope.event))throw std::invalid_argument("Invalid device scope");
}
std::string VenueQueue::aad() const{return "LFC-Windows/offline/test/v1/"+device_.scope.org+"/"+device_.scope.event+"/"+device_.actor+"/"+device_.id;}
void VenueQueue::validate() const{
    keys(root_,{"lease","badges","operations","revoked"});
    const auto& lease=root_.at("lease").as<Object>();keys(lease,{"id","scope","issued_at","expires_at","actions"});
    if(!identifier(str(lease,"id")))throw std::runtime_error("Invalid lease");
    auto issued=number(lease,"issued_at"),expires=number(lease,"expires_at");if(expires<=issued||expires-issued>28800)throw std::runtime_error("Invalid lease lifetime");
    const auto& scope=lease.at("scope").as<Object>();keys(scope,{"device_id","actor_id","organization_id","event_id"});
    if(str(scope,"device_id")!=device_.id||str(scope,"actor_id")!=device_.actor||str(scope,"organization_id")!=device_.scope.org||str(scope,"event_id")!=device_.scope.event)throw std::runtime_error("Device scope mismatch");
    const auto& actions=lease.at("actions").as<Array>();if(actions.size()!=1||actions[0].as<std::string>()!="reg.badge.checkin")throw std::runtime_error("Invalid offline action");
    const auto& badges=root_.at("badges").as<Array>();const auto& ops=root_.at("operations").as<Array>();
    if(badges.size()>256||ops.size()>256||(root_.at("revoked").as<bool>()&&!badges.empty()))throw std::runtime_error("Invalid bounded cache");
    std::set<std::string> ids,hashes,op_ids,resources;
    for(const auto& j:badges){
        const auto& b=j.as<Object>();keys(b,{"badge_id","revision","token_sha256"});
        auto rev=number(b,"revision");if(!identifier(str(b,"badge_id"))||!ids.insert(str(b,"badge_id")).second||!hash(str(b,"token_sha256"))||!hashes.insert(str(b,"token_sha256")).second||rev<2||rev>20000||rev%2!=0)throw std::runtime_error("Invalid cache badge");
    }
    for(const auto& j:ops){
        const auto& op=j.as<Object>();keys(op,{"id","resource_id","action","expected_revision","created_at","status","result_revision","result_code"});
        auto rev=number(op,"expected_revision"),created=number(op,"created_at");
        if(!identifier(str(op,"id"))||!op_ids.insert(str(op,"id")).second||!identifier(str(op,"resource_id"))||!resources.insert(str(op,"resource_id")).second||str(op,"action")!="reg.badge.checkin"||rev<2||rev>20000||rev%2!=0||created<issued||created>=expires)throw std::runtime_error("Invalid operation");
        if(str(op,"status")=="pending"){if(!is_null(op.at("result_revision"))||!is_null(op.at("result_code")))throw std::runtime_error("Invalid pending state");}
        else if(!outcome(str(op,"status"),str(op,"result_code"),op.at("result_revision")))throw std::runtime_error("Invalid receipt");
    }
}
void VenueQueue::commit(Object next){
    auto previous=root_;root_=std::move(next);
    try{validate();storage_.write(crypto_.seal(encode_json(Json{root_}),aad()));}
    catch(...){root_=std::move(previous);throw;}
}
void VenueQueue::create(const Json& p,std::int64_t now){
    if(!root_.empty()||storage_.exists())throw std::runtime_error("Existing queue must be recovered, not overwritten");
    // Caller must supply authenticated gateway projection. No credentials or local badge admission state.
    const auto& projection=p.as<Object>();keys(projection,{"lease","badges"});
    if(!active(projection.at("lease").as<Object>(),now))throw std::runtime_error("Inactive lease");
    commit(Object{{"lease",projection.at("lease")},{"badges",projection.at("badges")},{"operations",Json{Array{}}},{"revoked",Json{false}}});
}
void VenueQueue::load(){
    auto next=parse_json(crypto_.open(storage_.read(),aad())).as<Object>();auto previous=root_;root_=next;try{validate();}catch(...){root_=std::move(previous);throw;}
}
PendingReceipt VenueQueue::receipt(const Json& j)const{
    const auto& op=j.as<Object>();return {str(op,"id"),str(op,"status"),is_null(op.at("result_code"))?"":str(op,"result_code")};
}
std::optional<PendingReceipt> VenueQueue::scan(std::string_view credential,std::string id,std::int64_t now){
    validate();if(root_.at("revoked").as<bool>()||!active(root_.at("lease").as<Object>(),now)||credential.empty()||credential.size()>2048||!identifier(id))return std::nullopt;
    auto fingerprint=crypto_.digest(credential);
    for(const auto& j:root_.at("badges").as<Array>()){
        const auto& b=j.as<Object>();if(str(b,"token_sha256")!=fingerprint)continue;
        auto next=root_;auto ops=next.at("operations").as<Array>();
        for(const auto& existing:ops){const auto& op=existing.as<Object>();if(str(op,"resource_id")==str(b,"badge_id"))return receipt(existing);if(str(op,"id")==id)throw std::runtime_error("Operation id collision");}
        if(ops.size()>=256)throw std::runtime_error("Queue full");
        Json operation{Object{{"id",Json{id}},{"resource_id",b.at("badge_id")},{"action",Json{std::string("reg.badge.checkin")}},{"expected_revision",b.at("revision")},{"created_at",Json{now}},{"status",Json{std::string("pending")}},{"result_revision",Json{nullptr}},{"result_code",Json{nullptr}}}};
        ops.push_back(operation);next["operations"]=Json{ops};commit(std::move(next));return receipt(operation);
    }
    return std::nullopt;
}
std::size_t VenueQueue::pending() const{std::size_t n=0;for(const auto& j:root_.at("operations").as<Array>())if(str(j.as<Object>(),"status")=="pending")++n;return n;}
std::size_t VenueQueue::sync(Gateway& gateway,DeskProof proof){
    validate();
    std::size_t attempted=0;
    for(std::size_t i=0;i<root_.at("operations").as<Array>().size()&&attempted<20;++i){
        auto next=root_;auto ops=next.at("operations").as<Array>();auto op=ops[i].as<Object>();
        if(str(op,"status")!="pending")continue;
        Json result;++attempted;
        try{result=gateway.sync(next.at("lease"),Json{op},proof);}catch(const std::exception&){break;}
        const auto& r=result.as<Object>();keys(r,{"operation_id","status","code","revision"});
        if(str(r,"operation_id")!=str(op,"id")||!outcome(str(r,"status"),str(r,"code"),r.at("revision")))throw std::runtime_error("Invalid authoritative acknowledgement");
        op["status"]=r.at("status");op["result_code"]=r.at("code");op["result_revision"]=r.at("revision");ops[i]=Json{op};next["operations"]=Json{ops};
        if(str(r,"code")=="LEASE_REVOKED"||str(r,"code")=="LEASE_EXPIRED"){next["revoked"]=Json{true};next["badges"]=Json{Array{}};}
        commit(std::move(next));
    }
    return pending();
}
void VenueQueue::mark_revoked(){validate();auto next=root_;next["badges"]=Json{Array{}};next["revoked"]=Json{true};commit(std::move(next));}
}
