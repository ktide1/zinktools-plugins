#pragma once
#include "../ZTFX_Common.h"
#include "motion.h"
#include "photo.h"
#include <array>

namespace ztfx::practical::water {
// The scene's light, for reflections on water; set by the renderer for the frame being drawn.
inline const photo::Surround*& sceneLight(){static thread_local const photo::Surround* s=nullptr;return s;}

// Radially symmetric damped wave equation for a localized impulse on a pool.
// Each row samples height at the next time step. A regular origin and an
// absorbing outer band prevent an axis singularity and reflected edge waves.
struct PoolWaves {
    static constexpr int cells=100, steps=145;
    static constexpr float dr=.033f, dt=1.f/144.f;
    std::array<std::array<float,cells>,steps> h{};
    PoolWaves(){
        std::array<float,cells> old{};
        for(int i=0;i<cells;++i){
            float r=i*dr;
            h[0][i]=-.19f*std::exp(-r*r/.038f);
            old[i]=h[0][i]+dt*(2.4f*std::exp(-r*r/.035f)-.92f*std::exp(-std::pow((r-.24f)/.09f,2.f)));
        }
        constexpr float courant2=(2.45f*dt/dr)*(2.45f*dt/dr);
        for(int n=0;n<steps-1;++n){
            auto& a=h[n];auto& b=h[n+1];
            for(int i=0;i<cells-1;++i){
                float lap=i?(a[i-1]-2*a[i]+a[i+1]+(a[i+1]-a[i-1])/(2*i)):4*(a[1]-a[0]);
                float damping=.991f-.14f*sat((i-80)/18.f);
                b[i]=a[i]+damping*(a[i]-old[i])+courant2*lap;
                // The collapsing cavity and the returning satellite each excite a shorter wave packet.
                if((n==51||n==104)&&i<18)b[i]-=(n==51?.012f:.005f)*std::exp(-i*i*.023f);
            }
            old=a;
        }
    }
    float height(float r,float age)const{
        float x=std::clamp(r/dr,0.f,float(cells-2)),t=sat(age)*(steps-1);
        int i=int(x),n=std::min(int(t),steps-2);float u=x-i,v=t-n;
        float a=h[n][i]+u*(h[n][i+1]-h[n][i]);
        float b=h[n+1][i]+u*(h[n+1][i+1]-h[n+1][i]);return a+(b-a)*v;
    }
};
inline float bump(float x){return std::exp(-x*x);}
inline float pulse(float u){return sat(u*18)*sat((1-u)*9);}
struct SurfacePoint {float x,y,nx,ny,nz,opacity,z=0;};
inline float valueNoise(float x,float y){
    const int xi=int(std::floor(x)),yi=int(std::floor(y));const float fx=x-xi,fy=y-yi;
    auto h=[](int a,int b){return rnd(uint32_t(a)*374761393u+uint32_t(b)*668265263u);};
    const float sx=fx*fx*(3-2*fx),sy=fy*fy*(3-2*fy);
    return (h(xi,yi)*(1-sx)+h(xi+1,yi)*sx)*(1-sy)+(h(xi,yi+1)*(1-sx)+h(xi+1,yi+1)*sx)*sy;
}
struct Painter {
    Img& out;const Img& plate;const Options& o;const Look& l;
    float foam=0;          // aerated white water: breaking spray is mostly foam, not clear glassy liquid
    struct Sample { float a,r,g,b; };
    Sample samplePlate(float x,float y)const{
        x=std::clamp(x,0.f,float(plate.w-1));
        y=std::clamp(y,0.f,float(plate.h-1));
        int ix=int(x),iy=int(y),ix1=std::min(ix+1,plate.w-1);
        auto top=plate.row(iy),bottom=plate.row(std::min(iy+1,plate.h-1));
        float u=x-ix,v=y-iy;
        auto filter=[&](A_u_char PF_Pixel::*c){
            float t=top[ix].*c+u*(int(top[ix1].*c)-top[ix].*c);
            float b=bottom[ix].*c+u*(int(bottom[ix1].*c)-bottom[ix].*c);
            return t+v*(b-t);
        };
        return {filter(&PF_Pixel::alpha),filter(&PF_Pixel::red),filter(&PF_Pixel::green),filter(&PF_Pixel::blue)};
    }
    void pixel(int x,int y,float nx,float ny,float nz,float coverage,float deflection)const{
        if(coverage<.003f)return;
        float inv=1.f/std::sqrt(std::max(.001f,nx*nx+ny*ny+nz*nz));nx*=inv;ny*=inv;nz*=inv;
        // View direction points slightly down onto the water. Shade both sides of thin liquid.
        float facing=ny*.91f+nz*.415f;
        if(facing<0){nx=-nx;ny=-ny;nz=-nz;facing=-facing;}
        float f=1-sat(facing),f2=f*f;float fresnel=.0204f+.9796f*f2*f2*f;
        float rz=2*facing*nz-.415f,rx=2*facing*nx;
        // Smooth area lights reflected in the curved interface. Integrate a broad
        // sky and two finite emitters; the plate supplies transmitted radiance.
        float sky=.5f+.5f*rz/std::sqrt(.12f+rz*rz);
        float h=rz-.23f+.19f*rx,side=rx+.49f;
        float bank=1.f/(1.f+48.f*h*h+1.6f*(rx-.22f)*(rx-.22f));
        float key=1.f/(1.f+14.f*side*side+23.f*(rz-.46f)*(rz-.46f));
        float radiance=(.16f+.55f*sky+2.2f*bank*bank+3.4f*key*key)*o.light;
        float mirror=.045f+.955f*fresnel;
        float reflected=mirror*radiance;
        float mapped=reflected/(.8f+reflected);
        float light=coverage*std::sqrt(mapped)*(.83f+.17f*mapped);
        float a=std::max(light,coverage*mirror);
        float red=light*(214+28*sky),green=light*(227+22*sky),blue=light*(238+15*sky);
        if(const photo::Surround* env=sceneLight()){
            // Reflect the actual scene: look up the plate in the reflected direction (the surface mirrors what
            // is above and beside it), plus the scene's key light where the surface turns toward it.
            float e[3];env->at(x/float(out.w)+rx*.16f,y/float(out.h)-.12f-.32f*std::max(0.f,rz),e);
            const float el=(.3f*e[0]+.59f*e[1]+.11f*e[2])/255.f;
            float scene=(.06f+1.35f*el+(2.2f*bank*bank+3.4f*key*key)*env->key*1.3f)*o.light;
            float refl=mirror*scene,map=refl/(.8f+refl);
            light=coverage*std::sqrt(map)*(.83f+.17f*map);
            a=std::max(light,coverage*mirror);
            const float n=std::max({e[0],e[1],e[2],1.f}),hi=sat(2.f*key*key*env->key);
            red=light*(255*(.6f*e[0]/n+.4f)*(1-hi)+250*hi);
            green=light*(255*(.6f*e[1]/n+.4f)*(1-hi)+248*hi);
            blue=light*(255*(.6f*e[2]/n+.4f)*(1-hi)+244*hi);
        }
        if(!o.only&&plate.base&&plate.w>0&&plate.h>0){
            auto sample=samplePlate(x+nx*deflection,y+(nz*.91f-ny*.415f)*deflection);
            float transmission=std::min(coverage*(1-mirror),1.f-a);
            red+=transmission*sample.r;green+=transmission*sample.g;blue+=transmission*sample.b;
            a+=transmission*(sample.a/255.f);
        }
        if(foam>0){
            // Entrained air scatters light: a broken, cellular white over the moving water, lit by the scene.
            const float s=out.h/1080.f;
            const float n=.55f*valueNoise(x*.045f/s,y*.045f/s)+.3f*valueNoise(x*.13f/s,y*.13f/s)+.15f*valueNoise(x*.37f/s,y*.37f/s);
            const float f=sat(foam*coverage*sat((n-.32f)*2.6f));
            if(f>0){
                const photo::Surround* env=sceneLight();
                const float level=env?std::clamp(.18f+.6f*env->key,.22f,.75f):.7f;
                float e[3]={235,238,242};if(env)env->at(x/float(out.w),y/float(out.h)-.2f,e);
                const float n2=std::max({e[0],e[1],e[2],1.f});
                const float w=255*level*(.78f+.22f*n);
                red=red*(1-f)+w*(.8f+.2f*e[0]/n2)*f;green=green*(1-f)+w*(.8f+.2f*e[1]/n2)*f;blue=blue*(1-f)+w*(.8f+.2f*e[2]/n2)*f;
                a=a*(1-f)+f;
            }
        }
        auto& d=out.row(y)[x];float keep=1-sat(a);
        auto byte=[](float v){return static_cast<A_u_char>(std::clamp(v+.5f,0.f,255.f));};
        d.red=byte(red+keep*d.red);d.green=byte(green+keep*d.green);d.blue=byte(blue+keep*d.blue);
        d.alpha=byte(255*a+keep*d.alpha);
    }
    void triangle(SurfacePoint a,SurfacePoint b,SurfacePoint c,float bend)const{
        float bx=b.x-a.x,by=b.y-a.y,cx=c.x-a.x,cy=c.y-a.y,det=bx*cy-by*cx;
        if(std::abs(det)<.0001f)return;
        float inv=1/det;
        int x0=std::clamp(int(std::floor(std::min({a.x,b.x,c.x}))),0,out.w);
        int x1=std::clamp(int(std::ceil(std::max({a.x,b.x,c.x}))),0,out.w);
        int y0=std::clamp(int(std::floor(std::min({a.y,b.y,c.y}))),0,out.h);
        int y1=std::clamp(int(std::ceil(std::max({a.y,b.y,c.y}))),0,out.h);
        for(int y=y0;y<y1;++y){
            float row=y+.5f,lo=float(x1),hi=float(x0);
            auto intersect=[&](const SurfacePoint& v,const SurfacePoint& w){
                if((v.y<=row && w.y>row)||(w.y<=row&&v.y>row)){
                    float x=v.x+(row-v.y)*(w.x-v.x)/(w.y-v.y);lo=std::min(lo,x);hi=std::max(hi,x);
                }
            };
            intersect(a,b);intersect(b,c);intersect(c,a);
            int first=std::max(x0,int(std::ceil(lo-.5f))),last=std::min(x1,int(std::floor(hi-.5f))+1);
            float dx=first+.5f-a.x,dy=row-a.y;
            float ub=(dx*cy-dy*cx)*inv,vc=(dy*bx-dx*by)*inv;
            for(int x=first;x<last;++x,ub+=cy*inv,vc-=by*inv){
                float wa=1-ub-vc;if(wa<0||ub<0||vc<0)continue;
                pixel(x,y,wa*a.nx+ub*b.nx+vc*c.nx,wa*a.ny+ub*b.ny+vc*c.ny,
                      wa*a.nz+ub*b.nz+vc*c.nz,wa*a.opacity+ub*b.opacity+vc*c.opacity,bend);
            }
        }
    }
    void quad(SurfacePoint a,SurfacePoint b,SurfacePoint c,SurfacePoint d,float bend)const{
        if(o.camera.hasCamera){
            for(auto* v:{&a,&b,&c,&d})
                if(!project(o,v->x,v->y,v->z))return;
        }
        triangle(a,b,c,bend);triangle(a,c,d,bend);
    }
    // A tapered, refractive liquid strand with a changing cylindrical surface normal.
    void strand(float x0,float y0,float x1,float y1,float ra,float rb,float alpha,float z0=0,float z1=0)const{
        if(o.camera.hasCamera){
            float s0=project(o,x0,y0,z0),s1=project(o,x1,y1,z1);
            if(!s0||!s1)return;
            ra*=s0;rb*=s1;
        }
        float dx=x1-x0,dy=y1-y0,len2=dx*dx+dy*dy;
        float radius=std::max(ra,rb)+1;
        int left=std::clamp(int(std::floor(std::min(x0,x1)-radius)),0,out.w),right=std::clamp(int(std::ceil(std::max(x0,x1)+radius)),0,out.w);
        int top=std::clamp(int(std::floor(std::min(y0,y1)-radius)),0,out.h),bottom=std::clamp(int(std::ceil(std::max(y0,y1)+radius)),0,out.h);
        for(int y=top;y<bottom;++y)for(int x=left;x<right;++x){
            float ax=x+.5f-x0,ay=y+.5f-y0,k=sat((ax*dx+ay*dy)/std::max(.0001f,len2));
            float r=ra+(rb-ra)*k,ex=ax-k*dx,ey=ay-k*dy,dist2=ex*ex+ey*ey;
            if(dist2>(r+.5f)*(r+.5f))continue;
            float d=std::sqrt(dist2),edge=sat(r+.5f-d),ir=1/std::max(.55f,r);
            float facing=std::sqrt(std::max(0.f,1-dist2*ir*ir)),up=-ey*ir;
            pixel(x,y,ex*ir,.91f*facing-.415f*up,.415f*facing+.91f*up,alpha*edge,r*.9f);
        }
    }
};
struct Angle {float x,y,wave,tilt;};
inline void impact(Painter& p,float cx,float cy,float span,float clock,unsigned seed,float energy){
    static const PoolWaves waves;
    const float f=fract(clock),age=(f-.15f)/.85f,phase=rnd(seed+2)*turn;
    const float density=sat(p.o.amount),strong=.76f+.35f*rnd(seed+24);
    if(age<0){
        float u=f/.15f,y=cy-span*(1-u*u)*1.64f;
        p.strand(cx,y-span*.029f,cx,y+span*.027f,span*.095f,span*.09f,density*sat(u*12));
        return;
    }
    const float crownR=.16f+.76f*std::sqrt(age),wall=.31f*bump((age-.14f)/.135f)*sat(age*20)*strong;
    const float jet=strong*.82f*bump((age-.52f)/.119f)*sat((age-.27f)*13);
    const float fade=sat((1-age)*7)*density;
    constexpr int sectors=76,bands=56;
    std::array<Angle,sectors+1> angles;
    for(int j=0;j<=sectors;++j){
        float a=turn*j/sectors,teeth=std::sin(a*11+phase)+.43f*std::sin(a*7-phase)+.22f*std::sin(a*17+2*phase);
        angles[j]={std::cos(a),std::sin(a),teeth,.05f*std::cos(11*a+phase)};
    }
    std::array<std::array<SurfacePoint,sectors+1>,bands+1> mesh;
    const float outer=std::min(3.17f,.75f+2.55f*age),dr=outer/bands;
    for(int i=0;i<=bands;++i){
        float r=std::max(.001f,i*dr);
        float hh=waves.height(r,age),slope=(waves.height(r+.016f,age)-waves.height(std::max(0.f,r-.016f),age))/.032f;
        float shell=bump((r-crownR)/.090f),ds=-2*(r-crownR)/(.09f*.09f)*shell;
        float pit=bump(r/(crownR*.71f)),depth=.31f*sat(age*13)*bump((age-.16f)/.18f);
        float base=hh*1.7f-depth*pit,db=slope*1.7f+depth*pit*2*r/(crownR*crownR*.5041f);
        float distortion=.016f*std::exp(-r);
        for(int j=0;j<=sectors;++j){
            auto v=angles[j];float crest=wall*(1+.16f*v.wave)*energy;
            float h=base+crest*shell,gradient=db+crest*ds;
            float coverage=fade*sat((std::abs(gradient)*2.8f+std::abs(h)*3.1f)*4);
            float radial=r*(1+distortion*v.wave);
            mesh[i][j]={cx+span*radial*v.x,cy+span*(radial*v.y*.29f-h),-gradient*v.x,-gradient*v.y+v.tilt*shell,1,coverage,-span*radial*v.y};
        }
    }
    // Back half runs from the far ring to the center, front half from center to near edge.
    for(int half=0;half<2;++half)for(int band=0;band<bands;++band){
        int i=half?band:bands-band-1,begin=half?0:sectors/2;
        for(int j=begin;j<begin+sectors/2;++j){
            auto a=mesh[i][j],b=mesh[i+1][j],c=mesh[i+1][j+1],d=mesh[i][j+1];
            if(std::max({a.opacity,b.opacity,c.opacity,d.opacity})<.008f)continue;
            p.quad(a,b,c,d,span*.091f);
        }
    }
    if(jet>.005f){
        // Continuous surface of revolution, with a neck below the tip before pinch-off.
        std::array<SurfacePoint,33> previous{},next{};
        for(int k=0;k<=20;++k){
            float v=k/20.f,upper=std::sqrt(sat((1-v)*9));
            float radius=(.022f+.16f*jet*std::pow(1-v,3.f)+.024f*bump((v-.87f)/.065f))*upper;
            for(int j=0;j<=32;++j){
                float angle=turn*j/32,xx=std::cos(angle),yy=std::sin(angle);
                next[j]={cx+span*(jet*.075f*v*v*std::sin(phase)+radius*xx),
                    cy+span*(radius*yy*.29f-jet*v),xx,yy,.10f+.63f*std::pow(1-v,2.f)+.52f*sat((v-.9f)*10),
                    .93f*fade*sat(jet*12),-span*radius*yy};
            }
            if(k)for(int j=0;j<(p.o.camera.hasCamera?32:16);++j)p.quad(previous[j],previous[j+1],next[j+1],next[j],span*.057f);
            previous=next;
        }
    }
    if(age>.52f&&age<.92f){
        float t=(age-.52f)/.40f,r=span*.043f*(.7f+.3f*strong);
        float x=cx+span*(.028f+t*.065f)*std::sin(phase),y=cy-span*(.82f*strong+.55f*t-1.44f*t*t);
        p.strand(x,y-r*.12f,x,y+r*.12f,r,r,fade*pulse(t));
    }
    // Filaments detach from distinct lobes of the moving rim.
    int satellites=std::clamp(int(12*p.o.amount+.5f),1,36);
    for(int i=0;i<satellites;++i){
        float launch=.11f+.09f*rnd(seed+i*7),t=age-launch;if(t<=0||t>.37f)continue;
        float a=(i+.16f*rnd(seed+i))/satellites*turn-phase/11,rr=.16f+.76f*std::sqrt(launch)+t*(.65f+.63f*rnd(seed+i*13));
        float height=.29f*energy+1.7f*t-8.1f*t*t;
        if(height<0)continue;
        float x=cx+span*rr*std::cos(a),y=cy+span*(rr*std::sin(a)*.29f-height);
        float rad=span*(.011f+.016f*rnd(seed+i*23))*std::sqrt(energy);
        float z=-span*rr*std::sin(a);
        p.strand(x,y,x+.5f*rad*std::cos(a),y+rad*.40f,rad*.72f,rad,fade*sat(t*22),z,z);
    }
}
struct FanProfile {float lateral,vertical,aperture,spread,breakup,reach;int jets;};
inline constexpr FanProfile fans[]={
    {1.08f,.88f,.66f,.50f,.49f,1.12f,1}, // surf rail
    {.72f,1.20f,.51f,.44f,.51f,1.02f,1}, // paddle
    {1.18f,.99f,1.0f,.68f,.54f,1.18f,2}, // bow wave
    {.86f,1.22f,.99f,.84f,.50f,.97f,6}, // sprinkler
    {1.24f,.83f,.62f,.46f,.42f,1.14f,1}, // tyre
    {.62f,1.17f,.68f,.57f,.44f,.88f,1}, // boot
    {.90f,.82f,.25f,.27f,.74f,1.28f,1}, // gate
    {.05f,1.06f,1.45f,.82f,.28f,1.05f,2}, // radial shake
    {.83f,1.06f,.49f,.47f,.40f,1.13f,2}, // oar
    {.32f,.92f,.74f,.57f,.39f,.78f,1}  // finger
};
struct XY {float x,y,z;};
inline void fan(Painter& p,unsigned seed){
    const auto& l=p.l;const auto& f=fans[p.o.look-40];
    const float time=p.o.t*p.o.speed*l.tempo,phase=rnd(seed)*turn,sign=l.wind<0?-1.f:1.f;
    const float scale=p.out.h*f.reach*std::sqrt(p.o.size);
    const float ox=p.out.w*.5f+p.o.x-sign*.18f*p.out.h,oy=p.out.h*.73f+p.o.y;
    const float density=sat(p.o.amount),thickness=std::sqrt(std::max(.02f,p.o.size));
    const float fanWidth=f.spread*(f.jets>2?.24f:1.65f);
    for(int jet=0;jet<f.jets;++jet){
        auto point=[&](float lane,float u,float born){
            float angle=(jet+.5f)/f.jets-.5f;
            float slope=f.lateral+f.aperture*(.77f*lane+1.28f*angle);
            if(p.o.look==47)slope+=.54f*(jet?1.f:-1.f);
            float crest=.86f+.12f*std::sin(born*5.4f+lane*2+phase)+.075f*std::sin(born*9.7f+angle*3+phase);
            float vx=sign*slope*crest,vy=f.vertical*crest*(.70f+.26f*std::cos(lane*2)-.13f*lane);
            float drift=(1-std::exp(-1.9f*u))/1.9f;
            float moving=(l.framing==Sweep?.081f:.018f)*std::sin(born*2.8f+phase);
            float fold=std::sin(26*lane-6*born+13*u+phase)+.35f*std::sin(47*lane+10*born+phase);
            float depth=lane*(.06f+drift*.64f)+u*u*.065f*fold;
            return XY{ox+scale*(moving+vx*drift+.065f*angle+lane*.027f*f.spread),
                oy+scale*(.20f*angle+.08f*lane*f.spread-vy*u+.94f*u*u+.31f*depth),scale*depth};
        };
        auto cutoff=[&](float lane,float born){
            return f.breakup*(.86f+.15f*std::sin(lane*9+born*5+phase)+.10f*std::cos(lane*19-born*6));
        };
        // Sample finite packets of fluid. Each packet follows its own birth-time
        // trajectory. Connecting adjacent launches produces false sheets across air.
        const int streams=std::clamp(int((24+36*f.spread)*std::sqrt(p.o.amount)),6,84);
        for(int i=0;i<streams;++i){
            unsigned stream=hash(seed+jet*3709u+i*337u);
            float center=((i+rnd(stream))/streams-.5f)*fanWidth;
            for(unsigned packet=0;packet<5;++packet){
                unsigned key=hash(stream+packet*997u);
                float life=f.breakup*(.67f+.57f*rnd(key+1));
                float clock=time/life+rnd(key+2);
                float age=fract(clock)*life,born=time-age;
                unsigned launch=hash(key+static_cast<unsigned>(static_cast<int>(std::floor(clock))));
                float lane=center+fanWidth*(rnd(launch)-.5f)*.068f;
                float fade=sat(age*55)*sat((life-age)*22);
                float width=scale*(.00052f+.0015f*rnd(launch+1))*(1-.44f*age/life);
                float length=std::min(age,life*(.028f+.12f*rnd(launch+2))*(1-.63f*age/life));
                auto tail=point(lane,age-length,born),mid=point(lane,age-length*.5f,born),head=point(lane,age,born);
                float opacity=density*fade*(.26f+.60f*rnd(launch+3));
                float radius=std::max(.32f,width);
                p.strand(tail.x,tail.y,mid.x,mid.y,radius*.48f,radius,opacity,-tail.z,-mid.z);
                p.strand(mid.x,mid.y,head.x,head.y,radius,radius*.73f,opacity,-mid.z,-head.z);
            }
        }
        int channels=std::clamp(int(10+20*l.width),8,32);
        for(int k=0;k<channels;++k){
            unsigned id=hash(seed+jet*1401u+k*97u);
            float lane=((k+.3f+.4f*rnd(id))/channels-.5f)*fanWidth;
            float end=cutoff(lane,time-f.breakup);
            XY last=point(lane,end*.81f,time-end*.81f);
            float root=scale*.0028f*thickness*(.6f+.9f*rnd(id+2));
            for(int seg=1;seg<=5;++seg){
                float v=seg*.2f,age=end*(.81f+v*(.32f+.13f*rnd(id+7)));
                XY next=point(lane,age,time-age);
                p.strand(last.x,last.y,next.x,next.y,std::max(.35f,root*(1.1f-v*.6f)),std::max(.32f,root*(1-v*.73f)),density*.73f,-last.z,-next.z);
                last=next;
            }
            const int drops=std::clamp(int(l.count*p.o.amount/(channels*f.jets*2))+2,2,38);
            for(int j=0;j<drops;++j){
                unsigned d=hash(id+unsigned(j)*8191u);
                float duration=.34f+.29f*rnd(d+1),cycle=time/duration+rnd(d+3);
                float t=fract(cycle)*duration,born=time-t;
                float release=cutoff(lane,born-f.breakup)*(1.05f+.16f*rnd(d));
                XY start=point(lane,release,born-release),next=point(lane,release+.004f,born-release);
                float vx=(next.x-start.x)/.004f+scale*(rnd(d+4)-.5f)*.26f;
                float vy=(next.y-start.y)/.004f-scale*rnd(d+5)*.22f;
                float drag=1.1f+1.5f*rnd(d+8),dist=(1-std::exp(-drag*t))/drag;
                float x=start.x+vx*dist,y=start.y+vy*t+scale*.98f*t*t;
                if(y>oy+.10f*scale)continue;
                float rad=std::max(.49f,scale*.0029f*thickness*(.29f+1.85f*rnd(d+7)*rnd(d+7)));
                float exposure=std::min(.026f,p.o.frame*p.o.shutter*p.o.speed*l.tempo);
                float opacity=density*sat(t*45)*sat((duration-t)*19);
                float vz=(next.z-start.z)/.004f,z=-start.z-vz*dist;
                p.strand(x-vx*exposure*.45f,y-(vy+1.96f*scale*t)*exposure*.45f,x,y,rad*.69f,rad,opacity,z+vz*exposure*.45f,z);
            }
        }
    }
}
inline void renderImpacts(Painter& p,unsigned seed){
    // Radius is projected into composition space; each shot has its own scale, timing and source count.
    constexpr float radii[]={.205f,.145f,.245f,.19f,.088f,.16f,.195f,.148f,.167f,.127f};
    constexpr int sources[]={1,2,1,1,5,2,1,3,2,3};
    int slot=p.o.look-50,n=sources[slot];
    const float time=p.o.t*p.o.speed*p.l.tempo;
    for(int j=0;j<n;++j){
        unsigned key=hash(seed+unsigned(j)*661u);
        float fraction=n==1?0.f:(j+.5f)/n-.5f;
        float px=p.out.w*(.5f+fraction*.72f)+p.o.x;
        float py=p.out.h*(.59f+fraction*.15f+.06f*(rnd(key+8)-.5f))+p.o.y;
        float radius=p.out.h*radii[slot]*std::sqrt(p.o.size)*(.90f+.18f*rnd(key));
        float clock=time*(.73f+.12f*rnd(key+1))+.43f+j*.41f;
        impact(p,px,py,radius,clock,key,.70f+.43f*p.l.width);
    }
}
} // namespace ztfx::practical::water

