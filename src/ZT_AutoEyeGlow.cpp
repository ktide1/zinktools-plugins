// ZT Auto Eye Glow - finds the eyes on every frame by itself and makes them glow: tinted iris, bloom,
// an anamorphic streak and a light trail that follows the eyes through the shot. No masks, no tracking.
// The eyes are found by an anime eye detector (deepghs/anime_eye_detection, zt_eyes.onnx).
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/detect.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 1

namespace {
using namespace ztai;
enum {Input, View, Which, Sensitivity, FillMissed,
      ColourTopic, ColourFrom, GlowColour, IrisTint, Core, ColourEnd,
      GlowTopic, GlowSize, GlowStrength, Streak, StreakGain, GlowEnd,
      TrailTopic, TrailFrames, TrailWidth, TrailGain, TrailEnd,
      Flicker, FlickerSpeed, Count};
enum {Final=1, GlowOnly, EyesFound};
enum {AllEyes=1, BiggestTwo, LeftOne, RightOne};
Detector eyes(L"zt_eyes.onnx",0x45594553u);

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",3,"Final|Glow Only|Show Eyes Found",Final,View);
    p.menu("Which Eyes",4,"All Eyes|Biggest Two|Left One|Right One",AllEyes,Which);
    p.slider("Sensitivity",0,100,50,Sensitivity,PF_Precision_INTEGER);
    p.box("Fill Missed Frames",true,FillMissed);
    p.topic("Colour",ColourTopic,true);
    p.menu("Colour From",2,"Picked Colour|Eye's Own Colour",1,ColourFrom);
    p.color("Glow Colour",60,200,255,GlowColour);
    p.slider("Iris Tint",0,100,70,IrisTint,PF_Precision_INTEGER);
    p.slider("Core Brightness",0,200,100,Core,PF_Precision_INTEGER);
    p.end(ColourEnd);
    p.topic("Glow",GlowTopic,true);
    p.slider("Glow Size",0,400,100,GlowSize,PF_Precision_INTEGER);
    p.slider("Glow Strength",0,300,100,GlowStrength,PF_Precision_INTEGER);
    p.slider("Streak Length",0,400,60,Streak,PF_Precision_INTEGER);
    p.slider("Streak Strength",0,300,100,StreakGain,PF_Precision_INTEGER);
    p.end(GlowEnd);
    p.topic("Light Trail",TrailTopic);
    p.slider("Trail Length (frames)",0,16,0,TrailFrames,PF_Precision_INTEGER);
    p.slider("Trail Width",10,300,100,TrailWidth,PF_Precision_INTEGER);
    p.slider("Trail Strength",0,300,100,TrailGain,PF_Precision_INTEGER);
    p.end(TrailEnd);
    p.slider("Flicker",0,100,0,Flicker,PF_Precision_INTEGER);
    p.slider("Flicker Speed",1,30,8,FlickerSpeed);
    out_data->num_params=Count;
    return p.err;
}

struct Eye {
    Box box; float colour[3]{1,1,1};
    std::vector<std::array<float,2>> path;       // centre now, then one frame back, two frames back ...
};
float distance(const Box& a,const Box& b) {return std::hypot(a.cx()-b.cx(),a.cy()-b.cy());}
// The box in `boxes` that is this eye one frame away: closest centre, similar size.
const Box* follow(const std::vector<Box>& boxes,const Box& from,float reach,float minScore) {
    const Box* best=nullptr; float bestD=reach;
    for(const Box& b:boxes) {
        if(b.score<minScore) continue;
        const float ratio=b.w/std::max(1.f,from.w);
        if(ratio<.5f || ratio>2.f) continue;
        const float d=distance(b,from);
        if(d<bestD) {bestD=d; best=&b;}
    }
    return best;
}

void render(PF_InData* in_data,PF_ParamDef* params[],const Img& src,const Img& dst) {
    const int view=choice(params,View), w=std::min(src.w,dst.w), h=std::min(src.h,dst.h);
    copy(src,dst);
    const float minScore=.62f-.5f*number(params,Sensitivity)/100.f;
    const auto now=eyes.find(src);
    std::vector<Box> boxes;
    for(const Box& b:now->boxes) if(b.score>=minScore) boxes.push_back(b);
    const float reach=.10f*float(std::max(w,h));
    // An eye the detector lost for one frame (a blink of the network, not of the character): if it is
    // there both one frame earlier and one frame later, it goes halfway between the two.
    if(ticked(params,FillMissed)) {
        const auto before=seenAway(in_data,eyes,src,-1), after=seenAway(in_data,eyes,src,1);
        if(before && after && !cutBetween(*before,*now) && !cutBetween(*now,*after))
            for(const Box& a:before->boxes) {
                if(a.score<minScore) continue;
                const Box* b=follow(after->boxes,a,reach*2,minScore);
                if(!b) continue;
                Box mid; mid.x=(a.x+b->x)/2; mid.y=(a.y+b->y)/2; mid.w=(a.w+b->w)/2; mid.h=(a.h+b->h)/2; mid.score=std::min(a.score,b->score);
                bool have=false;
                for(const Box& c:boxes) if(distance(c,mid)<std::max(mid.w,mid.h)) {have=true; break;}
                if(!have) boxes.push_back(mid);
            }
    }
    std::sort(boxes.begin(),boxes.end(),[](const Box& a,const Box& b){return a.w*a.h>b.w*b.h;});
    const int which=choice(params,Which);
    if(which!=AllEyes && boxes.size()>2) boxes.resize(2);
    if((which==LeftOne || which==RightOne) && boxes.size()==2) {
        const bool firstIsLeft=boxes[0].cx()<boxes[1].cx();
        boxes.erase(boxes.begin()+((which==LeftOne)==firstIsLeft?1:0));
    }
    if(view==EyesFound) {
        for(const Box& b:boxes) {
            const int x0=std::clamp(int(b.x),0,w-1), x1=std::clamp(int(b.x+b.w),0,w-1), y0=std::clamp(int(b.y),0,h-1), y1=std::clamp(int(b.y+b.h),0,h-1);
            const int t=std::max(1,std::max(w,h)/500);
            const PF_Pixel mark{255,60,255,120};
            for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x)
                if(x<x0+t || x>x1-t || y<y0+t || y>y1-t) *dst.px(x,y)=mark;
        }
        return;
    }
    if(boxes.empty()) {
        if(view==GlowOnly) for(int y=0;y<h;++y) std::memset(dst.row(y),0,size_t(w)*sizeof(PF_Pixel));
        return;
    }
    const PF_Pixel picked=params[GlowColour]->u.cd.value;
    const bool own=choice(params,ColourFrom)==2;
    const float tint=number(params,IrisTint)/100.f, core=number(params,Core)/100.f;
    float flicker=1;
    if(const float amount=number(params,Flicker)/100.f; amount>0) {
        const double t=seconds(in_data)*double(number(params,FlickerSpeed));
        flicker=1-amount*.75f*float(.5+.5*std::sin(t*6.2832+2.0*std::sin(t*2.31)));
    }
    float biggest=1; for(const Box& b:boxes) biggest=std::max(biggest,b.w);
    // The glow is worked out on a coarser grid, so a big soft bloom costs the same as a small one.
    // Small eyes in a wide shot still get a glow you can see: the size never drops below a share of the frame.
    const float radius=std::max(1.f,std::max(biggest*.30f,float(std::max(w,h))*.008f)*number(params,GlowSize)/100.f);
    const int cell=std::clamp(int(std::ceil(radius/8.f)),1,12);
    const int gw=(w+cell-1)/cell, gh=(h+cell-1)/cell;
    std::array<std::vector<float>,3> emit,trail;
    for(auto& m:emit) m.assign(size_t(gw)*gh,0.f);
    std::vector<Eye> found;
    for(const Box& b:boxes) {
        Eye eye; eye.box=b;
        const float cx=b.cx(), cy=b.cy(), rx=b.w*.58f, ry=b.h*.62f;
        const int x0=std::clamp(int(cx-rx*1.15f),0,w-1), x1=std::clamp(int(cx+rx*1.15f)+1,0,w-1);
        const int y0=std::clamp(int(cy-ry*1.15f),0,h-1), y1=std::clamp(int(cy+ry*1.15f)+1,0,h-1);
        // Skin around the eye: the average of the pixels on the edge of the area.
        double sr=0,sg=0,sb=0; int sn=0;
        auto ring=[&](int x,int y){const PF_Pixel* p=src.px(x,y); sr+=p->red; sg+=p->green; sb+=p->blue; ++sn;};
        for(int x=x0;x<=x1;++x) {ring(x,y0); ring(x,y1);}
        for(int y=y0;y<=y1;++y) {ring(x0,y); ring(x1,y);}
        const float skin[3]={float(sr/sn),float(sg/sn),float(sb/sn)};
        const int bw=x1-x0+1, bh=y1-y0+1;
        std::vector<float> mask(size_t(bw)*bh,0.f);
        double cr=0,cg=0,cb=0,cw=0;
        for(int y=y0;y<=y1;++y) {
            const PF_Pixel* s=src.row(y);
            for(int x=x0;x<=x1;++x) {
                const float ex=(x+.5f-cx)/rx, ey=(y+.5f-cy)/ry;
                const float inside=1-smooth(.62f,1.0f,ex*ex+ey*ey);
                if(inside<=0) continue;
                const float r=s[x].red, g=s[x].green, bl=s[x].blue;
                const float mx=std::max(r,std::max(g,bl)), mn=std::min(r,std::min(g,bl));
                const float sat=mx>0?(mx-mn)/mx:0.f;
                const float away=std::max(std::abs(r-skin[0]),std::max(std::abs(g-skin[1]),std::abs(bl-skin[2])))/255.f;
                const float white=smooth(.72f,.90f,mn/255.f)*(1-smooth(.10f,.30f,sat));
                const float m=inside*smooth(.10f,.26f,away)*(1-white);
                mask[size_t(y-y0)*bw+(x-x0)]=m;
                const float k=m*sat*sat;
                cr+=r*k; cg+=g*k; cb+=bl*k; cw+=k;
            }
        }
        float colour[3]={picked.red/255.f,picked.green/255.f,picked.blue/255.f};
        if(own && cw>1e-3) {
            float c[3]={float(cr/cw),float(cg/cw),float(cb/cw)};
            const float top=std::max(c[0],std::max(c[1],c[2]));
            if(top>8) for(int i=0;i<3;++i) colour[i]=std::pow(c[i]/top,1.35f);     // the eye's hue, pushed to full brightness
        }
        for(int i=0;i<3;++i) eye.colour[i]=colour[i];
        // A small eye gives off as much light as a big one would at this glow size.
        double area=0; for(float m:mask) area+=m;
        const float cells=float(area)/float(cell*cell), reachCells=std::max(1.f,radius/cell);
        const float share=std::clamp(2.4f*reachCells*reachCells/std::max(1.f,cells),1.f,24.f)/float(cell*cell);
        for(int y=y0;y<=y1;++y) {
            const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
            for(int x=x0;x<=x1;++x) {
                const float m=mask[size_t(y-y0)*bw+(x-x0)];
                if(m<=0) continue;
                const float lum=(s[x].red*.3f+s[x].green*.59f+s[x].blue*.11f)/255.f;
                const float k=m*tint;
                const float channel[3]={float(s[x].red),float(s[x].green),float(s[x].blue)};
                A_u_char* out[3]={&d[x].red,&d[x].green,&d[x].blue};
                for(int i=0;i<3;++i) {
                    const float lit=colour[i]*255.f*(.30f+.70f*lum);
                    float v=channel[i]+(lit-channel[i])*k;
                    v+=colour[i]*255.f*m*core*flicker*(.25f+.45f*lum);
                    *out[i]=byte(v);
                }
                const size_t g=size_t(y/cell)*gw+x/cell;
                for(int i=0;i<3;++i) emit[i][g]+=colour[i]*m*share;
            }
        }
        eye.path.push_back({cx,cy});
        found.push_back(std::move(eye));
    }
    // Where each eye was on the frames before this one.
    const int trailFrames=int(number(params,TrailFrames)+.5f);
    if(trailFrames>0) {
        std::vector<Box> last; std::vector<int> missed(found.size(),0);
        for(const Eye& e:found) last.push_back(e.box);
        auto previous=now;
        for(int k=1;k<=trailFrames;++k) {
            const auto seen=seenAway(in_data,eyes,src,-k);
            if(!seen || cutBetween(*previous,*seen)) break;
            bool any=false;
            for(size_t i=0;i<found.size();++i) {
                if(missed[i]>1) continue;
                if(const Box* b=follow(seen->boxes,last[i],reach*1.6f,minScore*.7f)) {
                    last[i]=*b; missed[i]=0; found[i].path.push_back({b->cx(),b->cy()}); any=true;
                } else ++missed[i];
            }
            if(!any) break;
            previous=seen;
        }
    }
    const float strength=number(params,GlowStrength)/100.f*flicker;
    const float streakLength=number(params,Streak)/100.f, streakGain=number(params,StreakGain)/100.f*flicker;
    std::array<std::vector<float>,3> wide=emit, streak;
    const int ra=std::max(1,int(radius/cell+.5f));
    for(auto& m:emit) blur(m,gw,gh,ra,3);
    for(auto& m:wide) blur(m,gw,gh,ra*3,3);
    const bool streaks=streakLength>0 && streakGain>0;
    if(streaks) {
        streak=emit;
        const int len=std::max(1,int(biggest*streakLength*2.2f/cell+.5f));
        for(auto& m:streak) blurAcross(m,gw,gh,len,3);
    }
    bool trails=false;
    float trailRadius=1;
    if(trailFrames>0) {
        for(auto& m:trail) m.assign(size_t(gw)*gh,0.f);
        float eyeHeight=1; for(const Eye& e:found) eyeHeight=std::max(eyeHeight,e.box.h);
        trailRadius=std::max(1.f,std::max(eyeHeight*.22f,float(std::max(w,h))*.004f)*number(params,TrailWidth)/100.f/cell);
        for(const Eye& e:found) {
            const size_t n=e.path.size();
            for(size_t i=0;i+1<n;++i) {
                const float ax=e.path[i][0]/cell, ay=e.path[i][1]/cell, bx=e.path[i+1][0]/cell, by=e.path[i+1][1]/cell;
                const float len=std::hypot(bx-ax,by-ay);
                const int steps=std::max(1,int(len*2));
                for(int s=0;s<steps;++s) {
                    const float t=(s+.5f)/steps, age=(float(i)+t)/float(std::max<size_t>(1,n-1));
                    const int gx=int(ax+(bx-ax)*t), gy=int(ay+(by-ay)*t);
                    if(gx<0 || gy<0 || gx>=gw || gy>=gh) continue;
                    const float fade=std::pow(1-age,1.4f)*len/steps;
                    for(int c=0;c<3;++c) trail[c][size_t(gy)*gw+gx]+=e.colour[c]*fade;
                }
                trails=true;
            }
        }
        if(trails) for(auto& m:trail) blur(m,gw,gh,int(trailRadius+.5f),3);
    }
    const float trailGain=number(params,TrailGain)/100.f*flicker*(2*trailRadius+1)*2.0f;
    const float streakScale=streaks?std::max(1.f,biggest*streakLength*2.2f/cell)*.22f:0.f;
    concurrency::parallel_for(0,h,[&](int y) {
        PF_Pixel* d=dst.row(y);
        const float v=(y+.5f)/cell;
        for(int x=0;x<w;++x) {
            const float u=(x+.5f)/cell;
            float glow[3];
            for(int c=0;c<3;++c) {
                float g=(sample(emit[c].data(),gw,gh,u,v)*1.25f+sample(wide[c].data(),gw,gh,u,v)*3.2f)*strength;
                if(streaks) g+=sample(streak[c].data(),gw,gh,u,v)*streakScale*streakGain;
                if(trails) g+=sample(trail[c].data(),gw,gh,u,v)*trailGain;
                glow[c]=std::clamp(g,0.f,1.f);
            }
            if(view==GlowOnly) {
                const float a=std::max(glow[0],std::max(glow[1],glow[2]));
                d[x].alpha=byte(a*255); d[x].red=byte(glow[0]*255); d[x].green=byte(glow[1]*255); d[x].blue=byte(glow[2]*255);
                continue;
            }
            // Screen the glow over the picture; where the layer is see-through the glow adds its own alpha.
            const float top=std::max(glow[0],std::max(glow[1],glow[2]));
            if(top<=0.002f) continue;
            d[x].red=byte(d[x].red+(255-d[x].red)*glow[0]);
            d[x].green=byte(d[x].green+(255-d[x].green)*glow[1]);
            d[x].blue=byte(d[x].blue+(255-d[x].blue)*glow[2]);
            if(d[x].alpha<255) d[x].alpha=byte(d[x].alpha+(255-d[x].alpha)*top);
        }
    });
}
void release() {eyes.reset();}
const Plugin plugin{"ZT Auto Eye Glow","Finds the eyes on every frame and makes them glow, with a streak and a light trail. No masks, no tracking.",
                    BUILD_VERSION,PF_OutFlag_WIDE_TIME_INPUT,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
