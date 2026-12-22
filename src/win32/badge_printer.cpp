#include "badge_printer.hpp"
#include <commdlg.h>
#include <algorithm>
#include <stdexcept>

namespace lfc::desktop {
namespace {
std::wstring wide(const std::string& s){
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(n<1)throw std::invalid_argument("Invalid badge label");
    std::wstring result(static_cast<std::size_t>(n),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),result.data(),n))throw std::runtime_error("Invalid label");
    return result;
}
struct Printer {HDC dc{};HGLOBAL mode{},names{};~Printer(){if(dc)DeleteDC(dc);if(mode)GlobalFree(mode);if(names)GlobalFree(names);}};
}
bool print_badge(HWND owner,const hardware::BadgeLayout& badge,const std::function<bool()>& still_authorized){
    if(!owner||!still_authorized||!still_authorized()||badge.modules<29||badge.modules>185||badge.black.size()!=static_cast<std::size_t>(badge.modules*badge.modules))return false;
    auto label=wide(badge.label);
    PRINTDLGW dlg{};dlg.lStructSize=sizeof(dlg);dlg.hwndOwner=owner;dlg.Flags=PD_RETURNDC|PD_NOPAGENUMS|PD_NOSELECTION|PD_USEDEVMODECOPIESANDCOLLATE|PD_DISABLEPRINTTOFILE|PD_HIDEPRINTTOFILE;dlg.nCopies=1;
    BOOL accepted=PrintDlgW(&dlg);Printer printer{dlg.hDC,dlg.hDevMode,dlg.hDevNames};if(!accepted||!printer.dc||dlg.nCopies!=1)return false;
    if(printer.mode){auto* mode=static_cast<DEVMODEW*>(GlobalLock(printer.mode));if(!mode)return false;bool single=!(mode->dmFields&DM_COPIES)||mode->dmCopies==1;GlobalUnlock(printer.mode);if(!single)return false;}
    int w=GetDeviceCaps(printer.dc,HORZRES),h=GetDeviceCaps(printer.dc,VERTRES),dpi=GetDeviceCaps(printer.dc,LOGPIXELSX);
    int margin=std::max(12,dpi/8),header=std::max(48,dpi/2),scale=std::min(w-2*margin,h-header-2*margin)/badge.modules;
    if(scale<std::max(3,dpi/50))return false;
    DOCINFOW doc{};doc.cbSize=sizeof(doc);doc.lpszDocName=L"LFC badge";
    if(!still_authorized()||StartDocW(printer.dc,&doc)<=0)return false;
    if(StartPage(printer.dc)<=0){AbortDoc(printer.dc);return false;}
    RECT text{margin,margin,w-margin,margin+header/2};SetTextColor(printer.dc,RGB(0,0,0));SetBkMode(printer.dc,TRANSPARENT);
    DrawTextW(printer.dc,label.c_str(),static_cast<int>(label.size()),&text,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_END_ELLIPSIS);
    auto revision=L"LFC badge · revision "+std::to_wstring(badge.revision);text.top+=header/2;text.bottom+=header/2;
    DrawTextW(printer.dc,revision.c_str(),static_cast<int>(revision.size()),&text,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_END_ELLIPSIS);
    int side=scale*badge.modules,x0=(w-side)/2,y0=margin+header;RECT area{x0,y0,x0+side,y0+side};
    if(!FillRect(printer.dc,&area,static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)))){AbortDoc(printer.dc);return false;}
    for(int y=0;y<badge.modules;++y)for(int x=0;x<badge.modules;++x)if(badge.dark(x,y)){
        RECT pixel{x0+x*scale,y0+y*scale,x0+(x+1)*scale,y0+(y+1)*scale};
        if(!FillRect(printer.dc,&pixel,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)))){AbortDoc(printer.dc);return false;}
    }
    if(EndPage(printer.dc)<=0){AbortDoc(printer.dc);return false;}
    return EndDoc(printer.dc)>0;
}
}
