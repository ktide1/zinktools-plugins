#pragma once
#include "../ZTFX_Common.h"
#include "motion.h"
#include "photo.h"
#include <array>
#include <limits>

namespace ztfx::practical::flame {

// A streamtube represents the front and rear reacting layers of one jet.
// Parcels are evaluated from their emission times, so frames can be requested in any order.
struct Jet {
    float x, y, life, lift, radius, wind, lean, turbulence, exposure;
    bool gas, laminar;
};
struct Section { float x, y, r, fuel, heat, stretch, age; };
struct Radiance { float r=0,g=0,b=0; };
inline float square(float x){return x*x;}
inline float mix(float a,float b,float f){return a+(b-a)*f;}
inline float ramp(float a,float b,float x){
    float t=sat((x-a)/(b-a));return t*t*(3-2*t);
}
inline float noise(float t,unsigned seed){
    int i=static_cast<int>(std::floor(t));
    float f=t-i; f=f*f*(3-2*f);
    return mix(rnd(seed+unsigned(i)),rnd(seed+unsigned(i+1)),f)*2-1;
}

inline Section parcel(const Jet& j,float age,float now,unsigned seed,float breakup){
    const float dt=j.life*age,birth=now-dt;
    const float strength=noise(birth*3.2f,seed+1);
    const float gust=noise(birth*2.8f,seed+21);
    const float phase=rnd(seed+5)*turn;
    // Air entrainment accelerates a hot parcel upward while its temperature excess
    // decays exponentially. This is the time integral of buoyancy under linear cooling.
    constexpr float cooling=1.65f;
    const float thermal=std::exp(-cooling*dt);
    const float buoyancyTravel=(dt-(1-thermal)/cooling)/cooling;
    float rise=j.lift*(.54f*dt+2.05f*buoyancyTravel)*(1+.13f*j.turbulence*strength);
    // Horizontal velocity relaxes towards ambient crossflow, preserving anchoring at the root.
    float drift=j.lean*dt+j.wind*(dt-(1-std::exp(-3.5f*dt))/3.5f);
    float shear=age*j.turbulence*breakup;
    float phaseLarge=birth*8+phase+age*2.1f;
    float phaseSmall=birth*19.1f-phase+age*1.7f;
    drift+=shear*(.16f*gust+.075f*std::sin(phaseLarge)+.031f*std::sin(phaseSmall));
    rise+=shear*age*(.036f*std::cos(phaseLarge)+.017f*std::cos(phaseSmall));

    float lifeChange=(j.laminar?.055f:.22f)*strength*(.25f+.75f*breakup);
    float fuel=sat(1-age/(.90f+lifeChange));
    float neck=1;
    if(!j.laminar){
        float roll=.62f*std::sin(phaseLarge)+.38f*std::sin(phaseSmall);
        neck=std::max(.015f,1+1.38f*shear*roll);
    }
    float radial;
    if(j.gas) radial=(1-.52f*age)*std::sqrt(fuel);
    else if(j.laminar) radial=(.18f+.87f*ramp(-.08f,.17f,age))*
                                    std::sqrt(fuel*(2-fuel))*(1-.33f*age);
    else radial=(.56f+.55f*ramp(0,.19f,age))*(.16f+.84f*std::sqrt(fuel));
    float r=j.radius*radial*neck*(1+.17f*strength*breakup);
    // Short-lived torn pockets continue to convect until their remaining reactants expire.
    if(!j.laminar)r*=ramp(-.06f,.09f,fuel);
    return {j.x+drift,j.y-rise,r,fuel,thermal,neck,age};
}

struct Field {
    int width,height; float resolution,left,top;
    std::vector<Radiance> light;
    std::vector<int> first,last;
    Field(int w,int h,float res,float x,float y):width(w),height(h),resolution(res),left(x),top(y),
        light(size_t(w)*h),first(h,w),last(h,-1){}
};

inline void deposit(Field& field,const Jet& jet,const Section& a,const Section& b){
    const float height=b.y-a.y;
    if(std::abs(height)<1.e-7f)return;
    float res=field.resolution;
    int top=std::max(0,int(std::ceil((std::min(a.y,b.y)-field.top)*res-.5f)));
    int bottom=std::min(field.height,int(std::ceil((std::max(a.y,b.y)-field.top)*res-.5f)));
    for(int y=top;y<bottom;++y){
        float f=((y+.5f)/res+field.top-a.y)/height;
        float cx=(mix(a.x,b.x,f)-field.left)*res-.5f;
        float rad=std::max(.37f,mix(a.r,b.r,f)*res);
        float age=mix(a.age,b.age,f),fuel=mix(a.fuel,b.fuel,f),heat=mix(a.heat,b.heat,f);
        if(fuel<=.003f)continue;
        float burn=jet.exposure*ramp(0,.045f,fuel);
        int x0=std::max(0,int(std::floor(cx-rad-.6f))),x1=std::min(field.width-1,int(std::ceil(cx+rad+.6f)));
        field.first[y]=std::min(field.first[y],x0);field.last[y]=std::max(field.last[y],x1);
        float inv=1/rad;
        // Depth integral of an annular reaction zone. The dark wick/fuel cone has a
        // shorter luminous chord than its shoulders. Gas has a thin blue inner front.
        float inner=jet.gas?sat(.93f-age*1.55f):sat(.98f-age*(jet.laminar?2.05f:3.25f));
        if(!jet.laminar)inner=std::max(inner,sat(.29f+.29f*mix(a.stretch,b.stretch,f)));
        float warm=jet.gas?0.f:ramp(.004f,.135f,age);
        float root=ramp(-.012f,.045f,age);
        for(int x=x0;x<=x1;++x){
            float d=(x-cx)*inv;
            float outerChord=std::sqrt(std::max(0.f,1-d*d));
            if(outerChord==0)continue;
            float innerChord=std::sqrt(std::max(0.f,inner*inner-d*d));
            float optical=outerChord-innerChord;
            float alphaEdge=sat(rad*(1-std::abs(d))+.22f);
            float power=optical*burn*alphaEdge*root;
            if(jet.laminar&&!jet.gas){
                float cavity=(1-ramp(.06f,.30f,age))*sat(1-square(d/.78f));
                power*=1-.95f*cavity;
            }
            if(jet.gas){
                float innerWall=std::max(0.f,1-std::abs(std::abs(d)-inner)*8);
                power+=innerWall*burn*.50f*root*ramp(.01f,.22f,inner);
            }
            float soot=power*warm;
            if(!jet.laminar)soot*=mix(4.3f,.42f,ramp(.14f,.91f,age));
            float blueFront=power*(1-warm);
            float hot=sat(.26f+.80f*heat-.24f*std::abs(d)-.16f*age);
            auto& p=field.light[size_t(y)*field.width+x];
            // Relative camera-channel response for incandescent soot and blue
            // chemiluminescence. Exposure compression is applied after summing the rays.
            p.r+=soot*8.8f +blueFront*(jet.gas?.21f:.28f);
            p.g+=soot*(.60f+4.9f*hot*hot)+blueFront*(jet.gas?1.05f:.51f);
            p.b+=soot*(.068f+2.65f*square(hot*hot))+blueFront*(jet.gas?3.75f:1.14f);
        }
    }
}

inline Jet emitter(int style,int i,int n,float wind,unsigned seed){
    float a=rnd(seed+1),b=rnd(seed+2),c=rnd(seed+3);
    if(style==0)return {0,0,.69f,1.26f,.155f,wind,.012f,.28f,2.30f,false,true};
    if(style==2){
        float angle=turn*(i+.28f)/n;
        float side=std::cos(angle),depth=std::sin(angle);
        return {.45f*side,.085f*depth,.265f+.051f*a,.86f+.19f*c,.031f+.009f*b,
            wind,.19f*side,.20f,.83f+.19f*depth,true,true};
    }
    if(style==1){
        return {(a-.5f)*.115f,(c-.5f)*.028f,.62f+.38f*b,.99f+.38f*c,
            .036f+.059f*a,1.59f+wind,.31f+.16f*c,1.44f,.39f+.38f*b,false,false};
    }
    // A shallow pool projects to an ellipse, with multiple diffusion fronts
    // fed along the surface. Sources occupy both the glowNear and glowFar rims.
    float angle=turn*(i+.38f)/n;
    float reach=.34f+.26f*a;
    return {reach*std::cos(angle),(.045f+.05f*a)*std::sin(angle),
        .56f+.43f*b,1.03f+.39f*c,.065f+.090f*a,wind,
        -.37f*std::cos(angle),1.37f,.47f+.45f*b,false,false};
}

// Exact backward characteristic for an axisymmetric incompressible vortex.
// Each cell takes its radiance from the same radius at an earlier angle. A
// finite support profile leaves the exterior of the eddy exactly stationary.
inline void rotateGas(Field& field,float cx,float cy,float radius,float angle,float shear,
                      std::vector<Radiance>& temp){
    cx=(cx-field.left)*field.resolution-.5f;
    cy=(cy-field.top)*field.resolution-.5f;
    radius*=field.resolution;
    const float elongation=1.34f,extentX=radius*(1+std::abs(shear)*elongation);
    int left=std::max(1,int(cx-extentX)),right=std::min(field.width-2,int(cx+extentX)+1);
    int top=std::max(1,int(cy-radius*elongation)),bottom=std::min(field.height-2,int(cy+radius*elongation)+1);
    if(left>right||top>bottom)return;
    const int width=right-left+1;
    temp.resize(size_t(bottom-top+1)*width);
    const float invR2=1/(radius*radius);
    for(int y=top;y<=bottom;++y){
        float dy=(y-cy)/elongation;
        for(int x=left;x<=right;++x){
            float dx=x-cx+shear*(y-cy);
            float q=1-(dx*dx+dy*dy)*invR2;
            auto& dst=temp[size_t(y-top)*width+x-left];
            if(q<=0){dst=field.light[size_t(y)*field.width+x];continue;}
            float theta=angle*q*q;
            float cs=std::cos(theta),sn=std::sin(theta);
            float dySource=(dx*sn+dy*cs)*elongation;
            float sx=std::clamp(cx+dx*cs-dy*sn-shear*dySource,0.f,float(field.width-2));
            float sy=std::clamp(cy+dySource,0.f,float(field.height-2));
            int ix=int(sx),iy=int(sy);float fx=sx-ix,fy=sy-iy;
            auto p=field.light.data()+size_t(iy)*field.width+ix;auto below=p+field.width;
            dst.r=mix(mix(p->r,p[1].r,fx),mix(below->r,below[1].r,fx),fy);
            dst.g=mix(mix(p->g,p[1].g,fx),mix(below->g,below[1].g,fx),fy);
            dst.b=mix(mix(p->b,p[1].b,fx),mix(below->b,below[1].b,fx),fy);
            if(dst.r>.002f){field.first[y]=std::min(field.first[y],x);field.last[y]=std::max(field.last[y],x);}
        }
    }
    for(int y=top;y<=bottom;++y){
        std::copy_n(temp.data()+size_t(y-top)*width,width,field.light.data()+size_t(y)*field.width+left);
    }
}

inline void entrainment(Field& field,int style,float t,unsigned salt,float wind,float breakup,int quality){
    if((style!=1&&style!=3)||breakup<=0)return;
    std::vector<Radiance> scratch;
    // Counter-rotating eddies enter at the plume's shear layer and convect upward.
    // Stage large eddies first, then fold their reacting surfaces at smaller scales.
    int bands=quality==0?2:3;
    for(int band=0;band<bands;++band){
        int count=band==0?9:band==1?21:44;
        float base=band==0?.23f:band==1?.11f:.042f;
        for(int i=0;i<count;++i){
            unsigned id=hash(salt+unsigned(band*277+i)*313u);
            float birth=t*(.78f+.24f*rnd(id+2))+rnd(id);
            int cycle=int(std::floor(birth));float age=birth-cycle;
            unsigned code=hash(id+unsigned(cycle)*41u);
            float s=2*rnd(code+1)-1;
            float climb=age*(.80f+.44f*age);
            float center=style==1?1.6f*(age-(1-std::exp(-3.5f*age))/3.5f)+.25f*age:0;
            center+=wind*(age-(1-std::exp(-3.5f*age))/3.5f);
            float spread=style==1?(.045f+.15f*age):(.46f-.22f*age);
            float x=center+s*spread+.047f*std::sin(age*6+rnd(code+2)*turn);
            float radius=base*(.64f+.56f*rnd(code+3))*(.49f+.74f*ramp(0,.5f,age));
            float gain=ramp(.02f,.22f,age)*(1-ramp(.78f,1,age))*breakup;
            float spin=(s>0?1.f:-1.f)*(1.34f+.86f*rnd(code+5))*gain;
            rotateGas(field,x,-climb,radius,spin,(style==1?.97f:.12f)+.35f*wind,scratch);
        }
    }
}

inline float mixture(float x,float y,unsigned seed){
    int ix=int(std::floor(x)),iy=int(std::floor(y));
    float u=x-ix,v=y-iy;
    u=u*u*(3-2*u);v=v*v*(3-2*v);
    unsigned k=seed+unsigned(ix)*131u+unsigned(iy)*701u;
    return mix(mix(rnd(k),rnd(k+131u),u),mix(rnd(k+701u),rnd(k+832u),u),v);
}
inline void mixAir(Field& field,int style,float t,unsigned salt,float wind,float breakup){
    if((style!=1&&style!=3)||breakup<=0)return;
    // A convected fine mixture-fraction field modulates reacting surface area.
    // Oxygen-rich gaps widen as the fuel column entrains air and cools aloft.
    float lateral=(style==1?1.05f:0)+.7f*wind;
    for(int y=0;y<field.height;++y){
        float height=-(field.top+(y+.5f)/field.resolution);
        float gain=ramp(-.04f,.72f,height)*breakup;
        if(gain<=0)continue;
        float v=(height-t*.91f)*6.3f;
        for(int x=std::max(0,field.first[y]);x<=std::min(field.width-1,field.last[y]);++x){
            auto& p=field.light[size_t(y)*field.width+x];if(p.r<.001f)continue;
            float u=(field.left+(x+.5f)/field.resolution-lateral*t)*8.3f;
            float eddy=mixture(u*.7f,v*.84f,salt+43);
            float coarse=mixture(u*1.75f+eddy*3.5f,v*1.33f-eddy*2.2f,salt+201);
            float fine=mixture(3.8f*u+coarse*3,3.4f*v+eddy*3,salt+518);
            float mixed=.61f*coarse+.39f*fine;
            float flameFraction=mix(1.f,.05f+1.3f*ramp(.28f,.68f,mixed),std::min(1.f,1.35f*gain));
            float hot=.63f+.66f*mixed;
            p.r*=flameFraction;p.g*=flameFraction*mix(1,hot,sat(gain));
            p.b*=flameFraction*mix(1,hot*hot,sat(gain));
        }
    }
}

// Fire reads as vertical streams that pull apart aloft. Displace sideways with a
// column-stretched field whose amplitude is zero at the fuel and grows with height
// (a displacement map that is mid-grey at the base), then carve the faint fringe
// into thin threads instead of leaving a soft feather.
inline void streams(Field& field,int style,float t,unsigned salt,float wind,float breakup){
    if((style!=1&&style!=3)||breakup<=0)return;
    std::vector<Radiance> row(field.width);
    const float lateral=(style==1?1.05f:0)+.7f*wind;
    for(int y=0;y<field.height;++y){
        if(field.first[y]>field.last[y])continue;
        const float h=-(field.top+(y+.5f)/field.resolution);
        const float gain=ramp(.02f,.75f,h)*std::min(1.f,breakup);
        if(h<-.05f||breakup<=0)continue;
        const float amp=.045f*gain*field.resolution;
        const int pad=int(amp)+1;
        const int a=std::max(0,field.first[y]-pad),b=std::min(field.width-2,field.last[y]+pad);
        const float v=(h-t*.95f)*1.7f;
        int lo=b+1,hi=-1;
        for(int x=a;x<=b;++x){
            const float u=(field.left+(x+.5f)/field.resolution-lateral*t*.5f)*9.f;
            const float n=.65f*mixture(u*.45f,v,salt+911)+.35f*mixture(u,v*1.6f,salt+977);
            const float sx=std::clamp(x+amp*(2*n-1),0.f,float(field.width-2));
            const int ix=int(sx);const float f=sx-ix;
            const Radiance* p=field.light.data()+size_t(y)*field.width+ix;
            Radiance r{mix(p[0].r,p[1].r,f),mix(p[0].g,p[1].g,f),mix(p[0].b,p[1].b,f)};
            const float L=std::max({r.r,r.g,r.b});
            const float ridge=1-std::abs(2*mixture(u*2.3f,v*2.2f+2*n,salt+1013)-1);
            const float fringe=1-ramp(.15f,1.4f,L);
            float keep=mix(1.f,.12f+1.75f*ridge*ridge*ridge,fringe*gain);
            // A second, column-stretched variation multiplied over the body: dark gaps
            // between the streams, so the core is not one flat clipped sheet.
            const float body=mixture(u*1.6f+1.7f,(h-t*1.25f)*2.6f+n,salt+1101);
            keep*=mix(1.f,.1f+1.45f*body*body,.55f+.4f*gain);
            r.r*=keep;r.g*=keep;r.b*=keep;
            row[x]=r;
            if(r.r>.002f){lo=std::min(lo,x);hi=std::max(hi,x);}
        }
        std::copy(row.begin()+a,row.begin()+b+1,field.light.begin()+size_t(y)*field.width+a);
        field.first[y]=std::min(field.first[y],lo);field.last[y]=std::max(field.last[y],hi);
    }
}

// Low-frequency lens scatter is derived from integrated emission, so a dim
// unburnt region emits no halo of its own.
inline void scatter(Field& field){
    const int step=std::max(2,int(field.resolution*.026f));
    int w=field.width/step+2,h=field.height/step+2;
    std::vector<Radiance> coarse(size_t(w)*h),horizontal(size_t(w)*h);
    for(int y=0;y<field.height;++y)for(int x=std::max(0,field.first[y]);x<=std::min(field.width-1,field.last[y]);++x){
        const auto& p=field.light[size_t(y)*field.width+x];
        auto& q=coarse[size_t(y/step)*w+x/step];
        q.r+=std::min(16.f,p.r);q.g+=std::min(16.f,p.g);q.b+=std::min(16.f,p.b);
    }
    const float k[5]={.0625f,.25f,.375f,.25f,.0625f};
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        auto& p=horizontal[size_t(y)*w+x];
        for(int i=-2;i<=2;++i){
            const auto& q=coarse[size_t(y)*w+std::clamp(x+i,0,w-1)];
            p.r+=k[i+2]*q.r;p.g+=k[i+2]*q.g;p.b+=k[i+2]*q.b;
        }
    }
    float gain=.042f/(step*step);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        auto& p=coarse[size_t(y)*w+x]; p={};
        for(int i=-2;i<=2;++i){
            const auto& q=horizontal[size_t(std::clamp(y+i,0,h-1))*w+x];
            p.r+=gain*k[i+2]*q.r;p.g+=gain*k[i+2]*q.g;p.b+=gain*k[i+2]*q.b;
        }
    }
    for(int y=0;y<field.height;++y){
        float v=std::max(0.f,(y+.5f)/step-.5f);int j=int(v);v-=j;
        for(int x=0;x<field.width;++x){
            float u=std::max(0.f,(x+.5f)/step-.5f);int i=int(u);u-=i;
            auto q=coarse.data()+size_t(j)*w+i;auto b=q+w;
            float r=mix(mix(q->r,q[1].r,u),mix(b->r,b[1].r,u),v);
            float blue=mix(mix(q->b,q[1].b,u),mix(b->b,b[1].b,u),v);
            if(std::max(r,blue)<.0014f)continue;
            auto& p=field.light[size_t(y)*field.width+x];p.r+=r;p.b+=blue;
            p.g+=mix(mix(q->g,q[1].g,u),mix(b->g,b[1].g,u),v);
            field.first[y]=std::min(field.first[y],x);field.last[y]=std::max(field.last[y],x);
        }
    }
}

inline void render(Img& dst,const Img& plate,const Options& o,const Look&,unsigned salt,int style){
    if(o.amount<=0||o.size<=0||o.light<=0)return;
    float pixels=dst.h*((style==1||style==3)?.415f:.48f)*std::clamp(o.size,.01f,4.f);
    const float cx=dst.w*.5f+o.x,cy=dst.h*((style==1||style==3)?.71f:.68f)+o.y;
    const bool cameraJets=style==2&&o.camera.hasCamera;
    // One grid cell per output pixel at Standard and Fine (Preview stays coarse). A coarser grid
    // upsampled to the frame shows stair-stepped edges on the thin reaction fronts.
    float res=std::clamp(pixels,24.f,o.quality==2?2000.f:o.quality==0?100.f:800.f);
    if(cameraJets)res=std::min(res,pixels*720.f/std::max(dst.h,dst.w));
    // Clip the bounded simulation screen to the visible image before allocating.
    float reach=style==0?.45f:style==1?.67f:style==2?.63f:.88f;
    float x0=std::max(-reach+std::min(0.f,o.windBias)*1.8f,-cx/pixels-.02f);
    float x1=std::min(reach+(style==1?2.f:0.f)+std::max(0.f,o.windBias)*1.8f,(dst.w-cx)/pixels+.02f);
    float y0=std::max(-1.68f,-cy/pixels-.02f),y1=std::min(.19f,(dst.h-cy)/pixels+.02f);
    if(cameraJets){
        x0=-cx/pixels-.02f;x1=(dst.w-cx)/pixels+.02f;
        y0=-cy/pixels-.02f;y1=(dst.h-cy)/pixels+.02f;
    }
    if(x0>=x1||y0>=y1)return;
    Field field(int(std::ceil((x1-x0)*res))+2,int(std::ceil((y1-y0)*res))+2,res,x0,y0);
    int count=style==0?1:style==1?7:style==2?18:21;
    int slices=o.quality==2?115:o.quality==0?54:84;
    const float time=std::fmod(o.t*o.speed,65536.f);
    for(int i=0;i<count;++i){
        unsigned seed=hash(salt+unsigned(i)*193u);
        Jet jet=emitter(style,i,count,o.windBias*1.8f,seed);
        jet.exposure*=o.amount*o.light;
        auto section=[&](float age){
            Section s=parcel(jet,age,time,seed,o.breakup);
            if(cameraJets){
                float a=turn*(i+.28f)/count;
                float z=-pixels*std::sin(a)*(.45f+.045f*age);
                float x=cx+pixels*s.x,y=cy+pixels*s.y;
                float scale=project(o,x,y,z);
                s.x=(x-cx)/pixels;s.y=(y-cy)/pixels;s.r*=scale;
                if(!scale)s.fuel=0;
            }
            return s;
        };
        Section prev=section(0);
        for(int s=1;s<=slices;++s){
            Section next=section(1.14f*s/slices);
            if(!cameraJets||(next.r>0&&prev.r>0))deposit(field,jet,prev,next);
            prev=next;
        }
    }
    entrainment(field,style,time,salt,o.windBias*1.8f,o.breakup,o.quality);
    mixAir(field,style,time,salt,o.windBias*1.8f,o.breakup);
    streams(field,style,time,salt,o.windBias*1.8f,o.breakup);
    scatter(field);
    // Exposure: mostly per-channel, as a sensor clips (cores run to yellow-white), with a little
    // hue-preserving compression so the body keeps some orange.
    for(auto& p:field.light){
        const float L=std::max({p.r,p.g,p.b});
        const float k=L>1e-6f?(L/(1+L))/L:1.f;
        p.r=.82f*p.r/(1+p.r)+.18f*p.r*k;p.g=.82f*p.g/(1+p.g)+.18f*p.g*k;p.b=.82f*p.b/(1+p.b)+.18f*p.b*k;
    }
    // Real flame has almost no feather: its edges are hard and contrasted. Crush the
    // soft fringe first, grade highlights to yellow and the falloff to orange-red, and
    // let two glows (tight yellow, wide orange) put back only the bloom a lens adds.
    const bool gas=style==2;
    if(!gas){
        for(auto& p:field.light){
            const float a=std::max({p.r,p.g,p.b});if(a<1e-5f)continue;
            float c=sat((a-.03f)/.97f);c=mix(c,c*c*(3-2*c),.7f);
            const float s=c/a,hl=ramp(.55f,1.f,c);
            p.r*=s;p.g*=s*(.8f+.22f*hl);p.b*=s*(.85f-.45f*hl);
        }
    }
    const int tight=std::max(1,int(res*.012f)),wide=std::max(1,int(res*.045f));
    if(!o.only){
        const size_t n=field.light.size();
        std::vector<float> glowNear(n*3),glowFar;
        for(size_t i=0;i<n;++i){
            const auto& p=field.light[i];glowNear[i*3]=p.r;glowNear[i*3+1]=p.g;glowNear[i*3+2]=p.b;
        }
        glowFar=glowNear;
        photo::boxBlur(glowNear,field.width,field.height,3,tight);
        photo::boxBlur(glowFar,field.width,field.height,3,wide);
        for(size_t i=0;i<n;++i){
            auto& p=field.light[i];
            float g[3];
            for(int k=0;k<3;++k)g[k]=.25f*glowNear[i*3+k]+.22f*glowFar[i*3+k];
            if(!gas){                       // glow colours: bright yellow near, deeper orange far
                const float a=std::max({glowNear[i*3],glowNear[i*3+1],glowNear[i*3+2]}),b=std::max({glowFar[i*3],glowFar[i*3+1],glowFar[i*3+2]});
                g[0]=.25f*a+.22f*b;g[1]=.25f*.78f*a+.22f*.4f*b;g[2]=.25f*.3f*a+.22f*.1f*b;
            }
            p.r=1-(1-std::min(1.f,p.r))*(1-std::min(1.f,g[0]));
            p.g=1-(1-std::min(1.f,p.g))*(1-std::min(1.f,g[1]));
            p.b=1-(1-std::min(1.f,p.b))*(1-std::min(1.f,g[2]));
            if(std::max({p.r,p.g,p.b})>.002f){
                const int y=int(i/field.width),x=int(i%field.width);
                field.first[y]=std::min(field.first[y],x);field.last[y]=std::max(field.last[y],x);
            }
        }
    }
    float step=res/pixels;
    int outY0=std::max(0,int(cy+y0*pixels)-1),outY1=std::min(dst.h,int(cy+y1*pixels)+2);
    for(int y=outY0;y<outY1;++y){
        float fy=((y+.5f-cy)/pixels-y0)*res-.5f;
        int iy=int(std::floor(fy)); if(iy<0||iy+1>=field.height)continue;
        fy-=iy;
        int first=std::min(field.first[iy],field.first[iy+1]),last=std::max(field.last[iy],field.last[iy+1]);
        if(!o.only){                       // the halo spreads past the flame itself
            const int spread=3*wide+2,y0i=std::max(0,iy-spread),y1i=std::min(field.height-1,iy+1+spread);
            for(int k=y0i;k<=y1i;k+=2){first=std::min(first,field.first[k]);last=std::max(last,field.last[k]);}
            if(first<=last){first=std::max(0,first-spread);last=std::min(field.width-2,last+spread);}
        }
        if(first>last)continue;
        int start=std::max(0,int(cx+(x0+(first-.6f)/res)*pixels)-1);
        int end=std::min(dst.w,int(cx+(x0+(last+1.7f)/res)*pixels)+1);
        float fx=((start+.5f-cx)/pixels-x0)*res-.5f;
        PF_Pixel* row=dst.row(y);
        for(int x=start;x<end;++x,fx+=step){
            int ix=int(std::floor(fx));if(ix<0||ix+1>=field.width)continue;
            float f=fx-ix;
            auto p=field.light.data()+size_t(iy)*field.width+ix;
            auto q=p+field.width;
            float r=mix(mix(p->r,p[1].r,f),mix(q->r,q[1].r,f),fy);
            float g=mix(mix(p->g,p[1].g,f),mix(q->g,q[1].g,f),fy);
            float b=mix(mix(p->b,p[1].b,f),mix(q->b,q[1].b,f),fy);
            float opacity=std::max({r,g,b}); if(opacity<.001f)continue;
            auto& d=row[x];
            if(!o.only&&!cameraJets){
                // Screen: light adds, never darkens what's behind it.
                d.red=static_cast<A_u_char>(255-(255-d.red)*(1-std::min(1.f,r))+.5f);
                d.green=static_cast<A_u_char>(255-(255-d.green)*(1-std::min(1.f,g))+.5f);
                d.blue=static_cast<A_u_char>(255-(255-d.blue)*(1-std::min(1.f,b))+.5f);
                d.alpha=static_cast<A_u_char>(std::max<float>(d.alpha,255*std::min(1.f,opacity)));
                continue;
            }
            float keep=1-opacity;
            if(cameraJets&&!o.only&&o.shimmer>0&&plate.base&&plate.w>0&&plate.h>0){
                float bend=o.shimmer*dst.h*.015f;
                int bx=std::clamp(int(std::round(x+(p[1].b-p[0].b)*bend)),0,plate.w-1);
                int by=std::clamp(int(std::round(y+(q[0].b-p[0].b)*bend)),0,plate.h-1);
                d=plate.row(by)[bx];
            }
            d.alpha=static_cast<A_u_char>(255*opacity+keep*d.alpha+.5f);
            d.red=static_cast<A_u_char>(255*r+keep*d.red+.5f);
            d.green=static_cast<A_u_char>(255*g+keep*d.green+.5f);
            d.blue=static_cast<A_u_char>(255*b+keep*d.blue+.5f);
        }
    }
}
} // namespace ztfx::practical::flame
