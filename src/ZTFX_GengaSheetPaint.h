#pragma once
#include "ZTFX_GengaClean.h"

namespace ztgenga {
struct GPaintPick { GPos paint{}, paper{}; };
struct GSheetPaint {
    float amount=0, outline=.64f, fanRim=0;
    float rgb[3][3]={{198,225,255},{254,255,179},{255,223,192}};
    std::array<GPaintPick,12> picks{};
    struct Fold {GInkArc edge{};GPos inside{};};
    std::array<Fold,9> folds{};
    std::array<GInkArc,2> redMarks{};
};

// Trace both sides of a tapered paint indication. Pair their endpoints
// before filling the loop so an antialiased point has one shared tip.
inline GPos gSheetCurve(const GInkArc& guide,float t,const Img& src){
    GPos a=gBufferPoint(guide.start,src.w,src.h),b=gBufferPoint(guide.end,src.w,src.h);
    GPos c=gBufferPoint(guide.middle,src.w,src.h)*2-(a+b)*.5f;
    float v=1-t;return a*(v*v)+c*(2*t*v)+b*(t*t);
}
inline void gSheetFold(const Img& src,const GSheetPaint::Fold& fold,Plane& shape,float scale,Plane* returnLine){
    if(gLength(gBufferPoint(fold.edge.middle-fold.inside,src.w,src.h))<2*scale)return;
    std::vector<GPos> outer,inner;Plane unused;
    gInkArc(src,fold.edge,unused,unused,scale,&outer);
    GInkArc returnEdge{fold.edge.start,fold.inside,fold.edge.end};
    gInkArc(src,returnEdge,unused,unused,scale,&inner);
    if(outer.empty() && inner.empty())return;
    if(outer.empty()){
        for(size_t i=0;i<inner.size();++i){
            float t=float(i)/(inner.size()-1);
            outer.push_back(inner[i]+gSheetCurve(fold.edge,t,src)-gSheetCurve(returnEdge,t,src));
        }
    }
    if(inner.empty()){
        for(size_t i=0;i<outer.size();++i){
            float t=float(i)/(outer.size()-1);
            inner.push_back(outer[i]+gSheetCurve(returnEdge,t,src)-gSheetCurve(fold.edge,t,src));
        }
    }
    for(size_t i=0;i<inner.size();++i){
        float t=float(i)/(inner.size()-1);
        GPos other=outer[size_t(std::round(t*(outer.size()-1)))];
        float taper=smoothstepf(0,.16f,std::min(t,1-t));
        // Two parallel searches can lock to the same photographed edge on
        // a compressed hold. Keep the measured displacement inside the
        // nominated side and width of the pencil indication.
        GPos width=gSheetCurve(returnEdge,t,src)-gSheetCurve(fold.edge,t,src);
        float width2=gDot(width,width);
        float fraction=width2>.001f?clampf(gDot(inner[i]-other,width)/width2,.60f,1.42f):0;
        inner[i]=other+width*(fraction*taper);
        if(returnLine && i){
            float pressure=.84f*smoothstepf(0,.18f,t)*smoothstepf(0,.08f,1-t);
            gStroke(*returnLine,inner[i-1],inner[i],.49f*scale,pressure);
        }
    }
    outer.insert(outer.end(),inner.rbegin(),inner.rend());
    float low=outer.front().y,high=low;
    for(auto p:outer){low=std::min(low,p.y);high=std::max(high,p.y);}
    std::vector<float> cuts;cuts.reserve(outer.size());
    for(int y=std::max(0,int(std::ceil(low)));y<=std::min(src.h-1,int(high));++y){
        cuts.clear();
        for(size_t i=0;i<outer.size();++i){
            GPos a=outer[i],b=outer[(i+1)%outer.size()];
            if((a.y>y)!=(b.y>y))cuts.push_back(a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y));
        }
        std::sort(cuts.begin(),cuts.end());
        for(size_t k=0;k+1<cuts.size();k+=2)
            for(int x=std::max(0,int(std::floor(cuts[k])));x<=std::min(src.w-1,int(std::ceil(cuts[k+1])));++x)
                shape.at(x,y)=std::max(shape.at(x,y),saturate(.5f+std::min(x-cuts[k],cuts[k+1]-x)));
    }
}

// Grow a connected source colour from the paint pick. The paper pick gives
// the competing tone in the same material. A flat or transparent source
// cannot produce a drawing simply from the position of the two controls.
inline void gPickSheetShape(const Img& src,const GPaintPick& pick,Plane& shapes){
    const int w=src.w,h=src.h;
    const float scale=std::max(.35f,h/360.f);
    GPos a=gBufferPoint(pick.paint,w,h),b=gBufferPoint(pick.paper,w,h);
    if(gLength(a-b)<2*scale || a.x<0 || a.y<0 || a.x>=w || a.y>=h ||
       b.x<0 || b.y<0 || b.x>=w || b.y>=h)return;
    GRgb pigment=gInkPaintAt(src,a,.70f*scale),paper=gInkPaintAt(src,b,.70f*scale);
    float separation=gPaintDistance(pigment,paper,paper,0,0);
    if(separation<9 || !src.row(int(a.y))[int(a.x)].alpha)return;
    float reach=clampf(5*gLength(a-b),48*scale,160*scale);
    int x0=std::max(0,int(a.x-reach)),y0=std::max(0,int(a.y-reach));
    int x1=std::min(w-1,int(a.x+reach)),y1=std::min(h-1,int(a.y+reach));
    const int width=x1-x0+1,height=y1-y0+1;
    std::vector<uint8_t> field(size_t(width)*height);
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
        const auto& px=src.row(y)[x];if(px.alpha<16)continue;
        GRgb c{float(px.red),float(px.green),float(px.blue)};
        float dist=gLength(GPos{float(x),float(y)}-a)/reach;
        float d=gPaintDistance(c,pigment,pigment,0,0);
        float other=gPaintDistance(c,paper,paper,0,0);
        float tolerance=clampf(.50f*separation,13.f,52.f);
        if(d<(.97f-.35f*dist)*other && d<tolerance*(1-.65f*dist*dist))
            field[size_t(y-y0)*width+x-x0]=255;
    }
    const int r=std::max(1,int(1.4f*scale));
    gMorph(field,width,height,r,true);
    gMorph(field,width,height,r,false);
    gComponent(field,width,height,{a.x-x0,a.y-y0});
    // Never draw a border where a large colour island only met the search
    // window. A second, better isolated paint pick can describe that form.
    for(int y=0;y<height;++y)
        if((x0>0 && field[y*width]) || (x1<w-1 && field[y*width+width-1]))return;
    for(int x=0;x<width;++x)
        if((y0>0 && field[x]) || (y1<h-1 && field[(height-1)*width+x]))return;
    Plane mask=gFeather(field,width,height,r);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        float& coverage=shapes.at(x+x0,y+y0);
        coverage=std::max(coverage,smoothstepf(.19f,.81f,mask.at(x,y)));
    }
}

inline void gPrintSheetPaint(const Img& src,const GSheetPaint& p,const float ground[3],
                            bool transparent,std::vector<uint32_t>& out,std::vector<uint8_t>& alpha){
    std::array<Plane,3> shapes;
    const float scale=std::max(.45f,src.h/360.f);
    for(int material=0;material<3;++material){
        shapes[material].init(src.w,src.h);
        for(int j=0;j<4;++j)gPickSheetShape(src,p.picks[material*4+j],shapes[material]);
    }
    Plane graphite,red,erase;graphite.init(src.w,src.h);red.init(src.w,src.h);erase.init(src.w,src.h);
    const int materialForFold[]={0,0,1,1,1,2,0,2,1};
    for(int i=0;i<9;++i)gSheetFold(src,p.folds[i],shapes[materialForFold[i]],scale,(i==4||i==8)?&graphite:nullptr);
    for(const auto& mark:p.redMarks)gInkArc(src,mark,red,erase,scale);
    for(int y=0;y<src.h;++y)for(int x=0;x<src.w;++x){
        size_t i=size_t(y)*src.w+x;
        float paint[3]={ground[0],ground[1],ground[2]},coverage=0;
        for(int m=0;m<3;++m){
            const Plane& mask=shapes[m];float fill=mask.v[i];
            if(!fill)continue;
            float dx=gPlaneTap(mask,{x+scale,float(y)})-gPlaneTap(mask,{x-scale,float(y)});
            float dy=gPlaneTap(mask,{float(x),y+scale})-gPlaneTap(mask,{float(x),y-scale});
            float border=p.outline*saturate(std::sqrt(dx*dx+dy*dy));
            const float pencil[3]={88,165,213};
            for(int k=0;k<3;++k)
                paint[k]=lerpf(paint[k],lerpf(p.rgb[m][k],pencil[k],border),fill);
            coverage+=fill*(1-coverage);
        }
        if(coverage<=0 && red.v[i]<=0 && graphite.v[i]<=0)continue;
        float amount=p.amount*src.row(y)[x].alpha/255.f;
        uint32_t ink=out[i];float rgb[3]={float(ztkage::kgR(ink)),float(ztkage::kgG(ink)),float(ztkage::kgB(ink))};
        float base=alpha[i]/255.f,over=amount*coverage;
        float a=transparent?base+over*(1-base):base;
        const float redPencil[3]={210,72,65};
        float pencil=red.v[i]*amount;
        float lead=graphite.v[i]*amount;
        for(int k=0;k<3;++k){
            if(transparent)rgb[k]+=(paint[k]-ground[k]*(1-coverage))*amount*(1-base);
            else rgb[k]=clampf(rgb[k]+(paint[k]-ground[k])*amount*std::min(1.f,rgb[k]/std::max(1.f,ground[k])),0,255);
            rgb[k]=lerpf(rgb[k],std::min(rgb[k],45.f),lead);
            rgb[k]=lerpf(clampf(rgb[k],0,255),redPencil[k],pencil);
        }
        a=lerpf(a,1.f,pencil);
        a=lerpf(a,1.f,lead);
        out[i]=ztkage::kgPack(int(rgb[0]+.5f),int(rgb[1]+.5f),int(rgb[2]+.5f));alpha[i]=to8(a);
    }
}
}
