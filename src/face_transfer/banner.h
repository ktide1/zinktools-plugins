#pragma once
// A one-line status strip drawn across the top of a frame (GDI text). Include after ZTFX_Common.h.
#include <vector>

namespace ztfx {
// tone: 0 = warning (orange), 1 = good (green), 2 = note (blue).
inline void banner(const Img& dst,const char* text,int tone) {
    if(!dst.base || dst.w<48 || dst.h<24) return;
    const int font=std::clamp(dst.w/40,10,44), height=std::min(dst.h,font*3), width=dst.w;
    BITMAPINFO info{}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth=width; info.bmiHeader.biHeight=-height;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
    HDC dc=CreateCompatibleDC(nullptr); void* bits=nullptr;
    HBITMAP bitmap=dc?CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0):nullptr;
    if(!bitmap || !bits) {if(bitmap) DeleteObject(bitmap); if(dc) DeleteDC(dc); return;}
    std::memset(bits,0,size_t(width)*height*4);
    HGDIOBJ oldBitmap=SelectObject(dc,bitmap);
    HFONT face=CreateFontA(-font,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,"Segoe UI");
    HGDIOBJ oldFont=SelectObject(dc,face);
    SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(255,255,255));
    RECT area{font/2,font/4,width-font/2,height-font/4};
    DrawTextA(dc,text,-1,&area,DT_LEFT|DT_WORDBREAK|DT_NOPREFIX);
    GdiFlush();
    static const unsigned char tones[3][3]={{214,84,20},{24,138,72},{30,96,190}};
    const unsigned char* tint=tones[std::clamp(tone,0,2)];
    const auto* ink=static_cast<const unsigned char*>(bits);
    for(int y=0;y<height;++y) {
        PF_Pixel* row=dst.row(y);
        for(int x=0;x<width;++x) {
            float cover=ink[(size_t(y)*width+x)*4+1]/255.f;
            float strip[3]; for(int c=0;c<3;++c) strip[c]=tint[c]+(255-tint[c])*cover;
            row[x].red=static_cast<unsigned char>(row[x].red*.12f+strip[0]*.88f);
            row[x].green=static_cast<unsigned char>(row[x].green*.12f+strip[1]*.88f);
            row[x].blue=static_cast<unsigned char>(row[x].blue*.12f+strip[2]*.88f);
            row[x].alpha=255;
        }
    }
    SelectObject(dc,oldFont); SelectObject(dc,oldBitmap); DeleteObject(face); DeleteObject(bitmap); DeleteDC(dc);
}
}
