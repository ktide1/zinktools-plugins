// ZT AI Upscaler - neural upscaling for footage. Real-ESRGAN networks (BSD-3-Clause):
// "Anime (Best)" is the full RealESRGAN_x4plus_anime_6B (18 MB, redraws lines and flats), "Anime (Fast)" the
// compact realesr-animevideov3 (2.5 MB) and "Detail" the compact realesr-general-x4v3 for everything else. The layer grows to 1.5x-4x, or stays its size and is just cleaned up.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/plugin.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 3

namespace {
using namespace ztai;
enum {Input, ModelChoice, Scale, Strength, Sharpen, Compare, Count};
constexpr int margin=16, factor=4;
struct Big {int w=0,h=0; std::vector<A_u_char> rgb;};
Model models[3];
Cache<Big> cache(2);

float scaleOf(PF_ParamDef* params[]) {
    static const float scales[]={1,1.5f,2,3,4};
    return scales[std::clamp(choice(params,Scale),1,5)-1];
}
PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("Footage Type",3,"Anime (Fast)|Detail (Live Action, CG)|Anime (Best, Slower)",1,ModelChoice);
    p.menu("Size",5,"Same Size (Clean Up)|1.5x|2x|3x|4x",1,Scale);
    p.slider("AI Strength",0,100,100,Strength,PF_Precision_INTEGER);
    p.slider("Sharpen",0,100,35,Sharpen,PF_Precision_INTEGER);
    p.box("Split Compare",false,Compare);
    out_data->num_params=Count;
    return p.err;
}
// The layer's buffer grows around its centre, so the upscaled picture stays where the layer was.
PF_Err frameSetup(PF_InData*,PF_OutData* out_data,PF_ParamDef* params[]) {
    const float scale=scaleOf(params);
    const int w=params[0]->u.ld.width, h=params[0]->u.ld.height;
    if(scale==1 || w<1 || h<1) return PF_Err_NONE;
    const int bigW=std::min(30000,int(std::lround(w*scale))), bigH=std::min(30000,int(std::lround(h*scale)));
    out_data->width=bigW; out_data->height=bigH;
    out_data->origin.h=A_short((bigW-w)/2); out_data->origin.v=A_short((bigH-h)/2);
    return PF_Err_NONE;
}

std::shared_ptr<Big> enlarge(PF_InData* in_data,const Img& src,int which) {
    const uint64_t key=fingerprint(src,uint64_t(which)+1);
    if(auto hit=cache.find(key)) return hit;
    if(double(src.w)*src.h>8.9e6) throw std::runtime_error("Layer is larger than 4K. Lower the comp resolution or pre-scale the footage.");
    static const wchar_t* files[]={L"zt_upscale_anime_x4.onnx",L"zt_upscale_x4.onnx",L"zt_upscale_anime_best_x4.onnx"};
    if(!models[which]) models[which].load(runtime(),files[which]);
    // The full network keeps 64 channels at 4x size, so it gets smaller tiles to stay inside video memory.
    const int tile=which==2?256:512;
    Big big; big.w=src.w*factor; big.h=src.h*factor; big.rgb.resize(size_t(big.w)*big.h*3);
    const int step=tile-2*margin;
    Planes input(3,tile,tile);
    const size_t plane=size_t(tile)*tile, outSide=size_t(tile)*factor, outPlane=outSide*outSide;
    for(int ty=0;ty<src.h;ty+=step) for(int tx=0;tx<src.w;tx+=step) {
        if(in_data->inter.abort && PF_ABORT(in_data)) return nullptr;
        // Every tile is the same size; past the picture edge the border pixels repeat.
        concurrency::parallel_for(0,tile,[&](int y) {
            const PF_Pixel* row=src.row(std::clamp(ty-margin+y,0,src.h-1));
            float* r=input.v.data()+size_t(y)*tile;
            for(int x=0;x<tile;++x) {
                const PF_Pixel& p=row[std::clamp(tx-margin+x,0,src.w-1)];
                r[x]=p.red/255.f; r[x+plane]=p.green/255.f; r[x+2*plane]=p.blue/255.f;
            }
        });
        Planes out=models[which].run(input);
        if(out.c!=3 || out.w!=int(outSide) || out.h!=int(outSide)) throw std::runtime_error("Unexpected upscaler output.");
        const int y0=ty*factor, y1=std::min(big.h,(ty+step)*factor), x0=tx*factor, x1=std::min(big.w,(tx+step)*factor);
        concurrency::parallel_for(y0,y1,[&](int y) {
            const float* r=out.v.data()+size_t(y-y0+margin*factor)*outSide+margin*factor;
            A_u_char* d=big.rgb.data()+(size_t(y)*big.w+x0)*3;
            for(int x=0;x<x1-x0;++x,d+=3) {d[0]=byte(r[x]*255); d[1]=byte(r[x+outPlane]*255); d[2]=byte(r[x+2*outPlane]*255);}
        });
    }
    return cache.put(key,std::move(big));
}

void render(PF_InData* in_data,PF_ParamDef* params[],const Img& src,const Img& dst) {
    // Best needs its own 18 MB file; an older model folder without it quietly uses the fast anime network.
    int which=std::clamp(choice(params,ModelChoice),1,3)-1;
    if(which==2 && !std::filesystem::exists(assets()/L"zt_upscale_anime_best_x4.onnx")) which=0;
    auto big=enlarge(in_data,src,which);
    if(!big) return;
    const float strength=number(params,Strength)*.01f, sharpen=number(params,Sharpen)*.01f;
    const bool compare=ticked(params,Compare);
    const float sx=float(src.w)/dst.w, sy=float(src.h)/dst.h;          // output pixel -> source pixels
    const float bx=float(big->w)/dst.w, by=float(big->h)/dst.h;        // output pixel -> upscaled pixels
    std::vector<PF_Pixel> work(size_t(dst.w)*dst.h);
    concurrency::parallel_for(0,dst.h,[&](int y) {
        PF_Pixel* d=work.data()+size_t(y)*dst.w;
        const int ya=std::clamp(int(y*by),0,big->h-1), yb=std::clamp(int(std::lround((y+1)*by)),ya+1,big->h);
        for(int x=0;x<dst.w;++x) {
            float plain[4]; ztfx::sampleBilinear(src,(x+.5f)*sx-.5f,(y+.5f)*sy-.5f,plain);
            float k=(compare && x<dst.w/2)?0.f:strength;
            if(compare && x==dst.w/2) {d[x]=PF_Pixel{255,255,255,255}; continue;}
            const int xa=std::clamp(int(x*bx),0,big->w-1), xb=std::clamp(int(std::lround((x+1)*bx)),xa+1,big->w);
            uint32_t r=0,g=0,b=0;
            for(int yy=ya;yy<yb;++yy) {
                const A_u_char* p=big->rgb.data()+(size_t(yy)*big->w+xa)*3;
                for(int xx=xa;xx<xb;++xx,p+=3) {r+=p[0]; g+=p[1]; b+=p[2];}
            }
            const float n=1.f/float((yb-ya)*(xb-xa));
            d[x].alpha=byte(plain[0]);
            d[x].red=byte(plain[1]+(r*n-plain[1])*k); d[x].green=byte(plain[2]+(g*n-plain[2])*k); d[x].blue=byte(plain[3]+(b*n-plain[3])*k);
        }
    });
    concurrency::parallel_for(0,dst.h,[&](int y) {
        const PF_Pixel* s=work.data()+size_t(y)*dst.w; PF_Pixel* d=dst.row(y);
        if(sharpen<=0 || y==0 || y==dst.h-1) {std::memcpy(d,s,size_t(dst.w)*sizeof(PF_Pixel)); return;}
        const PF_Pixel* up=s-dst.w; const PF_Pixel* below=s+dst.w;
        d[0]=s[0]; d[dst.w-1]=s[dst.w-1];
        for(int x=1;x<dst.w-1;++x) {
            if(compare && x<=dst.w/2) {d[x]=s[x]; continue;}
            auto edge=[&](int c,int l,int r,int u,int b){return byte(c+sharpen*(c-(l+r+u+b)*.25f)*1.5f);};
            d[x].alpha=s[x].alpha;
            d[x].red=edge(s[x].red,s[x-1].red,s[x+1].red,up[x].red,below[x].red);
            d[x].green=edge(s[x].green,s[x-1].green,s[x+1].green,up[x].green,below[x].green);
            d[x].blue=edge(s[x].blue,s[x-1].blue,s[x+1].blue,up[x].blue,below[x].blue);
        }
    });
}
void release() {cache.clear(); for(auto& m:models) m=Model();}
const Plugin plugin{"ZT Upscaler","Neural upscaling with Real-ESRGAN: Anime Best, Anime Fast and Detail models, same-size clean up or 1.5x to 4x.",
                    BUILD_VERSION,PF_OutFlag_I_EXPAND_BUFFER,setup,render,release,frameSetup};
}
ZT_AI_ENTRY(plugin)
