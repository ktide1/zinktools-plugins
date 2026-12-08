#pragma once
#include "library.h"
#include <array>
namespace ipart {
using iplib::Stamp;
struct Color {float r,g,b,a;};
struct Texture {unsigned w=0,h=0;std::vector<Color> pixels;};
inline float clamp01(float x){return std::clamp(x,0.f,1.f);}
inline float stroke(float d,float width){return clamp01((width-std::abs(d))*45+.5f);}
inline float segment(float x,float y,float ax,float ay,float bx,float by,float w){
    float dx=bx-ax,dy=by-ay,t=clamp01(((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy));
    return clamp01((w-std::hypot(x-ax-t*dx,y-ay-t*dy))*45+.5f);
}
inline Color ink(Stamp shape,float x,float y){
    float r=std::hypot(x,y),a=std::atan2(y,x),u=std::abs(x),v=std::abs(y),mask=0;
    float tone=clamp01(.78f-.22f*y-.12f*x);const float tau=6.2831853f;
    auto solid=[](float d){return clamp01(d*50+.5f);};
    switch(shape){
    case Stamp::Orb:mask=clamp01(1-r*r);mask*=mask;tone=1;break;
    case Stamp::Needle:mask=solid(1-u-5.4f*v);tone=.7f+.3f*(1-u);break;
    case Stamp::Cinder:case Stamp::Rock:case Stamp::Debris:{
        float edge=.7f+.10f*cos(3*a+.7f)+.12f*sin(5*a)+.055f*cos(7*a);
        mask=solid(edge-std::hypot(x,y*(shape==Stamp::Debris?1.9f:1.1f)));
        tone=(x+y<-.2f?.98f:x-.8f*y<.14f?.7f:.46f);break;}
    case Stamp::Flame:{float cy=y+.04f,cx=x+.19f*sin(4*y);float d=1-(cx*cx/(.24f*std::max(.08f,1+cy))+cy*cy);
        mask=solid(d)*clamp01(d*2);tone=.55f+.45f*clamp01(1-std::hypot(cx*2.7f,cy-.4f));break;}
    case Stamp::Ember:mask=clamp01(1-r)*.45f+solid(.45f-u*1.3f-v)*.55f;tone=1;break;
    case Stamp::Smoke:{float edge=.81f+.11f*sin(3*a)+.06f*cos(5*a);
        mask=.48f*clamp01((edge-r)*1.8f);mask*=.75f+.25f*sin(x*8+sin(y*9));tone=.83f;break;}
    case Stamp::Drop:mask=solid(1-x*x/(.29f*std::max(.08f,1+y))-y*y);tone=clamp01(tone+.2f*stroke(std::hypot(x+.12f,y-.06f),.09f));break;
    case Stamp::Bubble:case Stamp::Ring:case Stamp::Ripple:{
        float rad=std::hypot(x,shape==Stamp::Ripple?y*2.1f:y);
        mask=stroke(rad-.74f,shape==Stamp::Ring?.095f:.045f);
        if(shape==Stamp::Bubble){mask=std::max(mask*.65f,stroke(rad-.63f,.045f)*solid(-.24f-y)*solid(-.05f-x));mask+=.12f*clamp01(1-rad);}
        else if(shape==Stamp::Ripple)mask=std::max(mask,stroke(rad-.46f,.025f)*.65f);
        tone=1;break;}
    case Stamp::Shard:case Stamp::Crystal:case Stamp::Diamond:{
        float sx=shape==Stamp::Shard?.34f:shape==Stamp::Crystal?.56f:.83f;
        mask=solid(1-u/sx-v);tone=x<-.13f?1.f:x>.07f?.51f:.82f;break;}
    case Stamp::Flake:{float an=std::remainder(a,tau/6),xx=r*cos(an),yy=std::abs(r*sin(an));
        mask=std::max({segment(xx,yy,0,0,.91f,0,.048f),segment(xx,yy,.40f,0,.63f,.19f,.048f),segment(xx,yy,.63f,0,.78f,.12f,.038f)});break;}
    case Stamp::Grain:mask=solid(.62f-std::hypot(x*1.5f,y*.96f));break;
    case Stamp::Crescent:mask=solid(.84f-r)*solid(std::hypot(x-.29f,y+.14f)-.72f);break;
    case Stamp::Feather:case Stamp::Leaf:case Stamp::Petal:{
        float w=shape==Stamp::Feather?.30f:shape==Stamp::Leaf?.45f:.59f;
        float cx=x-.16f*sin(y*2);float profile=(1-y*y)*(shape==Stamp::Petal?.83f-.31f*y:1.f);
        mask=solid(profile-std::abs(cx)/w);
        if(shape==Stamp::Feather)mask*=1-.89f*solid(std::abs(cx)-.10f)*stroke(sin((y+.75f*std::abs(cx))*19),.12f);
        tone=shape==Stamp::Petal?clamp01(.84f-.20f*y):clamp01(.66f+.2f*(cx<0)+.14f*stroke(cx,.023f));break;}
    case Stamp::Seed:{mask=segment(x,y,0,.8f,.12f,-.28f,.035f);
        for(int i=-3;i<=3;i++)mask=std::max(mask,segment(x,y,.12f,-.28f,.12f+i*.2f,-.82f+.07f*std::abs(i),.032f));break;}
    case Stamp::Wings:{float d1=std::hypot((u-.45f)*2.5f,(y+.18f+u*.35f)*2.4f);
        float d2=std::hypot((u-.28f)*3.4f,(y-.27f)*3);mask=std::max(solid(1-std::min(d1,d2)),segment(x,y,0,-.27f,0,.42f,.055f));tone=.57f+.37f*clamp01(1-d1*d1);break;}
    case Stamp::Rune:mask=std::max({segment(x,y,-.22f,-.84f,-.22f,.85f,.07f),segment(x,y,-.22f,-.77f,.55f,-.24f,.07f),segment(x,y,.55f,-.24f,-.22f,.14f,.07f),segment(x,y,-.22f,.14f,.48f,.63f,.06f)});break;
    case Stamp::Hex:{float h=std::max(u,std::abs(.5f*u+.866f*v));mask=stroke(h-.68f,.065f);tone=1;break;}
    case Stamp::Star:{float sector=std::remainder(a+tau*.25f,tau/5);float edge=.9f/(cos(sector)+3.4f*std::abs(sin(sector)));mask=solid(edge-r);break;}
    case Stamp::Chip:mask=std::max(stroke(std::max(u*1.2f,v)-.6f,.085f),solid(.4f-std::max(u*1.2f,v)));
        if(v<.55f && u>.45f && u<.83f && cos(y*22)>.42f)mask=1;break;
    case Stamp::Confetti:mask=solid(.66f-std::abs(x+.22f*y))*solid(.88f-v);tone=y<-.05f?.98f:.55f;break;
    case Stamp::Heart:{float yy=-y+.12f,g=x*x+yy*yy-.55f;mask=solid(x*x*yy*yy*yy-g*g*g);break;}
    case Stamp::Lantern:mask=solid(1-std::hypot(x*1.6f,y*1.32f));tone=.62f+.35f*clamp01(1-u*1.7f);
        if(u<.39f && (std::abs(y+.77f)<.06f||std::abs(y-.77f)<.06f)){mask=1;tone=.4f;}break;
    case Stamp::Zap:{float xx=x+.55f*y;
        mask=std::max(segment(xx,y,0,-.93f,-.26f,.03f,.13f),std::max(segment(xx,y,-.26f,.03f,.25f,-.10f,.11f),segment(xx,y,.25f,-.1f,0,.92f,.09f)));tone=1;break;}
    default:mask=clamp01(1-r);break;
    }
    mask=clamp01(mask);return {tone*mask,tone*mask,tone*mask,mask};
}
inline const Texture& builtin(Stamp kind){
    static const auto textures=[]{
        std::array<Texture,int(Stamp::Artwork)> all{};
        for(int k=1;k<int(all.size());k++){auto& t=all[k];t.w=t.h=96;t.pixels.reserve(96*96);
            for(int y=0;y<96;y++)for(int x=0;x<96;x++)t.pixels.push_back(ink(Stamp(k),(x+.5f)/48-1,(y+.5f)/48-1));}
        return all;
    }();
    return textures.at(int(kind));
}
inline Texture fromLayer(const PF_LayerDef* layer){
    Texture t;if(!layer||!layer->data)return t;
    int l=layer->width,r=0,top=layer->height,b=0;
    for(int y=0;y<layer->height;y++){auto row=ztinterval::scanline(*layer,y);
        for(int x=0;x<layer->width;x++)if(row[x].alpha){l=std::min(l,x);r=std::max(r,x+1);top=std::min(top,y);b=y+1;}}
    if(l>=r)return t;
    float scale=std::min(1.f,256.f/std::max(r-l,b-top));
    t.w=std::max(1,int(std::round((r-l)*scale)));t.h=std::max(1,int(std::round((b-top)*scale)));
    t.pixels.resize(size_t(t.w)*t.h);
    for(unsigned y=0;y<t.h;y++)for(unsigned x=0;x<t.w;x++){
        int x0=l+int(int64_t(x)*(r-l)/t.w),x1=l+int(int64_t(x+1)*(r-l)/t.w);
        int y0=top+int(int64_t(y)*(b-top)/t.h),y1=top+int(int64_t(y+1)*(b-top)/t.h);
        Color c{};for(int j=y0;j<y1;j++){auto row=ztinterval::scanline(*layer,j);for(int i=x0;i<x1;i++){auto p=row[i];c.r+=p.red;c.g+=p.green;c.b+=p.blue;c.a+=p.alpha;}}
        float inv=1.f/(255.f*(x1-x0)*(y1-y0));t.pixels[y*t.w+x]={c.r*inv,c.g*inv,c.b*inv,c.a*inv};
    }
    return t;
}
}