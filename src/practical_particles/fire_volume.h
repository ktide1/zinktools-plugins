#pragma once
#include "flame.h"

namespace ztfx::practical::volume {
#include "fire_field.inl"
namespace hearth {
#include "hearth_field.inl"
}
constexpr int width=144,height=176,frames=144;
struct Reaction {float intensity=0,heat=0;};
using VolumeSlice=std::vector<Reaction>;
inline void accumulate(VolumeSlice& field,int frame,float weight,bool isHearth){
    const auto* data=isHearth?hearth::fireRows+hearth::fireOffsets[frame]:fireRows+fireOffsets[frame];
    for(int row=0;row<height;++row){
        const int left=*data++,n=*data++;
        Reaction* dst=field.data()+row*width+left;
        for(int i=0;i<n;++i){
            const float emission=(*data++)*(weight/255.f);
            dst[i].intensity+=emission;
            dst[i].heat+=emission*(*data++)/255.f;
        }
    }
}
inline void render(Img& dst,const Options& o,unsigned salt,bool isHearth){
    if(o.amount<=0||o.size<=0||o.light<=0)return;
    float time=std::fmod(o.t*o.speed*24.f+frames*rnd(salt),float(frames));
    if(time<0)time+=frames;
    const int k=int(time);
    VolumeSlice field(width*height);
    accumulate(field,k,1-(time-k),isHearth);
    accumulate(field,(k+1)%frames,time-k,isHearth);
    // Integrate a narrow point spread for the bright reaction zone. Work only
    // on the small bake grid before upsampling to the comp.
    std::vector<flame::Radiance> light(width*height);
    std::array<int,height> first,last;first.fill(width);last.fill(-1);
    for(int y=1;y<height-1;++y)for(int x=1;x<width-1;++x){
        const int n=y*width+x;
        const float e=field[n].intensity;
        const float around=(field[n-1].intensity+field[n+1].intensity+field[n-width].intensity+field[n+width].intensity)*.25f;
        if(e<.001f&&around<.004f)continue;
        const float t=field[n].heat/std::max(.0001f,e);
        const float tau=(e+.12f*around)*o.light*o.amount;
        light[n]={1.f-std::exp(-7.2f*tau),1.f-std::exp(-(1.1f+3.15f*t)*tau),
                  1.f-std::exp(-(.09f+1.48f*t*t)*tau)};
        first[y]=std::min(first[y],x);last[y]=std::max(last[y],x);
    }
    const float pixels=std::max(.01f,dst.h*(isHearth?.94f:.63f)*o.size/height);
    const float base=dst.h*.79f+o.y,center=dst.w*.5f+o.x;
    const int y0=std::max(0,int(std::floor(base-164*pixels))),y1=std::min(dst.h,int(base+12*pixels)+1);
    const float phase=time*(turn/frames);
    for(int y=y0;y<y1;++y){
        const float fy=(y+.5f-base)/pixels+164.f;
        const int iy=int(std::floor(fy));
        if(iy<0||iy>=height-1)continue;
        const int lo=std::min(first[iy],first[iy+1]),hi=std::max(last[iy],last[iy+1]);
        if(lo>hi)continue;
        const float rise=(164-fy)/height;
        const float warp=.58f*o.windBias*rise*rise*height+
           (o.breakup-1)*rise*(3*std::sin(phase+fy*.09f)+2*std::sin(phase*2-fy*.12f));
        const float origin=center+(warp-width*.5f)*pixels;
        const int left=std::max(0,int(origin+(lo-1)*pixels)),right=std::min(dst.w,int(origin+(hi+2)*pixels)+1);
        auto* row=dst.row(y);
        for(int x=left;x<right;++x){
            float fx=(x+.5f-origin)/pixels;
            if(fx<0||fx>=width-1)continue;
            int ix=int(fx);fx-=ix;
            auto* p=light.data()+iy*width+ix;
            auto bilerp=[&](float flame::Radiance::*channel){
                float a=flame::mix(p[0].*channel,p[1].*channel,fx);
                float b=flame::mix(p[width].*channel,p[width+1].*channel,fx);
                return flame::mix(a,b,fy-iy);
            };
            float red=bilerp(&flame::Radiance::r),green=bilerp(&flame::Radiance::g),blue=bilerp(&flame::Radiance::b);
            float keep=1-std::max({red,green,blue});
            auto& d=row[x];d={A_u_char(255*(1-keep)+keep*d.alpha+.5f),A_u_char(255*red+keep*d.red+.5f),
                A_u_char(255*green+keep*d.green+.5f),A_u_char(255*blue+keep*d.blue+.5f)};
        }
    }
}
}
