// ZT Head Stick - finds heads on every frame and sticks something to them: another layer (a sticker, an
// emoji, a hat), a blur, pixels, a colour block, an eye bar, or a spotlight that dims everything else.
// It follows the head by itself, so there is no tracking pass and nothing to keyframe.
// The head is found by an anime head detector (deepghs/anime_head_detection, zt_heads.onnx).
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/detect.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 1

namespace {
using namespace ztai;
enum {Input, View, Mode, Which, Sensitivity, Smoothing,
      PlaceTopic, Size, OffsetX, OffsetY, Shape, Feather, PlaceEnd,
      StickerTopic, Sticker, Rotation, Opacity, StickerEnd,
      Amount, Colour, Count};
enum {Final=1, HeadFound};
enum {StickerMode=1, BlurMode, PixelMode, BlockMode, EyeBarMode, SpotMode};
enum {AllHeads=1, Biggest, Leftmost, Rightmost};
enum {Oval=1, BoxShape};
Detector heads(L"zt_heads.onnx",0x48454144u);

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",2,"Final|Show Heads Found",Final,View);
    p.menu("Put On The Head",6,"Sticker Layer|Blur|Pixelate|Colour Block|Eye Bar|Spotlight",PixelMode,Mode);
    p.menu("Which Heads",4,"All Heads|Biggest|Leftmost|Rightmost",AllHeads,Which);
    p.slider("Sensitivity",0,100,50,Sensitivity,PF_Precision_INTEGER);
    p.slider("Smoothing (frames)",0,12,2,Smoothing,PF_Precision_INTEGER);
    p.topic("Placement",PlaceTopic,true);
    p.slider("Size",10,400,100,Size,PF_Precision_INTEGER);
    p.slider("Move Sideways",-200,200,0,OffsetX,PF_Precision_INTEGER);
    p.slider("Move Up Or Down",-200,200,0,OffsetY,PF_Precision_INTEGER);
    p.menu("Shape",2,"Oval|Box",Oval,Shape);
    p.slider("Soft Edge",0,100,20,Feather,PF_Precision_INTEGER);
    p.end(PlaceEnd);
    p.topic("Sticker",StickerTopic,true);
    p.begin(PF_Param_LAYER,"Sticker Layer",Sticker); p.def.u.ld.dephault=PF_LayerDefault_NONE; p.add();
    p.slider("Sticker Rotation",-180,180,0,Rotation,PF_Precision_INTEGER);
    p.slider("Sticker Opacity",0,100,100,Opacity,PF_Precision_INTEGER);
    p.end(StickerEnd);
    p.slider("Amount",0,100,60,Amount,PF_Precision_INTEGER);
    p.color("Colour",0,0,0,Colour);
    out_data->num_params=Count;
    return p.err;
}

void render(PF_InData* in_data,PF_ParamDef* params[],const Img& src,const Img& dst) {
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h);
    copy(src,dst);
    const float minScore=.62f-.5f*number(params,Sensitivity)/100.f;
    const int smoothing=int(number(params,Smoothing)+.5f), which=choice(params,Which), mode=choice(params,Mode);
    std::vector<Head> found;
    if(which==AllHeads) {
        const auto now=heads.find(src);
        for(const Box& b:now->boxes) {
            if(b.score<minScore || found.size()>=8) continue;
            const Head head=trackHead(in_data,heads,src,PickNearest,minScore,smoothing,b.cx(),b.cy());
            if(head.found && head.here) found.push_back(head);
        }
        // A head the detector missed on this one frame is still covered: bridge it from the frames around.
        if(found.empty()) {
            const Head head=trackHead(in_data,heads,src,PickBiggest,minScore,smoothing,0,0);
            if(head.found) found.push_back(head);
        }
    } else {
        const Head head=trackHead(in_data,heads,src,which==Biggest?PickBiggest:which==Leftmost?PickLeft:PickRight,minScore,smoothing,0,0);
        if(head.found) found.push_back(head);
    }
    if(choice(params,View)==HeadFound) {
        const int t=std::max(1,std::max(w,h)/400);
        for(const Head& head:found) {
            const PF_Pixel c=head.here?PF_Pixel{255,60,255,120}:PF_Pixel{255,255,190,40};
            const int x0=int(head.cx-head.w/2), x1=int(head.cx+head.w/2), y0=int(head.cy-head.h/2), y1=int(head.cy+head.h/2);
            for(int y=std::max(0,y0);y<=std::min(h-1,y1);++y) for(int x=std::max(0,x0);x<=std::min(w-1,x1);++x)
                if(x<x0+t || x>x1-t || y<y0+t || y>y1-t) *dst.px(x,y)=c;
        }
        return;
    }
    if(found.empty()) return;
    const float size=number(params,Size)/100.f, feather=number(params,Feather)/100.f, amount=number(params,Amount)/100.f;
    const bool box=choice(params,Shape)==BoxShape;
    const PF_Pixel colour=params[Colour]->u.cd.value;

    if(mode==StickerMode) {
        PF_ParamDef layer{};
        if(PF_CHECKOUT_PARAM(in_data,Sticker,in_data->current_time,in_data->time_step,in_data->time_scale,&layer)!=PF_Err_NONE) return;
        if(layer.u.ld.data && layer.u.ld.width>0 && layer.u.ld.height>0) {
            Img sticker; sticker.init(&layer.u.ld);
            const float opacity=number(params,Opacity)/100.f, angle=number(params,Rotation)*3.14159265f/180.f;
            const float ca=std::cos(angle), sa=std::sin(angle);
            for(const Head& head:found) {
                // The sticker is as wide as the head at Size 100, keeping its own shape.
                const float sw=std::max(2.f,head.w*size), sh=sw*float(sticker.h)/float(sticker.w);
                const float cx=head.cx+head.w*number(params,OffsetX)/100.f, cy=head.cy+head.h*number(params,OffsetY)/100.f;
                const float reach=.5f*std::hypot(sw,sh)+1;
                const int x0=std::clamp(int(cx-reach),0,w-1), x1=std::clamp(int(cx+reach)+1,0,w-1), y0=std::clamp(int(cy-reach),0,h-1), y1=std::clamp(int(cy+reach)+1,0,h-1);
                const float perPixel=float(sticker.w)/sw;                  // sticker pixels per output pixel
                const int taps=std::clamp(int(std::ceil(perPixel)),1,4);
                concurrency::parallel_for(y0,y1+1,[&](int y) {
                    PF_Pixel* d=dst.row(y);
                    for(int x=x0;x<=x1;++x) {
                        float a=0,r=0,g=0,b=0;
                        for(int j=0;j<taps;++j) for(int i=0;i<taps;++i) {
                            const float dx=x+(i+.5f)/taps-cx, dy=y+(j+.5f)/taps-cy;
                            const float u=(dx*ca+dy*sa)/sw+.5f, v=(-dx*sa+dy*ca)/sh+.5f;
                            if(u<0 || v<0 || u>1 || v>1) continue;
                            const PF_Pixel s=pixelAt(sticker,u*sticker.w,v*sticker.h,2);
                            a+=s.alpha; r+=float(s.red)*s.alpha; g+=float(s.green)*s.alpha; b+=float(s.blue)*s.alpha;
                        }
                        if(a<=0) continue;
                        const float cover=a/(255.f*taps*taps)*opacity;
                        const float under=d[x].alpha/255.f, out=cover+under*(1-cover);
                        if(out<=0) continue;
                        d[x].red=byte((r/a*cover+d[x].red*under*(1-cover))/out);
                        d[x].green=byte((g/a*cover+d[x].green*under*(1-cover))/out);
                        d[x].blue=byte((b/a*cover+d[x].blue*under*(1-cover))/out);
                        d[x].alpha=byte(out*255);
                    }
                });
            }
        }
        PF_CHECKIN_PARAM(in_data,&layer);
        return;
    }

    // Everything else works through a soft mask around each head.
    std::vector<float> mask(size_t(w)*h,0.f);
    int bx0=w,by0=h,bx1=-1,by1=-1; float widest=1;
    for(const Head& head:found) {
        float rx=head.w*.5f*size, ry=head.h*.5f*size;
        float cx=head.cx+head.w*number(params,OffsetX)/100.f, cy=head.cy+head.h*number(params,OffsetY)/100.f;
        bool rect=box;
        if(mode==EyeBarMode) {rx=head.w*.46f*size; ry=head.h*.09f*size; cy+=head.h*.12f; rect=true;}     // eyes sit a little below the middle of the head
        if(mode==SpotMode) {rx*=1.5f; ry*=1.5f;}
        widest=std::max(widest,head.w*size);
        const int x0=std::clamp(int(cx-rx)-1,0,w-1), x1=std::clamp(int(cx+rx)+1,0,w-1), y0=std::clamp(int(cy-ry)-1,0,h-1), y1=std::clamp(int(cy+ry)+1,0,h-1);
        bx0=std::min(bx0,x0); bx1=std::max(bx1,x1); by0=std::min(by0,y0); by1=std::max(by1,y1);
        const float soft=std::max(.02f,mode==EyeBarMode?.04f:mode==SpotMode?std::max(.35f,feather):feather);
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
            const float ex=std::abs(x+.5f-cx)/rx, ey=std::abs(y+.5f-cy)/ry;
            const float d=rect?std::max(ex,ey):std::sqrt(ex*ex+ey*ey);
            float& m=mask[size_t(y)*w+x];
            m=std::max(m,1-smooth(1-soft,1.f,d));
        }
    }
    if(bx1<bx0) return;
    if(mode==SpotMode) {
        const float dim=1-amount*.85f;
        concurrency::parallel_for(0,h,[&](int y) {
            PF_Pixel* d=dst.row(y);
            for(int x=0;x<w;++x) {
                const float k=dim+(1-dim)*mask[size_t(y)*w+x];
                d[x].red=byte(d[x].red*k); d[x].green=byte(d[x].green*k); d[x].blue=byte(d[x].blue*k);
            }
        });
        return;
    }
    const int bw=bx1-bx0+1, bh=by1-by0+1;
    std::array<std::vector<float>,3> soft;
    if(mode==BlurMode) {
        // Blurred with room around the area, so the blur does not stop dead at its edge.
        const int radius=std::max(1,int(widest*.12f*amount+.5f));
        const int px0=std::max(0,bx0-radius*2), px1=std::min(w-1,bx1+radius*2), py0=std::max(0,by0-radius*2), py1=std::min(h-1,by1+radius*2);
        const int pw=px1-px0+1, ph=py1-py0+1;
        for(int c=0;c<3;++c) soft[c].resize(size_t(pw)*ph);
        for(int y=0;y<ph;++y) {
            const PF_Pixel* s=src.row(py0+y)+px0;
            for(int x=0;x<pw;++x) {soft[0][size_t(y)*pw+x]=s[x].red; soft[1][size_t(y)*pw+x]=s[x].green; soft[2][size_t(y)*pw+x]=s[x].blue;}
        }
        for(auto& m:soft) blur(m,pw,ph,radius,3);
        concurrency::parallel_for(by0,by1+1,[&](int y) {
            PF_Pixel* d=dst.row(y);
            for(int x=bx0;x<=bx1;++x) {
                const float m=mask[size_t(y)*w+x]; if(m<=0) continue;
                const size_t i=size_t(y-py0)*pw+(x-px0);
                d[x].red=byte(d[x].red+(soft[0][i]-d[x].red)*m); d[x].green=byte(d[x].green+(soft[1][i]-d[x].green)*m); d[x].blue=byte(d[x].blue+(soft[2][i]-d[x].blue)*m);
            }
        });
        return;
    }
    if(mode==PixelMode) {
        // Blocks are lined up to the frame, not to the head, so they do not swim as the head moves a pixel.
        const int block=std::max(2,int(widest*(.04f+.16f*amount)+.5f));
        for(int gy=by0/block*block;gy<=by1;gy+=block) for(int gx=bx0/block*block;gx<=bx1;gx+=block) {
            const int x0=std::max(0,gx), x1=std::min(w,gx+block), y0=std::max(0,gy), y1=std::min(h,gy+block);
            double r=0,g=0,b=0; int n=0;
            for(int y=y0;y<y1;++y) {const PF_Pixel* s=src.row(y); for(int x=x0;x<x1;++x) {r+=s[x].red; g+=s[x].green; b+=s[x].blue; ++n;}}
            if(!n) continue;
            const float mr=float(r/n), mg=float(g/n), mb=float(b/n);
            // One coverage for the whole block (from its middle), so blocks stay whole squares.
            const float m=mask[size_t(std::min(h-1,gy+block/2))*w+std::min(w-1,gx+block/2)]>.35f?1.f:0.f;
            if(m<=0) continue;
            for(int y=y0;y<y1;++y) {PF_Pixel* d=dst.row(y); for(int x=x0;x<x1;++x) {d[x].red=byte(mr); d[x].green=byte(mg); d[x].blue=byte(mb);}}
        }
        return;
    }
    // Colour Block and Eye Bar.
    const float strength=mode==EyeBarMode?1.f:std::max(.05f,amount/.6f>1?1.f:amount/.6f);
    concurrency::parallel_for(by0,by1+1,[&](int y) {
        PF_Pixel* d=dst.row(y);
        for(int x=bx0;x<=bx1;++x) {
            const float m=mask[size_t(y)*w+x]*strength; if(m<=0) continue;
            d[x].red=byte(d[x].red+(colour.red-d[x].red)*m); d[x].green=byte(d[x].green+(colour.green-d[x].green)*m); d[x].blue=byte(d[x].blue+(colour.blue-d[x].blue)*m);
        }
    });
}
void release() {heads.reset();}
const Plugin plugin{"ZT Head Stick","Finds heads on every frame and sticks a layer, blur, pixels, an eye bar or a spotlight to them. No tracking pass.",
                    BUILD_VERSION,PF_OutFlag_WIDE_TIME_INPUT,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
