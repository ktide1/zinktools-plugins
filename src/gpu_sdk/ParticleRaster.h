#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include "../ZTFX_GpuCompute.h"
#endif

namespace ztparticles {
using uint=std::uint32_t;
using std::min;using std::max;using std::floor;
#define ZT_SPRITE_CODE(...) __VA_ARGS__
#include "sprite.inl"
#undef ZT_SPRITE_CODE
struct Light {uint r,g,b;};
static_assert(sizeof(Sprite)==40 && sizeof(Light)==12,"Structured buffer layout");
inline void splat(const Sprite& s,int width,int height,float glow,std::vector<Light>& lights){
        const float extent=s.radius*(glow>0?3.25f:1.f);
        const float tx=s.x-s.ax*s.tail,ty=s.y-s.ay*s.tail;
        int x0=max(0,int(floor(min(s.x,tx)-extent))),y0=max(0,int(floor(min(s.y,ty)-extent)));
        int x1=min(int(width)-1,int(max(s.x,tx)+extent)),y1=min(int(height)-1,int(max(s.y,ty)+extent));
        for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
            float w=coverage(s,x+.5f,y+.5f,glow)*4096;
            Light& q=lights[size_t(y)*width+x];
            q.r+=uint(w*s.r);q.g+=uint(w*s.g);q.b+=uint(w*s.b);
        }
}

#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
struct Pipeline {
    ztgpu::Device device;
    ztgpu::Buffer target, sprites;
    ID3D11ComputeShader* kernel=nullptr;
    ID3D11Buffer* constants=nullptr;
    bool tried=false;
    std::string error;
    ~Pipeline(){sprites.release();target.release();ztgpu::safeRelease(kernel);ztgpu::safeRelease(constants);}
    void reset(){
        std::lock_guard<std::mutex> guard(device.lock());
        if(device.ctx())device.ctx()->ClearState();
        sprites.release();target.release();ztgpu::safeRelease(kernel);ztgpu::safeRelease(constants);
        device.reset();tried=false;error.clear();
    }
};
inline Pipeline& uploadedSpritePipeline(){static Pipeline pipeline;return pipeline;}
// The caller owns device.lock() through upload, dispatch and readback.
template<class Constants>
inline bool dispatch(Pipeline& g,const char* shader,const Constants& p,std::vector<Light>& lights,
                     ID3D11ShaderResourceView* input=nullptr){
    size_t count=size_t(p.width)*p.height;
    if(!g.device.init() || count>UINT32_MAX/sizeof(Light))return false;
    if(!g.tried){g.kernel=g.device.compile(shader,"emit",g.error);g.tried=true;}
    if(!g.kernel || !g.device.makeOutput(g.target,count,sizeof(Light)) ||
        !g.device.makeConstants(&g.constants,&p,sizeof(p)))return false;
    lights.resize(count);
    auto* ctx=g.device.ctx();const UINT zero[4]={};
    ctx->ClearUnorderedAccessViewUint(g.target.uav,zero);
    ctx->CSSetShader(g.kernel,nullptr,0);ctx->CSSetConstantBuffers(0,1,&g.constants);
    ctx->CSSetShaderResources(0,1,&input);ctx->CSSetUnorderedAccessViews(0,1,&g.target.uav,nullptr);
    if(p.total)ctx->Dispatch((p.total+63)/64,1,1);
    ID3D11UnorderedAccessView* noOutput=nullptr;ID3D11ShaderResourceView* noInput=nullptr;
    ctx->CSSetUnorderedAccessViews(0,1,&noOutput,nullptr);ctx->CSSetShaderResources(0,1,&noInput);
    return g.device.readback(g.target,lights.data(),count*sizeof(Light));
}
#endif
// Rasterize already projected sprites, e.g. particles from a baked fluid simulation.
inline bool renderSprites(const std::vector<Sprite>& sprites,uint width,uint height,float glow,
                          std::vector<Light>& lights,bool useGpu=true){
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
    if(useGpu && !sprites.empty() && sprites.size()<=65535u*64u){
        auto& pipeline=uploadedSpritePipeline();std::lock_guard<std::mutex> guard(pipeline.device.lock());
        static const char shader[]=
#define ZT_SPRITE_CODE(...) #__VA_ARGS__
#include "sprite.inl"
#undef ZT_SPRITE_CODE
#include "splat_hlsl.inl"
            "cbuffer C:register(b0){uint width,height,total;float glow;} "
            "StructuredBuffer<Sprite> sprites:register(t0); "
            "[numthreads(64,1,1)] void emit(uint3 id:SV_DispatchThreadID){"
            "if(id.x<total)splat(sprites[id.x],width,height,glow);}";
        struct {uint width,height,total;float glow;} p{width,height,uint(sprites.size()),glow};
        if(pipeline.device.init() && pipeline.device.makeStructured(pipeline.sprites,sprites.data(),sprites.size(),sizeof(Sprite)) &&
           dispatch(pipeline,shader,p,lights,pipeline.sprites.srv))return true;
    }
#endif
    lights.assign(size_t(width)*height,{});
    for(const auto& sprite:sprites)splat(sprite,width,height,glow,lights);
    return false;
}
} // namespace ztparticles
