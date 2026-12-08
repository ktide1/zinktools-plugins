#pragma once
#include "ZTFX_Common.h"
#include "ZTFX_FrameInterp.h"
#include <array>

namespace ztfx::motionretime {

struct Picture {
    PF_Pixel* data;
    int width, height, pitch;
    PF_Pixel* row(int y) const { return reinterpret_cast<PF_Pixel*>(reinterpret_cast<char*>(data) + size_t(y) * pitch); }
    const PF_Pixel& pixel(int x, int y) const { return row(y)[x]; }
};
inline Picture view(PF_LayerDef& w) { return {w.data, w.width, w.height, w.rowbytes}; }
inline void copy(const Picture& src, const Picture& dst) {
    for (int y = 0; y < dst.height; ++y) std::memcpy(dst.row(y), src.row(y), size_t(dst.width) * sizeof(PF_Pixel));
}

// Each hypothesis connects one point on A with a point on B through the requested output pixel.
// Work on premultiplied ARGB, including alpha in correspondence scoring for transparent artwork.
struct Color { float a, r, g, b; };
inline Color mix(Color x, Color y, float t) {
    return {lerpf(x.a,y.a,t), lerpf(x.r,y.r,t), lerpf(x.g,y.g,t), lerpf(x.b,y.b,t)};
}
inline Color color(PF_Pixel p) { return {float(p.alpha), float(p.red), float(p.green), float(p.blue)}; }
inline float distance(Color x, Color y) {
    return (std::abs(x.a-y.a) + std::abs(x.r-y.r) + 2*std::abs(x.g-y.g) + std::abs(x.b-y.b)) * .2f;
}
inline Color sample(const Picture& p, float x, float y) {
    x = std::clamp(x, 0.f, float(p.width-1)); y = std::clamp(y, 0.f, float(p.height-1));
    int ix=int(x), iy=int(y), jx=std::min(ix+1,p.width-1), jy=std::min(iy+1,p.height-1);
    return mix(mix(color(p.pixel(ix,iy)),color(p.pixel(jx,iy)),x-ix),
               mix(color(p.pixel(ix,jy)),color(p.pixel(jx,jy)),x-ix),y-iy);
}
struct Vector { float x, y; };
inline Vector vectorAt(const ztfi::Flow& f, float x, float y, int scale) {
    Vector v; f.at((x+.5f)/scale,(y+.5f)/scale,v.x,v.y);
    return {v.x*scale,v.y*scale};
}
struct Pair { Color a,b; float error; };
inline Pair project(const Picture& a, const Picture& b, int x, int y, float t, Vector v) {
    float ax=x-t*v.x, ay=y-t*v.y, bx=ax+v.x, by=ay+v.y;
    Color ca=sample(a,ax,ay), cb=sample(b,bx,by);
    float outside = std::max({0.f,-ax,-ay,-bx,-by,ax-a.width+1,ay-a.height+1,bx-b.width+1,by-b.height+1});
    return {ca,cb,distance(ca,cb) + std::min(48.f, outside*4.f)};
}
inline ztfi::Luma analysis(const Picture& p, int scale) {
    // Scale controls the analysis grid only. RGB synthesis always samples the original frame.
    const int step=2*scale;
    ztfi::Luma l; l.init(std::max(1,(p.width+step-1)/step),std::max(1,(p.height+step-1)/step));
    for(int y=0;y<l.h;++y) for(int x=0;x<l.w;++x) {
        int sum=0;
        for(int j=0;j<2;++j) for(int i=0;i<2;++i) {
            const auto& c=p.pixel(std::min(p.width-1,x*step+i*scale),std::min(p.height-1,y*step+j*scale));
            sum+=2*c.red+4*c.green+c.blue+c.alpha;
        }
        l.at(x,y)=sum/(4.f*8.f*255.f);
    }
    return l;
}

inline bool cut(const Picture& a, const Picture& b, const ztfi::Flow& forward, int scale) {
    std::array<int,48> ha{},hb{};
    double error=0; int count=0;
    const int stride=std::max(2,std::max(a.width,a.height)/128);
    for(int y=0;y<a.height;y+=stride) for(int x=0;x<a.width;x+=stride) {
        const auto pa=a.pixel(x,y),pb=b.pixel(x,y);
        ++ha[pa.red/16]; ++ha[16+pa.green/16]; ++ha[32+pa.blue/16];
        ++hb[pb.red/16]; ++hb[16+pb.green/16]; ++hb[32+pb.blue/16];
        auto v=vectorAt(forward,x,y,scale);
        error+=distance(color(pa),sample(b,x+v.x,y+v.y)); ++count;
    }
    int hist=0; for(size_t i=0;i<ha.size();++i) hist+=std::abs(ha[i]-hb[i]);
    return error/count>47 || (error/count>23 && hist/(6.f*count)>.24f);
}

// A flow regularizer may spread a good foreground vector across a motionless textured surface.
// Protect blocks whose complete ARGB neighborhoods are byte-identical in both source images.
inline std::vector<unsigned char> stationaryBlocks(const Picture& a, const Picture& b, int cell, int cols, int rows) {
    std::vector<unsigned char> fixed(size_t(cols)*rows,0);
    for(int by=0;by<rows;++by) for(int bx=0;bx<cols;++bx) {
        const int x0=std::max(0,bx*cell-2),x1=std::min(a.width,(bx+1)*cell+2);
        const int y0=std::max(0,by*cell-2),y1=std::min(a.height,(by+1)*cell+2);
        bool equal=true;
        for(int y=y0;y<y1 && equal;++y)
            equal=std::memcmp(a.row(y)+x0,b.row(y)+x0,size_t(x1-x0)*sizeof(PF_Pixel))==0;
        fixed[size_t(by)*cols+bx]=equal;
    }
    return fixed;
}
inline void render(const Picture& a, const Picture& b, const Picture& dst, float t, bool protectCuts, bool fine) {
    const int w=dst.width,h=dst.height;
    const int scale=std::max(1,(std::max(w,h)+(fine?957:637))/(fine?960:640));
    auto la=analysis(a,scale),lb=analysis(b,scale);
    auto forward=ztfi::estimate(la,lb,(w+scale-1)/scale,(h+scale-1)/scale);
    if(protectCuts && cut(a,b,forward,scale)) { copy(t<.5f?a:b,dst); return; }
    auto backward=ztfi::estimate(lb,la,(w+scale-1)/scale,(h+scale-1)/scale);
    constexpr int cell=8;
    const int cols=(w+cell-1)/cell;
    auto fixed=stationaryBlocks(a,b,cell,cols,(h+cell-1)/cell);
    ztfi::parallelRows(h,[&](int y0,int y1) {
        for(int y=y0;y<y1;++y) for(int x=0;x<w;++x) {
            if(fixed[size_t(y/cell)*cols+x/cell]) { dst.row(y)[x]=a.pixel(x,y); continue; }
            auto f=vectorAt(forward,x,y,scale),r=vectorAt(backward,x,y,scale);
            f=vectorAt(forward,x-t*f.x,y-t*f.y,scale);
            r=vectorAt(backward,x-(1-t)*r.x,y-(1-t)*r.y,scale);
            Pair pf=project(a,b,x,y,t,f),pr=project(a,b,x,y,t,{-r.x,-r.y});
            float weight=std::clamp(.5f+(pf.error-pr.error)/12.f,0.f,1.f);
            Color c=mix(mix(pf.a,pf.b,t),mix(pr.a,pr.b,t),weight);
            // If the endpoints agree at this coordinate and neither moving match explains them,
            // prefer a stationary surface (disocclusion/background bordering a moving object).
            Color sa=color(a.pixel(x,y)),sb=color(b.pixel(x,y));
            float stationary=std::clamp((std::min(pf.error,pr.error)-distance(sa,sb)-4)/12.f,0.f,1.f);
            c=mix(c,mix(sa,sb,t),stationary);
            dst.row(y)[x]={A_u_char(c.a+.5f),A_u_char(c.r+.5f),A_u_char(c.g+.5f),A_u_char(c.b+.5f)};
        }
    });
}
}
