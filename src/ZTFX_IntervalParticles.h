#pragma once
#include "ZTFX_Common.h"
#include "gpu_sdk/ParticleRaster.h"
#include <cstdint>
#include <vector>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include "ZTFX_GpuCompute.h"
#endif
namespace ztinterval {
using uint=std::uint32_t;
using ztparticles::Sprite;using ztparticles::Light;using ztparticles::unit;
using std::min;using std::max;using std::sin;using std::cos;using std::sqrt;using std::floor;using std::exp;using std::abs;
#define IP_CODE(...) __VA_ARGS__
#include "gpu_sdk/field.inl"
#define IP_SCENE_PARAM , const SceneCell* scene
#define IP_SCENE_ARGS , scene
#define IP_CELL(i) scene[i]
#include "interval_particles/kernel.inl"
#undef IP_SCENE_PARAM
#undef IP_SCENE_ARGS
#undef IP_CELL
#undef IP_CODE
static_assert(sizeof(Config)==160 && offsetof(Config,originX)==48 && offsetof(Config,rhythm)==96,"HLSL constants");

inline void renderCPU(const Config& p,std::vector<Light>& lights,const std::vector<SceneCell>& scene){
    lights.assign(size_t(p.width)*p.height,{});
    for(uint i=0;i<p.total;i++){
        const Sprite s=particle(p,i,scene.data());if(s.gain<=0)continue;
        ztparticles::splat(s,p.width,p.height,p.glow,lights);
    }
}
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#define IP_CODE(...) #__VA_ARGS__
static const char shader[]=
#define ZT_SPRITE_CODE(...) #__VA_ARGS__
#include "gpu_sdk/sprite.inl"
#undef ZT_SPRITE_CODE
#include "gpu_sdk/field.inl"
    "\nStructuredBuffer<SceneCell> scene:register(t0);\n#define IP_SCENE_PARAM\n#define IP_SCENE_ARGS\n#define IP_CELL(i) scene[i]\n"
#include "interval_particles/kernel.inl"
#include "gpu_sdk/splat_hlsl.inl"
    "cbuffer C:register(b0){Config params;} "
    "[numthreads(64,1,1)] void emit(uint3 id:SV_DispatchThreadID){"
    "if(id.x>=params.total)return;Sprite s=particle(params,id.x);"
    "if(s.gain>0)splat(s,params.width,params.height,params.glow);}";
#undef IP_CODE
inline ztparticles::Pipeline& proceduralPipeline(){static ztparticles::Pipeline pipeline;return pipeline;}
inline bool renderGPU(const Config& p,std::vector<Light>& lights,const std::vector<SceneCell>& scene){
    auto& pipeline=proceduralPipeline();
    std::lock_guard<std::mutex> guard(pipeline.device.lock());
    if(!scene.empty() && (!pipeline.device.init() || !pipeline.device.makeStructured(pipeline.sprites,scene.data(),scene.size(),sizeof(SceneCell))))return false;
    return ztparticles::dispatch(pipeline,shader,p,lights,scene.empty()?nullptr:pipeline.sprites.srv);
}
#else
inline bool renderGPU(const Config&,std::vector<Light>&,const std::vector<SceneCell>&){return false;}
#endif
struct Look {float spread,gravity,drag,curl,streak;};
inline Look look(uint preset){
    static constexpr Look looks[]={{355,0,.65f,1,1},{245,325,.48f,1,1.2f},{245,110,.57f,1,1.35f},
                                    {455,150,.85f,.4f,1},{540,0,.65f,1,1},{680,-28,.8f,1,.3f}};
    return looks[min(6u,max(1u,preset))-1];
}
inline void schedule(Config& p,double seconds,uint requested,uint cap=98304u){
    const double pulse=floor(seconds/p.interval);
    p.phase=float(seconds-pulse*p.interval);
    p.batch=int(std::fmod(pulse,1073741824.0));
    // A decelerating block can advance its next nominal birth by 0.8 intervals.
    if(p.rhythm==4){++p.batch;p.phase-=p.interval;}
    const uint extra=(p.rhythm>=2 && p.rhythm<=5)?1:0;
    const uint groups=uint(std::ceil(p.life/p.interval+p.window))+1+extra;
    p.perBurst=max(1u,min(requested,cap/groups));p.total=p.perBurst*groups;
}
struct RGB {float r,g,b;};
// Integrate actual particle radiance into a low-resolution light field before tonemapping.
// Two separable tent convolutions spread dense cores farther than isolated dust.
struct Bloom {
    int step,w,h;
    std::vector<RGB> cells;
    Bloom(const std::vector<Light>& light,int width,int height,float strength){
        step=max(3,int(height/90));w=(width+step-1)/step;h=(height+step-1)/step;
        if(strength<=0)return;
        cells.resize(size_t(w)*h);
        const float factor=strength/(float(step*step));
        for(int y=0;y<height;y++)for(int x=0;x<width;x++){
            const Light& q=light[size_t(y)*width+x];auto& c=cells[size_t(y/step)*w+x/step];
            c.r+=q.r*factor;c.g+=q.g*factor;c.b+=q.b*factor;
        }
        std::vector<RGB> tmp(cells.size());
        for(int i=0;i<4;i++){
            bool horizontal=i%2==0;int radius=i<2?1:2;
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                RGB sum{};float div=float((radius+1)*(radius+1));
                for(int k=-radius;k<=radius;k++){
                    int xx=horizontal?x+k:x,yy=horizontal?y:y+k;
                    if(xx<0||xx>=w||yy<0||yy>=h)continue;
                    const auto v=cells[yy*w+xx];float weight=(radius+1-std::abs(k))/div;
                    sum.r+=v.r*weight;sum.g+=v.g*weight;sum.b+=v.b*weight;
                }
                tmp[y*w+x]=sum;
            }
            cells.swap(tmp);
        }
    }
    RGB at(int x,int y)const{
        if(cells.empty())return {};
        float fx=max(0.f,(x+.5f)/step-.5f),fy=max(0.f,(y+.5f)/step-.5f);
        int x0=int(fx),y0=int(fy),x1=min(w-1,x0+1),y1=min(h-1,y0+1);
        fx-=x0;fy-=y0;const RGB a=cells[y0*w+x0],b=cells[y0*w+x1],c=cells[y1*w+x0],d=cells[y1*w+x1];
        auto interp=[&](float aa,float bb,float cc,float dd){return (aa+(bb-aa)*fx)*(1-fy)+(cc+(dd-cc)*fx)*fy;};
        return {interp(a.r,b.r,c.r,d.r),interp(a.g,b.g,c.g,d.g),interp(a.b,b.b,c.b,d.b)};
    }
};
inline void composite(const ztfx::Img& src,ztfx::Img& dst,const std::vector<Light>& light,float exposure,RGB tint,bool solo,float halo){
    Bloom bloom(light,dst.w,dst.h,halo*2.5f);
    auto encode=[](float v){return std::uint8_t(min(255.f,max(0.f,v*255+.5f)));};
    for(int y=0;y<dst.h;y++){
        auto* out=dst.row(y);auto* in=y<src.h?src.row(y):nullptr;
        for(int x=0;x<dst.w;x++){
            PF_Pixel bg=(solo || !in || x>=src.w)?PF_Pixel{}:in[x];
            auto q=light[size_t(y)*dst.w+x];
            auto spill=bloom.at(x,y);
            if((!(q.r|q.g|q.b) && spill.r+spill.g+spill.b<1.f) || exposure<=0){out[x]=bg;continue;}
            auto tone=[&](float v,float t){const float e=v*(exposure/4096.f)*t;return e/(1+e);};
            float r=tone(q.r+spill.r,tint.r),g=tone(q.g+spill.g,tint.g),b=tone(q.b+spill.b,tint.b);
            out[x].alpha=encode(1-(1-bg.alpha/255.f)*(1-max(r,max(g,b))));
            out[x].red=encode(r+(1-r)*bg.red/255.f);out[x].green=encode(g+(1-g)*bg.green/255.f);out[x].blue=encode(b+(1-b)*bg.blue/255.f);
        }
    }
}
}

