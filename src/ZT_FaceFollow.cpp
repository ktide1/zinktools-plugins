// ZT Face Follow - finds the character's head on every frame and moves the picture so the head stays on a
// target point, steadied over the frames around it. For vertical reframes, punch-ins that hold on a face,
// and locking a shaky close-up. No tracking pass, no keyframes.
// The head is found by an anime head detector (deepghs/anime_head_detection, zt_heads.onnx).
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/detect.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 1

namespace {
using namespace ztai;
enum {Input, View, Which, Sensitivity, Target, FollowX, FollowY, Smoothing, Zoom, MatchSize, HeadSize, Edges, Count};
enum {Final=1, HeadFound};
enum {KeepFilled=1, RepeatEdge, Mirror, SeeThrough};
Detector heads(L"zt_heads.onnx",0x48454144u);

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",2,"Final|Show Head Found",Final,View);
    p.menu("Which Head",4,"Biggest|Leftmost|Rightmost|Nearest To Target",PickBiggest,Which);
    p.slider("Sensitivity",0,100,50,Sensitivity,PF_Precision_INTEGER);
    addPoint(p,"Target",50,42,Target);
    p.slider("Follow Sideways",0,100,100,FollowX,PF_Precision_INTEGER);
    p.slider("Follow Up And Down",0,100,100,FollowY,PF_Precision_INTEGER);
    p.slider("Smoothing (frames)",0,16,6,Smoothing,PF_Precision_INTEGER);
    p.slider("Zoom",50,400,125,Zoom,PF_Precision_INTEGER);
    p.box("Match Head Size",false,MatchSize);
    p.slider("Head Size",5,100,35,HeadSize,PF_Precision_INTEGER);
    p.menu("Edges",4,"Keep Frame Filled|Repeat Edge|Mirror|See-Through",KeepFilled,Edges);
    out_data->num_params=Count;
    return p.err;
}

void render(PF_InData* in_data,PF_ParamDef* params[],const Img& src,const Img& dst) {
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h);
    const float minScore=.62f-.5f*number(params,Sensitivity)/100.f;
    float tx=0,ty=0; pointAt(in_data,params,Target,tx,ty);
    const int smoothing=int(number(params,Smoothing)+.5f);
    const Head head=trackHead(in_data,heads,src,choice(params,Which),minScore,smoothing,tx,ty);
    if(choice(params,View)==HeadFound) {
        copy(src,dst);
        const int t=std::max(1,std::max(w,h)/400);
        auto mark=[&](int x,int y,PF_Pixel c) {if(x>=0 && y>=0 && x<w && y<h) *dst.px(x,y)=c;};
        if(head.found) {
            const PF_Pixel c=head.here?PF_Pixel{255,60,255,120}:PF_Pixel{255,255,190,40};      // amber: bridged from other frames
            const int x0=int(head.cx-head.w/2), x1=int(head.cx+head.w/2), y0=int(head.cy-head.h/2), y1=int(head.cy+head.h/2);
            for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) if(x<x0+t || x>x1-t || y<y0+t || y>y1-t) mark(x,y,c);
        }
        const int arm=std::max(6,std::max(w,h)/40);
        for(int i=-arm;i<=arm;++i) for(int k=-t;k<=t;++k) {mark(int(tx)+i,int(ty)+k,PF_Pixel{255,255,70,90}); mark(int(tx)+k,int(ty)+i,PF_Pixel{255,255,70,90});}
        return;
    }
    const int edges=choice(params,Edges);
    float scale=number(params,Zoom)/100.f;
    // With no head anywhere near this frame the picture just sits zoomed about its middle.
    float cx=w*.5f, cy=h*.5f, wantX=w*.5f, wantY=h*.5f;
    if(head.found) {
        if(ticked(params,MatchSize)) scale*=number(params,HeadSize)/100.f*float(h)/std::max(4.f,head.h);
        cx=head.cx; cy=head.cy;
    }
    scale=std::clamp(scale,edges==KeepFilled?1.f:.1f,12.f);
    if(head.found) {
        // Where the head would sit with a plain zoom about the middle, pulled towards the target.
        const float plainX=w*.5f+(cx-w*.5f)*scale, plainY=h*.5f+(cy-h*.5f)*scale;
        wantX=plainX+(tx-plainX)*number(params,FollowX)/100.f;
        wantY=plainY+(ty-plainY)*number(params,FollowY)/100.f;
    }
    // Output pixel p shows source pixel  left + p / scale.
    float left=cx-wantX/scale, top=cy-wantY/scale;
    if(edges==KeepFilled) {
        left=std::clamp(left,0.f,std::max(0.f,float(w)-float(w)/scale));
        top=std::clamp(top,0.f,std::max(0.f,float(h)-float(h)/scale));
    }
    const int mode=edges==Mirror?1:edges==SeeThrough?2:0;
    concurrency::parallel_for(0,h,[&](int y) {
        PF_Pixel* d=dst.row(y);
        const float sy=top+(y+.5f)/scale;
        for(int x=0;x<w;++x) d[x]=pixelAt(src,left+(x+.5f)/scale,sy,mode);
    });
}
void release() {heads.reset();}
const Plugin plugin{"ZT Face Follow","Finds the character's head on every frame and keeps it on a target point, steadied. No tracking pass, no keyframes.",
                    BUILD_VERSION,PF_OutFlag_WIDE_TIME_INPUT,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
