#include "json.hpp"
#include <charconv>
#include <stdexcept>
#include <utility>

namespace lfc::api {
namespace {
[[noreturn]] void bad(){throw std::invalid_argument("Invalid bounded JSON");}
bool digit(char c){return c>='0'&&c<='9';}
void utf8(std::string& out,unsigned cp){
    if(cp<=0x7f)out.push_back(static_cast<char>(cp));
    else if(cp<=0x7ff){out.push_back(static_cast<char>(0xc0|(cp>>6)));out.push_back(static_cast<char>(0x80|(cp&63)));}
    else if(cp<=0xffff){out.push_back(static_cast<char>(0xe0|(cp>>12)));out.push_back(static_cast<char>(0x80|((cp>>6)&63)));out.push_back(static_cast<char>(0x80|(cp&63)));}
    else if(cp<=0x10ffff){out.push_back(static_cast<char>(0xf0|(cp>>18)));out.push_back(static_cast<char>(0x80|((cp>>12)&63)));out.push_back(static_cast<char>(0x80|((cp>>6)&63)));out.push_back(static_cast<char>(0x80|(cp&63)));}
    else bad();
}
void valid_utf8(std::string_view s){
    for(std::size_t i=0;i<s.size();){
        auto c=static_cast<unsigned char>(s[i++]);if(c<0x80)continue;
        unsigned cp=0,remaining=0,minimum=0;
        if(c>=0xc2&&c<=0xdf){cp=c&31;remaining=1;minimum=0x80;}
        else if(c>=0xe0&&c<=0xef){cp=c&15;remaining=2;minimum=0x800;}
        else if(c>=0xf0&&c<=0xf4){cp=c&7;remaining=3;minimum=0x10000;}else bad();
        if(s.size()-i<remaining)bad();
        while(remaining--){auto n=static_cast<unsigned char>(s[i++]);if((n&0xc0)!=0x80)bad();cp=(cp<<6)|(n&63);}
        if(cp<minimum||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))bad();
    }
}
class Parser {
    std::string_view s_;std::size_t pos_=0,nodes_=0;
    void space(){while(pos_<s_.size()&&(s_[pos_]==' '||s_[pos_]=='\t'||s_[pos_]=='\n'||s_[pos_]=='\r'))++pos_;}
    bool take(char c){space();if(pos_<s_.size()&&s_[pos_]==c){++pos_;return true;}return false;}
    void need(char c){if(!take(c))bad();}
    unsigned hex(){
        if(s_.size()-pos_<4)bad();
        unsigned cp=0;
        for(int i=0;i<4;++i){char c=s_[pos_++];int v=digit(c)?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;if(v<0)bad();cp=(cp<<4)|static_cast<unsigned>(v);}
        return cp;
    }
    std::string string(){
        if(pos_>=s_.size()||s_[pos_++]!='"')bad();
        std::string out;
        while(pos_<s_.size()){
            auto c=static_cast<unsigned char>(s_[pos_++]);
            if(c=='"'){valid_utf8(out);return out;}
            if(c<32)bad();
            if(c=='\\'){
                if(pos_>=s_.size())bad();
                switch(s_[pos_++]){
                    case '"':out+='"';break;case '\\':out+='\\';break;case '/':out+='/';break;
                    case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;
                    case 'u':{
                        unsigned cp=hex();
                        if(cp>=0xd800&&cp<=0xdbff){if(s_.size()-pos_<2||s_[pos_++]!='\\'||s_[pos_++]!='u')bad();unsigned low=hex();if(low<0xdc00||low>0xdfff)bad();cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);}
                        else if(cp>=0xdc00&&cp<=0xdfff)bad();
                        utf8(out,cp);break;}
                    default:bad();
                }
            }else out.push_back(static_cast<char>(c));
            if(out.size()>16384)bad();
        }
        bad();
    }
    Json value(unsigned depth){
        if(depth>32||++nodes_>10000)bad();
        space();if(pos_>=s_.size())bad();
        char c=s_[pos_];
        if(c=='"')return Json{string()};
        if(c=='{'){++pos_;Object out;if(take('}'))return Json{out};
            do{space();auto k=string();if(k.size()>256||out.count(k))bad();need(':');out.emplace(std::move(k),value(depth+1));}while(take(','));
            need('}');return Json{std::move(out)};}
        if(c=='['){++pos_;Array out;if(take(']'))return Json{out};do{out.push_back(value(depth+1));}while(take(','));need(']');return Json{std::move(out)};}
        for(auto [word,v]:{std::pair<std::string_view,Json>{"true",Json{true}},{"false",Json{false}},{"null",Json{nullptr}}})if(s_.substr(pos_,word.size())==word){pos_+=word.size();return v;}
        auto begin=pos_;if(c=='-')++pos_;
        if(pos_>=s_.size()||!digit(s_[pos_]))bad();
        if(s_[pos_]=='0')++pos_;else while(pos_<s_.size()&&digit(s_[pos_]))++pos_;
        std::int64_t n=0;auto result=std::from_chars(s_.data()+begin,s_.data()+pos_,n);
        if(result.ec!=std::errc{}||result.ptr!=s_.data()+pos_||n>9007199254740991LL||n< -9007199254740991LL)bad();
        return Json{n};
    }
public:
    explicit Parser(std::string_view s):s_(s){}
    Json parse(){if(s_.size()>262144)bad();valid_utf8(s_);auto v=value(0);space();if(pos_!=s_.size())bad();return v;}
};
}
Json parse_json(std::string_view bytes){return Parser(bytes).parse();}
}
