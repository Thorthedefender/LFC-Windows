#include "desk_workspace.hpp"
#include <chrono>
#include <stdexcept>
#include <charconv>
#include <regex>
#include <algorithm>
#include <functional>

namespace lfc::api {
namespace {
[[noreturn]] void deny(){throw std::runtime_error("Registration desk state denied");}
bool id(std::string_view s){static const std::regex pattern("[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}");return std::regex_match(s.begin(),s.end(),pattern);}
bool hex(std::string_view s){return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return (c>='a'&&c<='f')||(c>='0'&&c<='9');});}
const std::string& text(const Object& o,const char* k){return o.at(k).as<std::string>();}
std::int64_t number(const Object& o,const char* k){return o.at(k).as<std::int64_t>();}
void check_record(const ReplacementRecord& p){
    if(!id(p.badge)||!id(p.request)||!id(p.operation)||p.prior_revision<1||p.prior_revision>10000||
        (p.completed_revision!=0&&(p.completed_revision<=p.prior_revision||p.completed_revision>10000)))deny();
}
Json record(const ReplacementRecord& p){
    check_record(p);return Json{Object{{"badge_id",Json{p.badge}},{"request_id",Json{p.request}},{"operation_id",Json{p.operation}},{"prior_revision",Json{p.prior_revision}},{"completed_revision",Json{p.completed_revision}}}};
}
ReplacementRecord decode_record(std::string_view plaintext){
    auto value=parse_json(plaintext);const auto& o=value.as<Object>();if(o.size()!=5||encode_json(value)!=plaintext)deny();
    ReplacementRecord r{text(o,"badge_id"),text(o,"request_id"),text(o,"operation_id"),number(o,"prior_revision"),number(o,"completed_revision")};check_record(r);return r;
}
std::string decode_b64(std::string_view in,std::size_t maximum){
    if(in.empty()||in.size()>2048||in.size()%4==1)deny();
    static constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    unsigned carry=0,bits=0;std::string out;
    for(char c:in){auto value=alphabet.find(c);if(value==std::string_view::npos)deny();carry=(carry<<6)|static_cast<unsigned>(value);bits+=6;
        if(bits>=8){bits-=8;out.push_back(static_cast<char>((carry>>bits)&255));carry&=(1u<<bits)-1;if(out.size()>maximum)deny();}}
    if(carry)deny();
    return out;
}
std::int64_t timestamp(std::string_view value){
    if(value.size()!=24||value[4]!='-'||value[7]!='-'||value[10]!='T'||value[13]!=':'||value[16]!=':'||value[19]!='.'||value[23]!='Z')deny();
    auto digit=[&](std::size_t pos,std::size_t len){int n=0;for(char c:value.substr(pos,len)){if(c<'0'||c>'9')deny();n=n*10+c-'0';}return n;};
    using namespace std::chrono;
    auto y=year(digit(0,4));auto m=month(static_cast<unsigned>(digit(5,2)));auto dayv=day(static_cast<unsigned>(digit(8,2)));
    auto date=y/m/dayv;int h=digit(11,2),mi=digit(14,2),sec=digit(17,2),ms=digit(20,3);
    if(!date.ok()||int(y)<1970||int(y)>2100||h>23||mi>59||sec>59)deny();
    return duration_cast<milliseconds>(sys_days(date).time_since_epoch()).count()+h*3600000LL+mi*60000LL+sec*1000LL+ms;
}
std::string usd(std::int64_t minor){return "USD "+std::to_string(minor/100)+"."+(minor%100<10?"0":"")+std::to_string(minor%100);}
}
ReplacementJournal::ReplacementJournal(offline::Crypto& c,offline::DeviceStorage& s,const Scope& scope,std::string actor,std::string device,std::string trust):crypto_(c),storage_(s){
    if(!id(scope.org)||!id(scope.event)||!id(actor)||!id(device)||!hex(trust))deny();
    context_="LFC/Staff/BadgeReplacement/v1/"+scope.org+"/"+scope.event+"/"+actor+"/"+device+"/"+trust;
}
std::optional<ReplacementRecord> ReplacementJournal::load(){
    if(!storage_.exists())return std::nullopt;
    return decode_record(crypto_.open(storage_.read(),context_));
}
void ReplacementJournal::ensure(const ReplacementRecord& next){
    check_record(next);if(!next.pending())deny();
    auto old=load();
    if(old&&old->pending()){
        if(*old!=next)deny();
        return;
    }
    // A completed delivery ID is never allowed to become pending again.
    if(old&&(old->operation==next.operation||old->request==next.request))deny();
    storage_.write(crypto_.seal(encode_json(record(next)),context_));
    if(load()!=next)deny();
}
void ReplacementJournal::settle(const ReplacementRecord& prior,std::int64_t revision){
    if(!prior.pending()||load()!=prior)deny();
    auto completed=prior;completed.completed_revision=revision;check_record(completed);
    storage_.write(crypto_.seal(encode_json(record(completed)),context_));
    if(load()!=completed)deny();
}
std::int64_t provider_credential_expiry(const BadgePrintCredential& badge,const Scope& scope,std::int64_t now){
    if(!id(badge.id)||badge.revision<1||badge.revision>10000||badge.credential.size()>2048||!badge.credential.starts_with("LFCB1.")||now<0||now>4102444800LL)deny();
    const std::string_view value(badge.credential);auto sep=value.find('.',6);
    if(sep==std::string_view::npos||value.find('.',sep+1)!=std::string_view::npos)deny();
    auto raw=decode_b64(value.substr(6,sep-6),1024),sig=decode_b64(value.substr(sep+1),64);
    if(sig.size()!=64)deny();
    auto data=parse_json(raw);const auto& fields=data.as<Object>();
    if(fields.size()!=10||encode_json(data)!=raw||text(fields,"profile")!="test"||number(fields,"version")!=1||text(fields,"badge_id")!=badge.id||
        text(fields,"org_id")!=scope.org||text(fields,"event_id")!=scope.event||number(fields,"revision")!=badge.revision||
        !id(text(fields,"credential_id"))||!hex(text(fields,"key_id")))deny();
    auto issued=timestamp(text(fields,"issued_at")),expires=timestamp(text(fields,"expires_at"));
    if(issued>now*1000+999||expires<=now*1000||expires<=issued)deny();
    return expires/1000;
}
std::string describe_attendee(const AttendeeSummary& row){
    std::string out=row.name+"\r\nRegistration reference: "+row.id+"\r\n"+std::to_string(row.orders.size())+" order(s), "+std::to_string(row.badges.size())+" badge(s)\r\n";
    for(const auto& order:row.orders)out+=order.state+" / "+usd(order.total)+" / "+order.id+"\r\n";
    for(const auto& badge:row.badges)out+="Badge "+badge.id+" / revision "+std::to_string(badge.revision)+(badge.checked_in?" / admitted":" / not admitted")+"\r\n";
    return out;
}
DeskWorkspace::DeskWorkspace(ConsoleClient& client,Context context,ReplacementJournal* journal):desk_(client,context.scope),context_(std::move(context)),journal_(journal){
    if(journal_)try{auto stored=journal_->load();if(stored&&stored->pending())pending_=stored;journal_ready_=true;}catch(...){}
}
bool DeskWorkspace::valid(std::int64_t now)const{return context_.active(now);}
bool DeskWorkspace::can_lookup(std::int64_t now)const{return valid(now)&&context_.hints.contains("reg.attendee.lookup")&&!pending_;}
bool DeskWorkspace::can_prepare(std::int64_t now)const{return can_lookup(now)&&current_&&journal_ready_&&context_.hints.contains("reg.badge.reprint");}
bool DeskWorkspace::can_retry(std::int64_t now)const{return valid(now)&&context_.hints.contains("reg.attendee.lookup")&&context_.hints.contains("reg.badge.reprint")&&journal_ready_&&pending_&&pending_->pending();}
std::string DeskWorkspace::pending_reference()const{
    if(!pending_)return {};
    return "Unresolved replacement; retry exact IDs.\r\nBadge "+pending_->badge+"\r\nRequest "+pending_->request+"\r\nOperation "+pending_->operation;
}
AttendeeSummary DeskWorkspace::lookup(std::string attendee,std::string operation,DeskProof proof,std::int64_t now){
    if(!can_lookup(now)||!id(attendee)||!id(operation))deny();
    current_.reset();auto found=desk_.lookup(std::move(attendee),std::move(operation),proof);
    if(found.delivery!="responded"||!found.result)deny();
    current_=std::move(found.result);return *current_;
}
void DeskWorkspace::prepare(std::string badge,std::string request,std::string operation,std::int64_t now){
    if(!can_prepare(now))deny();
    auto b=std::find_if(current_->badges.begin(),current_->badges.end(),[&](const auto& row){return row.id==badge;});if(b==current_->badges.end())deny();
    ReplacementRecord next{std::move(badge),std::move(request),std::move(operation),b->revision,0};
    try{journal_->ensure(next);}catch(...){journal_ready_=false;throw;}
    pending_=std::move(next);
}
DeskPrint DeskWorkspace::submit(DeskProof proof,const std::function<std::int64_t()>& clock){
    if(!clock||!can_retry(clock()))deny();
    const auto p=*pending_;
    try{journal_->ensure(p);}catch(...){journal_ready_=false;throw;}
    if(!can_retry(clock()))deny();
    auto result=desk_.reissue(p.badge,p.request,p.operation,proof);
    auto now=clock();if(!can_retry(now))deny();
    if(result.delivery!="responded"||!result.result||result.result->revision<=p.prior_revision)deny();
    auto expires=provider_credential_expiry(*result.result,context_.scope,now);
    auto label=current_?current_->name:"Synthetic badge";
    try{journal_->settle(p,result.result->revision);}catch(...){journal_ready_=false;throw;}
    pending_.reset();current_.reset();
    return {std::move(*result.result),std::move(label),std::min(now+30,expires)};
}
}
