// ZT Extend - makes the picture bigger than it was shot: paints new background past every edge (and into
// any transparent gaps), so shakes, zoom-outs and rotations never show the edge of the frame. LaMa paints.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/fill.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 2

namespace {
using namespace ztai;
enum {Input, View, All, SideTopic, Left, Right, Top, Bottom, SideEnd, Gaps, Blend, TintColor, Count};
enum {Result=1, ShowNew, NewOnly};
Filler filler;
struct Canvas {Planes rgb; std::vector<float> fresh;};
Cache<Canvas> cache(6);

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",3,"Extended Picture|Show New Area|New Area Only",1,View);
    p.slider("Extend All Sides (px)",0,1000,150,All,PF_Precision_INTEGER);
    p.topic("Extra Per Side",SideTopic);
    p.slider("Extra Left (px)",0,1000,0,Left,PF_Precision_INTEGER);
    p.slider("Extra Right (px)",0,1000,0,Right,PF_Precision_INTEGER);
    p.slider("Extra Top (px)",0,1000,0,Top,PF_Precision_INTEGER);
    p.slider("Extra Bottom (px)",0,1000,0,Bottom,PF_Precision_INTEGER);
    p.end(SideEnd);
    p.box("Fill Transparent Gaps Too",true,Gaps);
    p.slider("Blend Edge (px)",0,40,4,Blend);
    p.color("Check Colour",40,230,120,TintColor);
    out_data->num_params=Count;
    return p.err;
}
struct Margins {int l,r,t,b;};
Margins margins(PF_InData* in,PF_ParamDef* params[]) {
    const float dx=float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    const float dy=float(in->downsample_y.num)/float(std::max<A_long>(1,in->downsample_y.den));
    const float all=number(params,All);
    return {int(std::lround((all+number(params,Left))*dx)),int(std::lround((all+number(params,Right))*dx)),
            int(std::lround((all+number(params,Top))*dy)),int(std::lround((all+number(params,Bottom))*dy))};
}
PF_Err frameSetup(PF_InData* in,PF_OutData* out_data,PF_ParamDef* params[]) {
    const int w=params[0]->u.ld.width, h=params[0]->u.ld.height;
    const Margins m=margins(in,params);
    if(w<1 || h<1 || !(m.l|m.r|m.t|m.b)) return PF_Err_NONE;
    out_data->width=std::min(30000,w+m.l+m.r); out_data->height=std::min(30000,h+m.t+m.b);
    out_data->origin.h=A_short(m.l); out_data->origin.v=A_short(m.t);
    return PF_Err_NONE;
}

void render(PF_InData* in,PF_ParamDef* params[],const Img& src,const Img& dst) {
    // Where the original sits inside the bigger frame.
    const int left=std::clamp(int(in->output_origin_x),0,std::max(0,dst.w-1)), top=std::clamp(int(in->output_origin_y),0,std::max(0,dst.h-1));
    const float down=float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    const bool gaps=ticked(params,Gaps); const int view=choice(params,View);
    const float blend=number(params,Blend)*down;
    const uint64_t key=fingerprint(src,0x45585444u)^(uint64_t(dst.w)<<40)^(uint64_t(dst.h)<<24)^(uint64_t(left)<<12)^uint64_t(top)
                      ^(uint64_t(gaps)<<63)^(uint64_t(std::lround(blend*10))<<52);
    auto canvas=cache.find(key);
    if(!canvas) {
        const double scale=std::min(1.0,2048.0/std::max(dst.w,dst.h));
        const int w=std::max(1,int(std::lround(dst.w*scale))), h=std::max(1,int(std::lround(dst.h*scale)));
        const int sw=std::max(1,int(std::lround(src.w*scale))), sh=std::max(1,int(std::lround(src.h*scale)));
        const int ox=std::min(int(std::lround(left*scale)),std::max(0,w-sw)), oy=std::min(int(std::lround(top*scale)),std::max(0,h-sh));
        Planes picture=toPlanes(src,sw,sh);
        Canvas made; made.rgb=Planes(3,h,w); made.fresh.assign(size_t(w)*h,1.f);
        for(int y=0;y<std::min(sh,h-oy);++y) {
            const PF_Pixel* row=src.row(std::min(src.h-1,int((y+.5)/scale)));
            for(int x=0;x<std::min(sw,w-ox);++x) {
                if(gaps && row[std::min(src.w-1,int((x+.5)/scale))].alpha<128) continue;
                const size_t at=size_t(y+oy)*w+x+ox;
                for(int c=0;c<3;++c) made.rgb.plane(c)[at]=picture.plane(c)[size_t(y)*sw+x];
                made.fresh[at]=0;
            }
        }
        std::vector<float> hole=made.fresh;
        // The very edge of a frame is often a dark or soft line: start the new picture a couple of pixels inside it.
        spread(hole,w,h,2);
        filler.fill(made.rgb,hole,std::max(1.f,float(blend*scale)));
        canvas=cache.put(key,std::move(made));
    }
    const Planes& rgb=canvas->rgb; const int w=rgb.w,h=rgb.h;
    const float sx=float(w)/dst.w, sy=float(h)/dst.h;
    std::vector<float> soft=canvas->fresh;
    blur(soft,w,h,std::max(1,int(std::lround(blend*sx))),2);
    const PF_Pixel tint=params[TintColor]->u.cd.value;
    concurrency::parallel_for(0,dst.h,[&](int y) {
        PF_Pixel* d=dst.row(y);
        const int yy=y-top; const PF_Pixel* s=(yy>=0 && yy<src.h)?src.row(yy):nullptr;
        for(int x=0;x<dst.w;++x) {
            const int xx=x-left;
            const bool inside=s && xx>=0 && xx<src.w;
            const float u=(x+.5f)*sx, v=(y+.5f)*sy;
            float m=std::clamp(sample(soft.data(),w,h,u,v)*2.f,0.f,1.f);
            if(!inside) m=1;
            PF_Pixel o{0,0,0,0};
            if(inside) o=s[xx];
            if(m>0) {
                const float r=sample(rgb.plane(0),w,h,u,v)*255, g=sample(rgb.plane(1),w,h,u,v)*255, b=sample(rgb.plane(2),w,h,u,v)*255;
                const float keep=inside?(1-m)*o.alpha/255.f:0.f;
                o.red=byte(r+(o.red-r)*keep); o.green=byte(g+(o.green-g)*keep); o.blue=byte(b+(o.blue-b)*keep); o.alpha=255;
                if(view==ShowNew) {
                    const float k=m*.45f;
                    o.red=byte(o.red+(tint.red-o.red)*k); o.green=byte(o.green+(tint.green-o.green)*k); o.blue=byte(o.blue+(tint.blue-o.blue)*k);
                }
            }
            if(view==NewOnly) o.alpha=byte(o.alpha*m);
            d[x]=o;
        }
    });
}
void release() {cache.clear(); filler.reset();}
const Plugin plugin{"ZT Extend","Paints new background past the edges of the frame, so shakes and zoom-outs never show an edge.",
                    BUILD_VERSION,PF_OutFlag_I_EXPAND_BUFFER,setup,render,release,frameSetup};
}
ZT_AI_ENTRY(plugin)
