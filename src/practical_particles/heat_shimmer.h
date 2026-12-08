#pragma once
#include "water.h"

namespace ztfx::practical::thermal {

// Temperature gradients bend the background image as warm air rises above a flame.
// The distortion is evaluated on a small lattice independent of the host frame size.
struct Offset {float x=0,y=0;};
inline void refract(Img& dst,const Img& plate,const Options& o,const Look& l,unsigned salt,int style){
    if(o.only || !plate.base || o.shimmer<=0 || o.light<=0 || plate.w<=0 || plate.h<=0)return;
    const float scale=dst.h*((style==1||style==3)?.415f:style>=4?.55f:.48f)*o.size;
    if(scale<.5f)return;
    const float cx=dst.w*.5f+o.x,cy=dst.h*(style>=4?.79f:(style==1||style==3)?.71f:.68f)+o.y;
    const float wind=(style==1?1.37f:0.f)+o.windBias*1.45f;
    const float spread=style==0?.095f:style==2?.46f:style==3?.6f:.25f;
    const float ceiling=style==2?1.02f:1.63f;
    const float border=spread+.32f;
    const int x0=std::max(0,int(cx+scale*(std::min(0.f,wind*ceiling)-border))-1);
    const int x1=std::min(dst.w,int(cx+scale*(std::max(0.f,wind*ceiling)+border))+2);
    const int y0=std::max(0,int(cy-scale*ceiling)-1);
    const int y1=std::min(dst.h,int(cy)+1);
    if(x0>=x1 || y0>=y1)return;
    const float now=std::fmod(o.t*o.speed,10000.f);
    const float seed=turn*rnd(salt+523);
    const float strength=scale*.0075f*o.shimmer*std::min(2.f,o.amount);
    auto offset=[&](int x,int y){
        const float h=(cy-y)/scale;
        const float center=wind*(h-(1.f-std::exp(-2.8f*h))/2.8f);
        const float spreadAtHeight=spread+.14f*h;
        const float lateral=((x-cx)/scale-center)/spreadAtHeight;
        const float envelope=sat(1.f-lateral*lateral)*sat(h*5)*sat((ceiling-h)*4);
        const float large=11*h-4.2f*now+seed;
        const float small=3.3f*lateral+22*h-7.3f*now;
        const float disp=strength*envelope*envelope;
        return Offset{disp*(std::sin(large+1.3f*lateral)+.45f*o.breakup*std::sin(small)),disp*.32f*std::cos(large-small*.4f)};
    };
    water::Painter sampler{dst,plate,o,l};
    const int step=std::clamp(int(scale/(o.quality==0?26:46)),2,28);
    for(int by=y0;by<y1;by+=step)for(int bx=x0;bx<x1;bx+=step){
        const Offset a=offset(bx,by),b=offset(bx+step,by),c=offset(bx,by+step),d=offset(bx+step,by+step);
        if(std::abs(a.x)+std::abs(b.x)+std::abs(c.x)+std::abs(d.x)+
           std::abs(a.y)+std::abs(b.y)+std::abs(c.y)+std::abs(d.y)<.05f)continue;
        for(int y=by;y<std::min(by+step,y1);++y){
            const float f=float(y-by)/step;
            float dx=a.x+(c.x-a.x)*f,dy=a.y+(c.y-a.y)*f;
            const float ix=(b.x+(d.x-b.x)*f-dx)/step,iy=(b.y+(d.y-b.y)*f-dy)/step;
            auto* row=dst.row(y);
            for(int x=bx;x<std::min(bx+step,x1);++x,dx+=ix,dy+=iy){
                if(x>=plate.w || y>=plate.h)continue;
                const auto p=sampler.samplePlate(x+dx,y+dy);
                row[x]={A_u_char(p.a+.5f),A_u_char(p.r+.5f),A_u_char(p.g+.5f),A_u_char(p.b+.5f)};
            }
        }
    }
}
}
