// ZT Erase - takes the character (or anything you click on) out of the shot and paints the background
// back in behind it. ISNet finds the character, MobileSAM the clicked thing, LaMa paints the fill.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/segment.h"
#include "zt_ai/matte.h"
#include "zt_ai/fill.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 2

namespace {
using namespace ztai;
constexpr int pickCount=3;
enum {Input, View, What, Size,
      PickTopic, PickFirst, PickEnd=PickFirst+pickCount*2,
      EdgeTopic, Grow, Blend, EdgeEnd, TintColor, Count};
enum {CleanPlate=1, ShowRemoved, RemovedOnly};
enum {TheCharacter=1, Clicked, Both};
Segmenter segmenter;
ztai::Character character;
Filler filler;
struct Plate {Planes rgb; std::vector<float> hole;};
Cache<Plate> plates(6);

void point(Panel& p,const char* name,int x,int y,int id) {
    p.begin(PF_Param_POINT,name,id);
    p.def.u.td.x_value=p.def.u.td.x_dephault=PF_Fixed(x)<<16; p.def.u.td.y_value=p.def.u.td.y_dephault=PF_Fixed(y)<<16;
    p.def.u.td.restrict_bounds=0; p.add();
}
PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",3,"Clean Background|Show What Gets Removed|Removed Part Only",1,View);
    p.menu("Remove",3,"The Character (Automatic)|What I Click On|Character + What I Click On",1,What);
    p.menu("Click Size",4,"Automatic|Small Part|Bigger Part|Whole Thing",1,Size);
    p.topic("Click Points",PickTopic);
    static const char* names[pickCount][2]={{"Click 1 On","Click 1"},{"Click 2 On","Click 2"},{"Click 3 On","Click 3"}};
    static const int at[pickCount][2]={{50,50},{35,50},{65,50}};
    for(int i=0;i<pickCount;++i) {
        p.box(names[i][0],i==0,PickFirst+i*2);
        point(p,names[i][1],at[i][0],at[i][1],PickFirst+i*2+1);
    }
    p.end(PickEnd);
    p.topic("Edge",EdgeTopic);
    p.slider("Cover Extra (px)",0,80,14,Grow);
    p.slider("Blend Edge (px)",0,40,6,Blend);
    p.end(EdgeEnd);
    p.color("Check Colour",255,40,90,TintColor);
    out_data->num_params=Count;
    return p.err;
}

void render(PF_InData* in,PF_ParamDef* params[],const Img& src,const Img& dst) {
    const float downX=float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    const float downY=float(in->downsample_y.num)/float(std::max<A_long>(1,in->downsample_y.den));
    const int what=choice(params,What), size=choice(params,Size)-1, view=choice(params,View);
    const float grow=number(params,Grow)*downX, blend=number(params,Blend)*downX;
    std::vector<Pick> picks;
    if(what!=TheCharacter) for(int i=0;i<pickCount;++i) if(ticked(params,PickFirst+i*2)) {
        const auto& at=params[PickFirst+i*2+1]->u.td;
        Pick pick;
        pick.x=std::clamp(float(at.x_value)/65536.f*downX/src.w,0.f,1.f);
        pick.y=std::clamp(float(at.y_value)/65536.f*downY/src.h,0.f,1.f);
        picks.push_back(pick);
    }
    uint64_t key=fingerprint(src,0x45524153u)^(uint64_t(what)<<8)^(uint64_t(size)<<12)^(uint64_t(std::lround(grow*10))<<16)^(uint64_t(std::lround(blend*10))<<32);
    for(const Pick& p:picks) {uint32_t bits[2]; std::memcpy(bits,&p.x,8); key=(key^bits[0]^(uint64_t(bits[1])<<32))*0x100000001B3ull;}
    auto plate=plates.find(key);
    if(!plate) {
        // Work at the frame's own size, capped so a 4K frame does not take a minute.
        const double scale=std::min(1.0,2048.0/std::max(src.w,src.h));
        const int w=std::max(1,int(std::lround(src.w*scale))), h=std::max(1,int(std::lround(src.h*scale)));
        Plate made; made.rgb=toPlanes(src,w,h); made.hole.assign(size_t(w)*h,0.f);
        auto add=[&](const float* map,int mw,int mh) {
            const float sx=float(mw)/w, sy=float(mh)/h;
            concurrency::parallel_for(0,h,[&](int y) {
                for(int x=0;x<w;++x) made.hole[size_t(y)*w+x]=std::max(made.hole[size_t(y)*w+x],sample(map,mw,mh,(x+.5f)*sx,(y+.5f)*sy));
            });
        };
        if(what!=Clicked) {auto m=character.get(src); add(m->v.data(),m->w,m->h);}
        if(!picks.empty()) {auto m=segmenter.get(src,picks,size); add(m->v.data(),m->w,m->h);}
        for(float& v:made.hole) v=v>.35f?1.f:0.f;
        // Transparent parts of the layer are holes too, so a cut-out layer gets a full plate.
        for(int y=0;y<h;++y) {const PF_Pixel* row=src.row(std::min(src.h-1,int((y+.5)/scale))); for(int x=0;x<w;++x) if(row[std::min(src.w-1,int((x+.5)/scale))].alpha<128) made.hole[size_t(y)*w+x]=1;}
        spread(made.hole,w,h,int(std::lround(grow*scale)));
        filler.fill(made.rgb,made.hole,std::max(1.f,float(blend*scale)));
        plate=plates.put(key,std::move(made));
    }
    const Planes& rgb=plate->rgb; const int w=rgb.w,h=rgb.h;
    const float sx=float(w)/src.w, sy=float(h)/src.h;
    const PF_Pixel tint=params[TintColor]->u.cd.value;
    std::vector<float> soft=plate->hole;
    blur(soft,w,h,std::max(1,int(std::lround(blend*sx))),2);
    concurrency::parallel_for(0,std::min(src.h,dst.h),[&](int y) {
        const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
        for(int x=0;x<std::min(src.w,dst.w);++x) {
            const float u=(x+.5f)*sx, v=(y+.5f)*sy;
            const float m=std::clamp(sample(soft.data(),w,h,u,v)*2.f,0.f,1.f);
            PF_Pixel o=s[x];
            if(view==ShowRemoved) {
                const float k=m*.6f;
                o.red=byte(o.red+(tint.red-o.red)*k); o.green=byte(o.green+(tint.green-o.green)*k); o.blue=byte(o.blue+(tint.blue-o.blue)*k);
            } else if(view==RemovedOnly) o.alpha=byte(s[x].alpha*m);
            else if(m>0) {
                const float r=sample(rgb.plane(0),w,h,u,v)*255, g=sample(rgb.plane(1),w,h,u,v)*255, b=sample(rgb.plane(2),w,h,u,v)*255;
                o.red=byte(o.red+(r-o.red)*m); o.green=byte(o.green+(g-o.green)*m); o.blue=byte(o.blue+(b-o.blue)*m);
                o.alpha=byte(std::max(float(o.alpha),255*m));
            }
            d[x]=o;
        }
    });
}
void release() {plates.clear(); segmenter.reset(); character.reset(); filler.reset();}
const Plugin plugin{"ZT Erase","Removes the character, or anything you click on, and paints the background back in behind it.",
                    BUILD_VERSION,0,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
