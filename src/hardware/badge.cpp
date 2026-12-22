#include "badge.hpp"
#include "../../third_party/nayuki/qrcodegen.hpp"
#include <stdexcept>
#include <algorithm>

namespace lfc::hardware {
bool BadgeLayout::dark(int x,int y) const{
    if(x<0||y<0||x>=modules||y>=modules)return false;
    return black.at(static_cast<std::size_t>(y*modules+x))!=0;
}
BadgeLayout layout_badge(const api::BadgePrintCredential& badge,std::string label){
    if(badge.credential.empty()||badge.credential.size()>2048||badge.revision<0||label.empty()||label.size()>400)
        throw std::invalid_argument("Invalid badge data");
    for(unsigned char c:badge.credential)if(c<33||c>126)throw std::invalid_argument("Invalid credential");
    for(unsigned char c:label)if(c<32||c==127)throw std::invalid_argument("Invalid label");
    std::vector<std::uint8_t> bytes(badge.credential.begin(),badge.credential.end());
    auto code=qrcodegen::QrCode::encodeBinary(bytes,qrcodegen::QrCode::Ecc::MEDIUM);
    int n=code.getSize();BadgeLayout out{std::move(label),badge.revision,n+8,std::vector<unsigned char>(static_cast<std::size_t>((n+8)*(n+8)),0)};
    for(int y=0;y<n;++y)for(int x=0;x<n;++x)out.black[static_cast<std::size_t>((y+4)*out.modules+x+4)]=code.getModule(x,y)?1:0;
    return out;
}
std::vector<unsigned char> raster(const BadgeLayout& badge,int scale){
    if(scale<1||scale>16||badge.modules<29||badge.modules>185||badge.black.size()!=static_cast<std::size_t>(badge.modules*badge.modules))throw std::invalid_argument("Invalid raster");
    int side=badge.modules*scale;std::vector<unsigned char> pixels(static_cast<std::size_t>(side*side),255);
    for(int y=0;y<side;++y)for(int x=0;x<side;++x)if(badge.dark(x/scale,y/scale))pixels[static_cast<std::size_t>(y*side+x)]=0;
    return pixels;
}
void ScanInput::clear() noexcept{std::fill(buffer_.begin(),buffer_.end(),'\0');buffer_.clear();rejected_=false;}
std::optional<std::string> ScanInput::feed(char c){
    if(c=='\r'||c=='\n'){
        std::optional<std::string> result;
        if(!rejected_&&!buffer_.empty())result=buffer_;
        clear();return result;
    }
    if(rejected_)return std::nullopt;
    if(static_cast<unsigned char>(c)<33||static_cast<unsigned char>(c)>126||buffer_.size()>=2048){
        clear();rejected_=true;return std::nullopt;
    }
    buffer_.push_back(c);return std::nullopt;
}
}
