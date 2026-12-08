#pragma once
#include "catalog.h"
#include "../ZTFX_CamAE.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ztfx::practical {
constexpr float turn=6.2831853f;
inline float sat(float a){return std::clamp(a,0.f,1.f);}
inline float fract(float a){return a-std::floor(a);}
inline uint32_t hash(uint32_t n){n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
inline float rnd(uint32_t n){return (hash(n)>>8)*(1.f/16777216.f);}
struct Grain { float x,y,depth,spin,direction,mass,phase,period; };
inline Grain grain(unsigned id,float layer){
    return {rnd(id+1),rnd(id+2),.24f+1.42f*layer,rnd(id+3)*turn,2*rnd(id+4)-1,
        .3f+1.45f*std::pow(rnd(id+5),1.7f),rnd(id+6)*turn,.68f+.72f*rnd(id+7)};
}
struct Pose { float x,y,angle,aspect,light,alpha; };
struct Options {
    int look=0,seed=1;float t=0,frame=1.f/24,amount=1,size=1,speed=1,shutter=.5f,light=1,x=0,y=0;
    bool only=false;float windBias=0,breakup=1,shimmer=.35f;int quality=1;
    CamAE camera;
    float depthSpread=1, emitterZ=0;
};
// World coordinates are render-resolution comp pixels. Return zero for a clipped point.
inline float project(const Options& o,float& x,float& y,float z,float* viewDepth=nullptr){
    if(!o.camera.hasCamera)return 1.f;
    float depth=0;
    if(!o.camera.project(x,y,o.emitterZ+z*o.depthSpread,x,y,depth))return 0.f;
    if(depth<std::max(1.f,o.camera.dist*.0125f)||!std::isfinite(x)||!std::isfinite(y)||
       std::abs(x)>1.e7f||std::abs(y)>1.e7f)return 0.f;
    if(viewDepth)*viewDepth=depth;
    return o.camera.scaleAt(depth);
}
inline Pose pose(const Look& l,const Grain& g,float t,float ratio){
    const float z=g.depth, wind=l.wind, width=l.width, side=g.direction;
    const float tick=t*l.tempo*g.period;
    float u=fract(tick*.35f+g.y), phase=g.phase, wave=std::sin(phase+tick*1.8f);
    float x=(g.x-.5f)*width,y=(g.y-.5f),a=g.spin+tick*(.6f+side),aspect=1,light=1,opacity=1;
    const float wrapX=1.22f*ratio;
    auto wrap=[&](float off){return (fract(off/wrapX+.5f)-.5f)*wrapX;};
    auto fieldX=[&](float drift){return wrap((g.x-.5f)*wrapX*width+drift);};
    auto fall=[&](float f){return (fract(g.y+f)-.5f)*1.20f;};
    auto edge=[&](float p){return sat(p*18)*sat((1-p)*12);};
    switch(l.motion){
    case Rain:
        x=fieldX(wind*(tick*.33f+g.y)*z);y=fall(tick*(.8f+.85f*z*z));a=std::atan2(.75f,wind*.32f);aspect=.22f;
        light=.41f+.65f*z;break;
    case Glass:{
        float elapsed=tick*(.11f+.12f*g.mass),step=std::floor(elapsed+g.y);
        float f=fract(elapsed+g.y),slide=sat((f-.36f)/.64f);slide*=slide;
        y=(fract(g.y*.67f+.31f*(step+slide))-.5f)*1.04f;
        x=fieldX(.04f*std::sin(phase+y*14)+wind*.22f*y);
        a=1.57f-std::atan(wind*.22f+.22f*std::cos(phase+y*14));aspect=.78f-.37f*slide;
        opacity=.70f;break;}
    case Snow:
        x=fieldX(wind*tick*.21f*z+std::sin(phase+tick*.8f)*.058f*z);y=fall(tick*.145f*(.55f+z)+.016f*wave);
        aspect=.50f+.45f*std::abs(std::sin(a));light=.78f+.16f*wave;break;
    case Ice:{
        float k=fract(tick*.62f+g.y);float ground=.22f+g.x*.17f;
        if(k<.43f)y=ground-.91f*(1-k*k/(.43f*.43f));
        else if(k<.75f){float b=(k-.43f)/.32f;y=ground-.19f*4*b*(1-b);}
        else {float b=(k-.75f)/.25f;y=ground-.059f*4*b*(1-b);}
        x=fieldX((wind*.32f+side*.09f)*k);opacity=edge(k);aspect=.8f;break;}
    case Spray: case Crown: return {0,0,0,1,0,0}; // Rendered as connected water surfaces.
    case Bubble:{
        float travel=fract(g.y+tick*(.10f+.105f*std::sqrt(g.mass)));
        float wobble=std::sin(phase+travel*(12+3*g.mass));
        y=.57f-1.16f*travel;
        float column=(g.x-.5f)*width*ratio*.81f;
        x=column+wind*.27f*(travel-.35f)+(.005f+.023f*g.mass*g.mass)*wobble*sat(travel*5);
        a=.23f*wobble*sat(g.mass-.45f);
        aspect=std::clamp(1.f-.23f*g.mass+.065f*g.mass*std::cos(2*phase+travel*20),.49f,.99f);
        opacity=.9f*edge(travel);break;}
    case Current:
        x=fieldX(tick*(wind*.14f+.036f)*z+.055f*wave);
        y=(g.y-.5f)*width+.074f*std::sin(phase+tick*.7f+2*x);aspect=.64f;light=.64f+.28f*wave;break;
    case Timber: case Chips:{
        if(l.framing==Pulsed||l.framing==Fan)u=fract(t*l.tempo*.89f+.16f*g.y+.03f*g.mass);
        float flip=wind>=0?1.f:-1.f;
        float lateral=(wind*.51f+side*width*.83f)*(1-std::exp(-1.9f*u));
        x=-flip*.22f+(g.x-.5f)*width*.12f+lateral;
        y=.09f+(.46f+.23f*g.mass)*u*u-(.4f+.65f*g.y)*u;
        a=g.spin+tick*(l.motion==Timber?4.1f:6.3f)*side;
        aspect=l.motion==Timber?.095f+.18f*std::abs(std::cos(a)):.32f+.57f*std::abs(std::cos(a));opacity=edge(u);break;}
    case Ember:
        y=.38f-u*.94f;x=(g.x-.5f)*width*ratio*.55f+wind*.32f*u+.068f*u*std::sin(phase+u*8);
        a=-1.5f+wind*.36f;aspect=.43f+.23f*g.y;light=(1-.66f*u)*(.87f+.13f*std::sin(tick*4+phase));opacity=edge(u);break;
    case Abrasive:{
        u=fract(tick*1.23f+g.y);
        float d=wind>=0?1.f:-1.f;float dist=(1-std::exp(-2.6f*u))*(.40f+.42f*g.x)*(.65f+.43f*std::abs(wind));
        x=-d*.33f+d*dist;y=.025f+side*width*dist*1.28f+.40f*u*u-(.1f+.31f*g.y)*u;
        a=std::atan2(side*width*.6f+u*.7f,d);aspect=.27f;light=2.3f-1.58f*u;opacity=sat(u*60)*sat((1-u)*7);break;}
    case Leaf: case Paper:
        y=fall(tick*(l.motion==Leaf?.14f:.20f)*(.65f+.38f*z)+wave*.022f);
        x=fieldX(wind*tick*.18f*z+(.035f+.043f*g.mass)*std::sin(tick*(l.motion==Leaf?2.f:2.8f)+phase));
        a=g.spin+.64f*std::sin(tick*2.2f+phase)+side*tick;
        aspect=.10f+.62f*std::abs(std::sin(phase+tick*(1.8f+g.mass)));light=.56f+.42f*std::abs(std::cos(phase+tick*2.1f));break;
    case Seed: case Fibre:
        x=fieldX(wind*tick*.16f*z+.053f*std::sin(phase+tick*.9f));
        y=fall(tick*(l.motion==Seed?.055f:.085f)+.026f*std::sin(phase+tick*1.25f));
        a=(l.motion==Seed?1.49f:.15f)+wind*.35f+.62f*wave+side*.39f;
        aspect=l.motion==Seed?1.f:.11f;light=.83f+.12f*wave;break;
    case Glint:{
        x=(g.x-.5f)*width*ratio;y=(g.y-.5f)*(.24f+.69f*width)+wind*x*.22f;
        float align=std::cos(phase+tick*2.24f+x*5);
        light=.2f+2.5f*std::pow(std::max(0.f,align),14.f);
        a=.18f+wind*.33f+.08f*std::sin(tick+phase);aspect=.85f;break;}
    case Insect:
        x=(g.x-.5f)*ratio*width+.047f*std::sin(phase+tick*2.2f)+.021f*std::sin(phase+tick*4.7f)+wind*.074f*std::sin(tick*.55f);
        y=(g.y-.5f)*width*.74f+.046f*std::cos(phase+tick*2.65f)+.016f*wave;
        a=phase+tick*3;aspect=.40f+.22f*std::abs(wave);
        if((l.tint&255)<150)light=.36f+1.25f*std::pow(.5f+.5f*std::cos(phase+tick*2.3f),4.f);break;
    case Grains:{
        float hop=fract(tick*.91f+g.y);float lane=(g.y-.5f)*width*.22f;
        x=fieldX(tick*wind*.29f*z+side*.04f);y=.23f+lane-(.024f+.1f*g.mass*std::abs(wind))*4*hop*(1-hop);
        a=g.spin+tick*side*5;aspect=.55f;break;}
    case Motes:
        x=fieldX(tick*.07f*wind*z+.03f*wave);y=fall(-tick*.035f+.035f*std::cos(tick*.67f+phase));
        light=.23f+.92f*std::exp(-std::pow((x+.37f*y)/(width*.23f+.035f),2.f));
        aspect=.78f;break;
    }
    // Shot-specific distribution of the source and its illumination.
    switch(l.framing){
    case Seam:x=.59f*x+.05f*std::sin(2.3f*y+g.phase*.12f);break;
    case Twin:x=x*.50f+(g.spin>3.14f?.22f:-.22f)*ratio*width;break;
    case Close:x*=1.18f;y*=1.14f;break;
    case Sweep:x+=.14f*std::sin(t*l.tempo*1.8f)+.12f*y;break;
    case Bank:y=.57f*y+.11f+.13f*std::sin(x*3.1f+phase*.1f);break;
    case Clusters:{
        float sector=std::floor(g.spin/turn*5);
        x=.53f*x+.18f*ratio*std::sin(sector*3.73f);y=.65f*y+.12f*std::sin(sector*2.2f);
        break;}
    case Pulsed:opacity*=.45f+.55f*sat(.5f+1.2f*std::sin(4.2f*t*l.tempo+phase*.15f));break;
    case Fan:x*=.65f+1.12f*sat(.55f-y);break;
    case Slant:x+=.44f*wind*y;break;
    default:break;
    }
    return {x,y,a,aspect,light,opacity};
}
}
