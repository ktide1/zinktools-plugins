// ZT AI Depth - estimates a depth map for any frame with Depth Anything V2 Small (Apache-2.0) and
// uses it directly: depth pass, distance fog, focus blur, or a near/far cut-out.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/depth.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 2

namespace {
using namespace ztai;
enum {Input, View, Detail,
      MapTopic, NearIs, FarPoint, NearPoint, Curve, Soften, MapEnd,
      FogTopic, FogColor, FogAmount, FogStart, FogReach, FogEnd,
      FocusTopic, FocusDepth, FocusRange, BlurSize, FocusEnd,
      CutTopic, CutKeep, CutDepth, CutSoftness, CutEnd,
      LightTopic, LightAngle, LightHeight, LightAmount, ShadeAmount, CelSteps, Bump, LightColor, ShadeColor, LightEnd, Count};
enum {DepthPass=1, Fog, FocusBlur, Cut, NormalPass, Relight, LightOnly};
Depth depth;

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",7,"Depth Pass|Distance Fog|Focus Blur|Depth Cut-out|Normal Pass|Relight|Light Only",1,View);
    p.menu("Detail",3,"Fast|Balanced|Fine",2,Detail);
    p.topic("Depth Shaping",MapTopic,true);
    p.menu("Near Is",2,"White|Black",1,NearIs);
    p.slider("Far Point",0,100,0,FarPoint);
    p.slider("Near Point",0,100,100,NearPoint);
    p.slider("Curve",-100,100,0,Curve);
    p.slider("Soften (px)",0,60,0,Soften);
    p.end(MapEnd);
    p.topic("Distance Fog",FogTopic);
    p.color("Fog Colour",190,205,230,FogColor);
    p.slider("Fog Amount",0,100,70,FogAmount,PF_Precision_INTEGER);
    p.slider("Fog Start",0,100,25,FogStart);
    p.slider("Fog Reach",1,100,60,FogReach);
    p.end(FogEnd);
    p.topic("Focus Blur",FocusTopic);
    p.slider("Focus Distance",0,100,10,FocusDepth);
    p.slider("In-Focus Range",0,100,45,FocusRange);
    p.slider("Blur Size (px)",0,80,18,BlurSize);
    p.end(FocusEnd);
    p.topic("Depth Cut-out",CutTopic);
    p.menu("Keep",2,"Near|Far",1,CutKeep);
    p.slider("Cut Distance",0,100,50,CutDepth);
    p.slider("Cut Softness",0,100,10,CutSoftness);
    p.end(CutEnd);
    p.topic("Normals and Relight",LightTopic);
    p.slider("Light Angle (deg)",-180,180,135,LightAngle);
    p.slider("Light Height",0,90,35,LightHeight);
    p.slider("Light Amount",0,200,70,LightAmount,PF_Precision_INTEGER);
    p.slider("Shadow Amount",0,200,70,ShadeAmount,PF_Precision_INTEGER);
    p.slider("Cel Steps",0,8,0,CelSteps,PF_Precision_INTEGER);
    p.slider("Bump Strength",0,400,100,Bump,PF_Precision_INTEGER);
    p.color("Light Colour",255,244,220,LightColor);
    p.color("Shadow Colour",40,30,70,ShadeColor);
    p.end(LightEnd);
    out_data->num_params=Count;
    return p.err;
}

// Premultiplied RGBA float image with a separable box blur (two passes ~ Gaussian).
struct Soft {
    int w,h; std::vector<float> v;
    Soft(const Img& src):w(src.w),h(src.h),v(size_t(src.w)*src.h*4) {
        concurrency::parallel_for(0,h,[&](int y) {
            const PF_Pixel* s=src.row(y); float* d=v.data()+size_t(y)*w*4;
            for(int x=0;x<w;++x,d+=4) {float a=s[x].alpha/255.f; d[0]=s[x].red*a; d[1]=s[x].green*a; d[2]=s[x].blue*a; d[3]=s[x].alpha;}
        });
    }
    void blurred(int radius) {
        if(radius<1) return;
        std::vector<float> other(v.size());
        auto line=[radius](const float* s,float* d,int n,ptrdiff_t step) {
            for(int c=0;c<4;++c) {
                double sum=0; int count=0;
                for(int i=0;i<=std::min(radius,n-1);++i) {sum+=s[i*step+c];++count;}
                for(int i=0;i<n;++i) {
                    d[i*step+c]=float(sum/count);
                    int add=i+radius+1, drop=i-radius;
                    if(add<n) {sum+=s[add*step+c];++count;}
                    if(drop>=0) {sum-=s[drop*step+c];--count;}
                }
            }
        };
        for(int pass=0;pass<2;++pass) {
            concurrency::parallel_for(0,h,[&](int y){line(v.data()+size_t(y)*w*4,other.data()+size_t(y)*w*4,w,4);});
            concurrency::parallel_for(0,w,[&](int x){line(other.data()+size_t(x)*4,v.data()+size_t(x)*4,h,ptrdiff_t(w)*4);});
        }
    }
};

void render(PF_InData* in,PF_ParamDef* params[],const Img& src,const Img& dst) {
    static const int sides[]={392,518,770};
    auto map=depth.get(src,sides[std::clamp(choice(params,Detail),1,3)-1]);
    const float down=float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    std::vector<float> nearness=fit(*map,src.w,src.h,number(params,Soften)*down);
    const float farPoint=number(params,FarPoint)*.01f, nearPoint=number(params,NearPoint)*.01f;
    const float gamma=std::pow(2.f,-number(params,Curve)*.02f);
    const float span=std::abs(nearPoint-farPoint)<.01f?.01f:nearPoint-farPoint;
    concurrency::parallel_for(0,src.h,[&](int y) {
        float* row=nearness.data()+size_t(y)*src.w;
        for(int x=0;x<src.w;++x) row[x]=std::pow(std::clamp((row[x]-farPoint)/span,0.f,1.f),gamma);
    });
    const int view=choice(params,View);
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h);
    if(view==FocusBlur) {
        const float size=number(params,BlurSize)*down;
        const float focus=1-number(params,FocusDepth)*.01f, range=number(params,FocusRange)*.005f;
        if(size<.5f) {copy(src,dst); return;}
        // Three blur strengths; each pixel blends the two nearest to its own blur amount.
        std::vector<Soft> levels; levels.reserve(4);
        for(int i=0;i<4;++i) {levels.emplace_back(src); levels.back().blurred(int(size*i/3.f*.5f+.5f));}
        concurrency::parallel_for(0,h,[&](int y) {
            PF_Pixel* d=dst.row(y);
            for(int x=0;x<w;++x) {
                float amount=smooth(range,range+.45f,std::abs(nearness[size_t(y)*src.w+x]-focus))*3;
                int a=std::min(2,int(amount)); float t=amount-a;
                const float* p=levels[a].v.data()+(size_t(y)*src.w+x)*4; const float* q=levels[a+1].v.data()+(size_t(y)*src.w+x)*4;
                float alpha=p[3]+(q[3]-p[3])*t, k=alpha>0?255.f/alpha:0.f;
                d[x].alpha=byte(alpha);
                d[x].red=byte((p[0]+(q[0]-p[0])*t)*k); d[x].green=byte((p[1]+(q[1]-p[1])*t)*k); d[x].blue=byte((p[2]+(q[2]-p[2])*t)*k);
            }
        });
        return;
    }
    if(view>=NormalPass) {
        // Surface direction from the slope of the depth map; nothing more to run, so it costs what the depth pass costs.
        std::vector<float> height=nearness; blur(height,src.w,src.h,std::max(2,std::max(src.w,src.h)/220),3);   // the depth map is far coarser than the frame
        const float bump=number(params,Bump)*.01f*std::max(src.w,src.h);
        const float angle=number(params,LightAngle)*3.14159265f/180, lift=number(params,LightHeight)*3.14159265f/180;
        const float lx=std::cos(angle)*std::cos(lift), ly=std::sin(angle)*std::cos(lift), lz=std::sin(lift);
        const float lightAmount=number(params,LightAmount)*.01f, shadeAmount=number(params,ShadeAmount)*.01f;
        const int steps=int(number(params,CelSteps)+.5f);
        const PF_Pixel lightColor=params[LightColor]->u.cd.value, shadeColor=params[ShadeColor]->u.cd.value;
        concurrency::parallel_for(0,h,[&](int y) {
            const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
            const float* mid=height.data()+size_t(y)*src.w;
            const float* up=height.data()+size_t(std::max(0,y-1))*src.w; const float* below=height.data()+size_t(std::min(src.h-1,y+1))*src.w;
            for(int x=0;x<w;++x) {
                const float gx=(mid[std::min(src.w-1,x+1)]-mid[std::max(0,x-1)])*.5f*bump, gy=(below[x]-up[x])*.5f*bump;
                // x to the right, y up, z towards the camera
                // a depth jump between two objects is not a slope: keep it from turning into a hard ridge
                const float steep=std::hypot(gx,gy), ease=1/(1+steep*.6f);
                float nx=-gx*ease, ny=gy*ease, nz=1; const float length=1/std::sqrt(nx*nx+ny*ny+1); nx*=length; ny*=length; nz*=length;
                PF_Pixel o=s[x];
                if(view==NormalPass) {o.red=byte(255*(nx*.5f+.5f)); o.green=byte(255*(ny*.5f+.5f)); o.blue=byte(255*(nz*.5f+.5f));}
                else {
                    float change=nx*lx+ny*ly+nz*lz-lz;                 // 0 on a surface that faces the camera
                    if(steps>0) change=std::round(change*steps*2)/(steps*2);
                    const float lit=std::clamp(change*lightAmount*1.6f,0.f,1.f), dark=std::clamp(-change*shadeAmount*1.6f,0.f,1.f);
                    if(view==LightOnly) {const float g=std::clamp(.5f+.5f*(lit-dark),0.f,1.f); o.red=o.green=o.blue=byte(255*g);}
                    else {
                        // light: screen with the light colour; shadow: multiply towards the shadow colour
                        auto shade=[&](A_u_char c,A_u_char lightC,A_u_char shadeC) {
                            float v=c+(255-c)*lit*lightC/255.f;
                            return byte(v*(1-dark*(1-shadeC/255.f)));
                        };
                        o.red=shade(o.red,lightColor.red,shadeColor.red); o.green=shade(o.green,lightColor.green,shadeColor.green); o.blue=shade(o.blue,lightColor.blue,shadeColor.blue);
                    }
                }
                d[x]=o;
            }
        });
        return;
    }
    const bool nearWhite=choice(params,NearIs)==1, keepNear=choice(params,CutKeep)==1;
    const PF_Pixel fog=params[FogColor]->u.cd.value;
    const float fogAmount=number(params,FogAmount)*.01f, fogStart=number(params,FogStart)*.01f, fogReach=number(params,FogReach)*.01f;
    const float cut=number(params,CutDepth)*.01f, cutSoft=number(params,CutSoftness)*.005f+.002f;
    concurrency::parallel_for(0,h,[&](int y) {
        const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
        for(int x=0;x<w;++x) {
            const float n=nearness[size_t(y)*src.w+x];
            PF_Pixel o=s[x];
            if(view==Fog) {
                float k=fogAmount*smooth(fogStart,fogStart+fogReach,1-n);
                o.red=byte(o.red+(fog.red-o.red)*k); o.green=byte(o.green+(fog.green-o.green)*k); o.blue=byte(o.blue+(fog.blue-o.blue)*k);
            } else if(view==Cut) {
                float k=smooth(cut-cutSoft,cut+cutSoft,1-n);        // 0 at the camera, 1 far away
                o.alpha=byte(o.alpha*(keepNear?1-k:k));
            } else {
                o.red=o.green=o.blue=byte(255*(nearWhite?n:1-n));
            }
            d[x]=o;
        }
    });
}
void release() {depth.reset();}
const Plugin plugin{"ZT Depth","Neural depth for any frame: depth pass, distance fog, focus blur and depth cut-out.",
                    BUILD_VERSION,0,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
