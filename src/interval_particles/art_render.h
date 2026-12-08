#pragma once
#include "stamps.h"
namespace ipart {
using uint=std::uint32_t;using std::min;using std::max;using std::abs;
#define ART_CODE(...) __VA_ARGS__
#define ART_PARAMS ,const Tile* tiles,const Instance* sprites,const uint* ids,const Color* texture
#define ART_TILES tiles
#define ART_SPRITES sprites
#define ART_IDS ids
#define ART_TEXTURE texture
#include "art_pixel.inl"
#undef ART_CODE
#undef ART_PARAMS
#undef ART_TILES
#undef ART_SPRITES
#undef ART_IDS
#undef ART_TEXTURE

struct Design {
    const Texture& texture;unsigned dark,light;float radius,angle,spin,opacity;
    bool align,originalColors,additive;
};
struct Bins {std::vector<Tile> tiles;std::vector<Instance> sprites;std::vector<uint> ids;};
inline Bins binFrame(const ztinterval::Config& p,const std::vector<ztinterval::SceneCell>& scene,const Design& design){
    Bins out;const unsigned cols=(p.width+15)/16,rows=(p.height+15)/16;
    std::vector<std::vector<uint>> bins(cols*rows);const auto& tex=design.texture;
    if(tex.w && tex.h)for(uint n=p.total;n>0;--n){
        uint id=n-1;auto s=ztinterval::particle(p,id,scene.data());if(s.gain<=0)continue;
        int back=int(id/p.perBurst);
        uint key=ztinterval::hash32(uint(p.batch-back)*2654435761u+p.seed*3266489917u+id%p.perBurst);
        float z=ztinterval::noise01(key,3), hue=ztinterval::noise01(key,81);
        float scale=p.motion?s.radius:std::max(.6f,design.radius*(.38f+.72f*z*z)*p.size*p.scaleY);
        float rx=std::clamp(scale,.55f,128.f)*tex.w/std::max(tex.w,tex.h);
        float ry=std::clamp(scale,.55f,128.f)*tex.h/std::max(tex.w,tex.h);
        float age=p.phase+back*p.interval-ztinterval::noise01(key,5)*p.window*p.interval;
        float rotation=design.angle+design.spin*(age+.5f*ztinterval::noise01(key,38))*(.55f+.9f*z);
        if(design.align)rotation+=std::atan2(s.ay,s.ax);
        float c=cos(rotation),sn=sin(rotation),bx=abs(c)*rx+abs(sn)*ry,by=abs(sn)*rx+abs(c)*ry;
        if(s.x+bx<0||s.y+by<0||s.x-bx>=p.width||s.y-by>=p.height)continue;
        auto channel=[&](int shift){float lo=float((design.dark>>shift)&255),hi=float((design.light>>shift)&255);
            return design.originalColors?1.f:(lo+(hi-lo)*hue)/255;};
        uint index=uint(out.sprites.size());
        out.sprites.push_back({s.x,s.y,c,sn,1/rx,1/ry,channel(16),channel(8),channel(0),clamp01(s.gain)*design.opacity});
        int x0=std::max(0,int((s.x-bx)/16)),y0=std::max(0,int((s.y-by)/16));
        int x1=std::min(int(cols)-1,int((s.x+bx)/16)),y1=std::min(int(rows)-1,int((s.y+by)/16));
        for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++)bins[y*cols+x].push_back(index);
    }
    size_t size=0;for(const auto& b:bins)size+=b.size();out.ids.reserve(size);out.tiles.reserve(bins.size());
    for(const auto& b:bins){out.tiles.push_back({uint(out.ids.size()),uint(b.size())});out.ids.insert(out.ids.end(),b.begin(),b.end());}
    return out;
}

#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
struct ArtGPU {
    ztparticles::Pipeline pipe;ztgpu::Buffer tiles,ids,texture;
    void reset(){tiles.release();ids.release();texture.release();pipe.reset();}
    ~ArtGPU(){tiles.release();ids.release();texture.release();}
};
inline ArtGPU& gpu(){static ArtGPU state;return state;}
inline bool drawGPU(const Frame& f,const Bins& b,const Texture& t,std::vector<Color>& pixels){
    auto& g=gpu();auto& p=g.pipe;auto& d=p.device;std::lock_guard<std::mutex> lock(d.lock());
    static const char shader[]=
        "struct Color {float r,g,b,a;};\n#define ART_PARAMS\n#define ART_TILES tiles\n#define ART_SPRITES sprites\n#define ART_IDS ids\n#define ART_TEXTURE tex\n"
#define ART_CODE(...) #__VA_ARGS__
        // Resource declarations follow the record definitions inside the expanded source below.
#include "art_pixel.inl"
#undef ART_CODE
        "cbuffer Params:register(b0){Frame frame;} RWStructuredBuffer<Color> dst:register(u0);"
        "[numthreads(8,8,1)] void draw(uint3 id:SV_DispatchThreadID){if(id.x<frame.w && id.y<frame.h)dst[id.y*frame.w+id.x]=drawPixel(frame,id.x,id.y);}";
    if(!d.init())return false;
    if(!p.tried){
        std::string hlsl(shader);
        auto pos=hlsl.find("Color mixColor");hlsl.insert(pos,"StructuredBuffer<Tile> tiles:register(t0);StructuredBuffer<Instance> sprites:register(t1);StructuredBuffer<uint> ids:register(t2);StructuredBuffer<Color> tex:register(t3);");
        p.kernel=d.compile(hlsl.c_str(),"draw",p.error);p.tried=true;
    }
    if(!p.kernel||!d.makeStructured(g.tiles,b.tiles.data(),b.tiles.size(),sizeof(Tile))||
       !d.makeStructured(p.sprites,b.sprites.data(),b.sprites.size(),sizeof(Instance))||
       !d.makeStructured(g.ids,b.ids.data(),b.ids.size(),sizeof(uint))||
       !d.makeStructured(g.texture,t.pixels.data(),t.pixels.size(),sizeof(Color))||
       !d.makeOutput(p.target,pixels.size(),sizeof(Color))||!d.makeConstants(&p.constants,&f,sizeof(f)))return false;
    auto* ctx=d.ctx();ID3D11ShaderResourceView* inputs[]={g.tiles.srv,p.sprites.srv,g.ids.srv,g.texture.srv};
    ctx->CSSetShader(p.kernel,nullptr,0);ctx->CSSetConstantBuffers(0,1,&p.constants);
    ctx->CSSetShaderResources(0,4,inputs);ctx->CSSetUnorderedAccessViews(0,1,&p.target.uav,nullptr);
    ctx->Dispatch((f.w+7)/8,(f.h+7)/8,1);
    ID3D11ShaderResourceView* empty[4]={};ID3D11UnorderedAccessView* uav=nullptr;
    ctx->CSSetShaderResources(0,4,empty);ctx->CSSetUnorderedAccessViews(0,1,&uav,nullptr);
    return d.readback(p.target,pixels.data(),pixels.size()*sizeof(Color));
}
#endif
inline bool render(const ztinterval::Config& p,const std::vector<ztinterval::SceneCell>& scene,const Design& design,
                   int backend,const ztfx::Img& src,ztfx::Img& dst,float exposure,PF_Pixel tint,bool solo){
    const auto& tex=design.texture;
    Frame f={p.width,p.height,(p.width+15)/16,tex.w,tex.h,uint(design.additive),0,0};
    auto b=binFrame(p,scene,design);std::vector<Color> pixels(size_t(f.w)*f.h);
    if(!b.sprites.empty()){
        bool done=false;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
        if(backend!=2)done=drawGPU(f,b,tex,pixels);
#endif
        if(!done){if(backend==3)return false;
            for(uint y=0;y<f.h;y++)for(uint x=0;x<f.w;x++)
                pixels[y*f.w+x]=drawPixel(f,x,y,b.tiles.data(),b.sprites.data(),b.ids.data(),tex.pixels.data());}
    }
    std::vector<ztparticles::Light> light;
    float halo=design.originalColors?0:p.glow;
    if(halo>0){
        light.resize(pixels.size());
        for(size_t i=0;i<pixels.size();i++){auto q=pixels[i];light[i]={uint(q.r*4096),uint(q.g*4096),uint(q.b*4096)};}
    }
    ztinterval::Bloom bloom(light,f.w,f.h,halo);
    auto byte=[](float f){return uint8_t(clamp01(f)*255+.5f);};
    for(uint y=0;y<f.h;y++)for(uint x=0;x<f.w;x++){
        Color q=pixels[y*f.w+x];auto bg=(!solo && x<unsigned(src.w) && y<unsigned(src.h))?src.row(y)[x]:PF_Pixel{};
        auto spill=bloom.at(x,y);float factor=exposure/1.25f;
        auto comp=[&](float v,float glow,uint8_t color,uint8_t bgColor){
            float light=std::max(0.f,(v+glow*.00007f)*factor*color/255);
            if(design.additive)light=1-std::exp(-light);
            return light+(design.additive?(1-std::min(1.f,light)):(1-q.a))*bgColor/255;
        };
        float red=comp(q.r,spill.r,tint.red,bg.red),green=comp(q.g,spill.g,tint.green,bg.green),blue=comp(q.b,spill.b,tint.blue,bg.blue);
        float a=q.a+(1-q.a)*bg.alpha/255;dst.row(y)[x]={byte(std::max({a,red,green,blue})),byte(red),byte(green),byte(blue)};
    }
    return true;
}
}