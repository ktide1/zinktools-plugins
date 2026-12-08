#pragma once
#include "water.h"
#include <vector>

namespace ztfx::practical::waterforms {
namespace baked {
#include "water_splash.inl"
}
struct Vec { float x,y,z; };
struct Mark { float x,y,z,r; };
struct Droplet {float x,y,dx,dy,r,alpha,z=0,dz=0;};
inline float mix(float a,float b,float f){return a+(b-a)*f;}
inline float smooth(float f){f=sat(f);return f*f*(3-2*f);}
inline float noise(float x,float y,unsigned seed){
    int i=int(std::floor(x)), j=int(std::floor(y));
    unsigned h=seed+unsigned(i)*374761393u+unsigned(j)*668265263u;
    float u=smooth(x-i),v=smooth(y-j);
    return mix(mix(rnd(h),rnd(h+374761393u),u),
               mix(rnd(h+668265263u),rnd(h+1043026656u),u),v);
}
inline void scatter(Img& dst,int x,int y,float alpha,float red,float green,float blue){
    if(alpha<.002f)return;
    auto& d=dst.row(y)[x];const float a=sat(alpha),k=1-a;
    auto byte=[](float f){return static_cast<A_u_char>(std::clamp(f+.5f,0.f,255.f));};
    d.alpha=byte(255*a+d.alpha*k);d.red=byte(red*a+d.red*k);
    d.green=byte(green*a+d.green*k);d.blue=byte(blue*a+d.blue*k);
}
inline void streak(Img& out,float x,float y,float dx,float dy,float radius,float alpha,float phase,float light){
    float length=std::max(.01f,std::hypot(dx,dy)),ux=dx/length,uy=dy/length;
    float w=std::max(.55f,radius),ex=std::abs(dx)+w+1,ey=std::abs(dy)+w+1;
    int x0=std::clamp(int(std::floor(x-ex)),0,out.w),x1=std::clamp(int(std::ceil(x+ex)),0,out.w);
    int y0=std::clamp(int(std::floor(y-ey)),0,out.h),y1=std::clamp(int(std::ceil(y+ey)),0,out.h);
    float base=std::clamp(110.f+94*light,30.f,239.f),position=fract(phase);
    for(int j=y0;j<y1;++j){
        float yy=j+.5f-y;
        // Tight scanline bounds keep the cost of a diagonal streak proportional to its length.
        int a=x0,b=x1;
        if(std::abs(uy)>.15f){
            float center=x+yy*ux/uy,span=(w+1)/std::abs(uy);
            a=std::max(a,int(std::floor(center-span)));b=std::min(b,int(std::ceil(center+span)));
        }
        for(int i=a;i<b;++i){
            float xx=i+.5f-x,d=xx*ux+yy*uy,cross=std::abs(xx*uy-yy*ux);
            float end=std::max(0.f,std::abs(d)-length),edge=sat(w+.49f-std::sqrt(cross*cross+end*end));
            float u=sat(.5f+.5f*d/length),highlight=sat(1-7*std::abs(u-position));
            float a2=alpha*edge*(.39f+.23f*u+.38f*highlight);
            scatter(out,i,j,a2,base*.91f,base*.965f,std::min(255.f,base*1.035f));
        }
    }
}

// Integrated linear air drag. The periodic component is the exact response
// of dv/dt = (wind(t)-v)/tau, including the phase lag of a heavy drop.
inline void cameraStreak(water::Painter& p,float x,float y,float z,float dx,float dy,float dz,float r,float alpha,float phase){
    if(p.o.camera.hasCamera){
        float endX=x+dx,endY=y+dy;
        float scale=project(p.o,x,y,z);
        if(!scale||!project(p.o,endX,endY,z+dz))return;
        dx=endX-x;dy=endY-y;r*=scale;
    }
    streak(p.out,x,y,dx,dy,r,alpha,phase,p.o.light);
}
inline float gustPosition(float t,float tau,float freq,float phase){
    float lag=freq*tau;
    return (-std::cos(freq*t+phase)-lag*std::sin(freq*t+phase))/(freq*(1+lag*lag));
}
inline void rain(water::Painter& p,unsigned seed,bool drizzle){
    auto& o=p.o;float H=float(p.out.h),W=float(p.out.w),time=o.t*o.speed*p.l.tempo;
    float wind=(drizzle?-.07f:.21f)+o.windBias*.61f,phase=rnd(seed+13)*turn;
    float shutter=std::min(.045f,o.frame*o.shutter*o.speed*p.l.tempo);
    int count=std::clamp(int(p.l.count*o.amount),0,3800);
    float xCenter=W*.5f+o.x,yCenter=H*.5f+o.y;
    for(int i=0;i<count;++i){
        unsigned id=hash(seed+unsigned(i)*127u);
        float depth=.12f+.88f*rnd(id),diam=(.35f+1.65f*rnd(id+9)*rnd(id+9))*(drizzle?.56f:1.f);
        float speed=(.39f+.53f*std::sqrt(diam))*(.55f+.85f*depth),tau=.045f+.11f*diam;
        float floor=-.017f+.45f*depth,top=-.70f;
        float flight=(floor-top)/speed,life=flight+.22f,age=fract(time/life+rnd(id+1))*life;
        float impactTime=time-age+flight;
        // Steady pre-simulation terminal drop speeds. The same trajectory
        // supplies the contact point for outgoing droplets and capillary rings.
        float localPhase=phase+1.4f*rnd(id+6),impulse=.21f*o.breakup*(drizzle?.55f:1.f);
        auto path=[&](float a){
            float start=time-age,t=start+a;
            return wind*a+impulse*(gustPosition(t,tau,2.5f,localPhase)-gustPosition(start,tau,2.5f,localPhase));
        };
        float base=(rnd(id+2)-.5f)*1.34f*W;
        float x=xCenter+base+H*path(std::min(age,flight))*depth,y=yCenter+H*(top+age*speed);
        float rad=H*.00145f*diam*(.29f+.8f*depth)*o.size;
        float bright=(.14f+.53f*depth)*(.58f+.65f*rnd(id+3))*std::min(1.f,rad+.40f);
        if(age<flight){
            float exposure=std::min(age,shutter),vx=H*depth*(path(age)-path(age-exposure)),vy=H*speed*exposure;
            cameraStreak(p,x-vx*.5f,y-vy*.5f,H*(.55f-depth),vx*.5f,vy*.5f+rad*.20f,0,rad*.65f,bright,rnd(id+5));
        }else{
            float a=std::max(0.f,time-impactTime),u=a/.22f,ground=yCenter+H*floor;
            if(depth<.50f||u>=1.f)continue;
            float ring=H*.038f*std::sqrt(std::max(0.f,u))*depth*std::sqrt(diam)*o.size;
            if(ring>1&&i%4==0){
                for(int k=0;k<20;++k){
                    float angle=turn*k/20.f;
                    float xx=x+ring*std::cos(angle),yy=ground+ring*.20f*std::sin(angle);
                    if(!project(o,xx,yy,H*(.55f-depth)-ring*std::sin(angle)))continue;
                    if(xx<0||yy<0||xx>=p.out.w||yy>=p.out.h)continue;
                    scatter(p.out,int(xx),int(yy),bright*(1-u)*(.29f+.42f*std::abs(std::sin(angle))),175,201,216);
                }
            }
            int drops=1+int(diam*o.breakup*2);
            for(int j=0;j<drops;++j){
                unsigned d=hash(id+j*313u);float angle=turn*rnd(d);
                float vx=(.12f+.16f*rnd(d+1))*std::cos(angle)*depth*o.size;
                float vy=-(.065f+.21f*rnd(d+2))*depth*o.size;
                float yy=ground+H*(vy*a+1.4f*a*a);
                if(yy>ground+1)continue;
                float xx=x+H*vx*a;
                cameraStreak(p,xx,yy,H*(.55f-depth)-H*vx*a*std::sin(angle),H*vx*shutter*.32f,H*(vy+2.8f*a)*shutter*.32f,0,rad*.45f,bright*(1-u)*.92f,rnd(d+3));
            }
        }
    }
}

// Spray aerosol occupies a thin optical-depth field. Unresolved droplets scatter
// light collectively. Larger ballistic droplets keep their individual trajectories.
struct Aerosol {float x,y,vx,vy,age,life;};
inline Aerosol transport(float time,unsigned id,float phase,float wind,bool gust,bool alternate,float ratio,float breakup,float size){
    float g=rnd(id+11),life=(gust?1.46f:2.17f)*(.73f+.56f*g);
    float age=fract(time/life+rnd(id+1))*life,born=time-age;
    float a=rnd(id+2),b=rnd(id+3),source=0,x=0,y=0,vx=0,vy=0;
    if(gust){
        source=(a-.50f)*ratio*.83f;
        float pulse=.5f+.5f*std::sin(born*2.6f+source*7.f+phase);
        x=source;y=.23f+.046f*std::sin(source*9-born*1.6f+phase)+.025f*(b-.5f);
        vx=wind*(.35f+.46f*pulse);vy=-(.13f+.39f*pulse)*(.55f+.73f*b);
    }else if(alternate){
        x=-.43f+.012f*(a-.5f);y=.19f+.010f*(b-.5f);
        vx=.42f+.42f*a;vy=-.39f+.31f*b+.035f*std::sin(born*4+phase);
    }else{
        x=(a-.5f)*.61f-.13f;y=.20f+.040f*std::sin(a*10+born*1.2f+phase);
        vx=.11f+.12f*b;vy=-(.13f+.29f*b)*(.60f+.55f*std::sin(2*a+born*1.3f+phase)*std::sin(2*a+born*1.3f+phase));
    }
    const float coupling=(gust?2.9f:2.3f)*(1.26f-.46f*g);
    constexpr int steps=7;float dt=age/steps,relax=1-std::exp(-coupling*dt);
    for(int k=0;k<steps;++k){
        float t=born+(k+.5f)*dt,px=x+.5f*dt*vx,py=y+.5f*dt*vy;
        float theta=7*px+4.3f*py-2.1f*t+phase;
        float psi=-3.3f*px+11.2f*py+1.07f*t+.43f*phase;
        // Curl of a two-scale stream function. Divergence-free eddies roll
        // neighboring parcels together while gravity separates larger drops.
        float vorticity=.16f*breakup;
        float ambientX=wind+vorticity*(.57f*std::cos(theta)+.72f*std::cos(psi));
        float ambientY=(gust?-.028f:-.025f)+vorticity*(-.94f*std::cos(theta)+.21f*std::cos(psi));
        float nx=vx+relax*(ambientX-vx),ny=vy+relax*(ambientY-vy)+dt*(.022f+.040f*g);
        x+=dt*(vx+nx)*.5f;y+=dt*(vy+ny)*.5f;vx=nx;vy=ny;
    }
    return {x*size,y*size,vx*size,vy*size,age,life};
}
inline void mist(water::Painter& p,unsigned seed,bool gust,bool alternate){
    auto& o=p.o;float H=float(p.out.h),W=float(p.out.w),ratio=W/H;
    float size=std::sqrt(o.size),time=o.t*o.speed*p.l.tempo,phase=rnd(seed+1)*turn;
    float wind=(gust?(alternate?-.57f:.49f):(alternate?.29f:.18f))+.65f*o.windBias;
    float centerX=.5f*W+o.x,centerY=.5f*H+o.y;
    int gh=std::min(p.out.h,o.quality==0?100:(o.quality==1?160:236));
    int gw=std::max(2,std::min(860,int(std::ceil(gh*ratio))));
    gh=std::max(2,gh);
    std::vector<float> field(size_t(gw)*gh);
    float hx=gw/W,hy=gh/H;
    int parcels=std::clamp(int((gust?700:920)*std::sqrt(o.amount)),1,1750);
    for(int i=0;i<parcels;++i){
        unsigned id=hash(seed+i*223u);auto v=transport(time,id,phase,wind,gust,alternate,ratio,o.breakup,size);
        float age=v.age/v.life,alpha=smooth(age*15)*smooth((1-age)*2.8f);
        float rx=H*(.023f+(.070f+.065f*rnd(id+8))*age)*size;
        float ry=rx*(.21f+.32f*rnd(id+4));
        if(!gust&&alternate){rx*=.68f;ry*=.80f;}
        float x=centerX+H*v.x,y=centerY+H*v.y;
        float scale=project(o,x,y,H*(rnd(id+61)-.5f)*size*(.22f+.45f*age));
        if(!scale)continue;
        x*=hx;y*=hy;
        float xx=std::max(1.1f,rx*hx*scale),yy=std::max(1.f,ry*hy*scale);
        float shear=(rnd(id+9)-.5f)*1.8f+v.vy*1.5f;
        int top=std::clamp(int(y-yy-1),0,gh),bottom=std::clamp(int(y+yy+1),0,gh);
        float tau=alpha*(gust?.045f:.050f)*std::sqrt(o.amount)*(.42f+.74f*rnd(id+5));
        for(int j=top;j<bottom;++j){
            float dy=(j+.5f-y)/yy,cx=x+dy*shear*yy,base=1-dy*dy;
            int left=std::clamp(int(cx-xx-1),0,gw),right=std::clamp(int(cx+xx+1),0,gw);
            for(int k=left;k<right;++k){
                float dx=(k+.5f-cx)/xx,q=std::max(0.f,base-dx*dx);
                field[size_t(j)*gw+k]+=tau*q*q;
            }
        }
    }
    // Break up the density in advected world coordinates before bilinear reconstruction.
    for(int j=0;j<gh;++j)for(int k=0;k<gw;++k){
        float& d=field[size_t(j)*gw+k];
        float x=(k/hx-centerX)/H,y=(j/hy-centerY)/H;
        if(!o.camera.hasCamera&&(gust||!alternate)){
            float u=x/std::max(.05f,size),v=y/std::max(.05f,size);
            float sheet=.195f+.041f*std::sin(6.7f*u-1.38f*time+phase)+.019f*std::sin(16*u+time*1.6f);
            float band=(v-sheet)/(.035f+.020f*(1+std::sin(4*u-time)));
            float footprint=smooth((gust?.93f:.65f)-std::abs((u-(gust?.02f:-.10f))*(gust?.91f:1.32f)));
            if(std::abs(band)<3)
                d+=footprint*.29f*std::exp(-band*band)*(.35f+.76f*noise(11*u-time*wind,3*v,seed+48))*o.amount;
        }
        if(d<=0)continue;
        float wx=x-time*wind*.74f+.027f*std::sin(11*y+time*.61f+phase);
        float macro=noise(wx*17,y*22+time*.24f,seed+81);
        float micro=noise(wx*53+2*macro,y*65+time*.74f,seed+217);
        float fibres=noise(wx*24+2.8f*macro,119*y+7.f*macro+4.f*micro,seed+806);
        d=1-std::exp(-d*(.52f+o.breakup*(.50f*macro+.38f*micro+.61f*fibres)));
    }
    float luminance=std::clamp(119.f+93*o.light,35.f,244.f);
    for(int y=0;y<p.out.h;++y){
        float fy=std::clamp((y+.5f)*hy-.5f,0.f,float(gh-1));int j=std::min(int(fy),gh-2);float v=fy-j;
        auto a=field.data()+size_t(j)*gw;auto b=a+gw;
        // Work only on scanline intervals that contain participating media.
        for(int k=0;k<gw-1;++k){
            float left=mix(a[k],b[k],v),right=mix(a[k+1],b[k+1],v);
            if(std::max(left,right)<.003f)continue;
            int start=k==0?0:std::clamp(int(std::ceil((k+.5f)/hx-.5f)),0,p.out.w);
            int end=k==gw-2?p.out.w:std::clamp(int(std::ceil((k+1.5f)/hx-.5f)),0,p.out.w);
            for(int x=start;x<end;++x){
                float alpha=mix(left,right,sat((x+.5f)*hx-.5f-k));
                scatter(p.out,x,y,alpha,luminance*.94f,luminance*.981f,std::min(255.f,luminance*1.02f));
            }
        }
    }
    int count=std::clamp(int((gust?460:320)*o.amount),0,1150);
    float exposure=std::min(.043f,o.shutter*o.frame*o.speed*p.l.tempo);
    for(int i=0;i<count;++i){
        unsigned id=hash(seed+419u+i*179u);auto v=transport(time,id,phase,wind,gust,alternate,ratio,o.breakup,size);
        float t=v.age,g=rnd(id+9),a=smooth(t*14)*smooth((v.life-t)*3)*(gust?.48f:.27f);
        float gravity=(.006f+.085f*g*g)*size;
        float x=centerX+H*v.x,y=centerY+H*(v.y+gravity*t*t);
        float r=H*(.00024f+.00125f*g*g)*size;
        cameraStreak(p,x,y,H*(rnd(id+61)-.5f)*size*(.22f+.45f*t/v.life),H*exposure*v.vx*.5f,H*exposure*(v.vy+2*gravity*t)*.5f+.01f,0,r,a*std::min(1.f,r+.26f),rnd(id+7));
    }
}

struct BakedPoint {float x,y,z,neighbors;};
inline BakedPoint decode(const char* row,int id){
    static const auto digits=[]{
        std::array<unsigned,128> values{};
        const char* alphabet="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+,-./:;<=>@[]^_";
        for(unsigned k=0;k<85;++k)values[unsigned(alphabet[k])]=k;
        return values;
    }();
    row+=5*id;unsigned bits=digits[unsigned(row[4])];
    for(int k=3;k>=0;--k)bits=85u*bits+digits[unsigned(row[k])];
    return {float(bits&1023)*.00161f-.82f,float((bits>>10)&1023)*.00161f,
            float((bits>>20)&1023)*.00161f-.82f,float(bits>>30)};
}
inline void impactMarks(water::Painter& p,unsigned seed,bool alternate,std::vector<Mark>& marks,std::vector<Droplet>& spray,float& opacity){
    const auto& o=p.o;float H=float(p.out.h),span=H*1.92f*std::sqrt(o.size);
    float cycle=fract(o.t*o.speed*p.l.tempo*.55f+.075f);
    // A short dissolve removes the spent impulse before the next release.
    opacity=smooth(cycle/.055f)*smooth((1-cycle)/.12f);
    float sample=std::min(64.f,cycle*66.5f),f=fract(sample);
    int n=std::min(63,int(sample));if(sample>=64)f=1;
    int total=alternate?baked::count1:baked::count0;
    const char* const* rows=alternate?baked::trajectory1:baked::trajectory0;
    float yaw=(rnd(seed)-.5f)*.64f+(alternate?.42f:-.12f);
    float cs=std::cos(yaw),sn=std::sin(yaw),angle=.37f+.065f*rnd(seed+7);
    float sine=std::sin(angle),cosine=std::cos(angle);
    for(int i=0;i<total;++i){
        auto a=decode(rows[n],i),b=decode(rows[n+1],i);
        float x=mix(a.x,b.x,f),y=mix(a.y,b.y,f),z=mix(a.z,b.z,f);
        float neighborhood=mix(a.neighbors,b.neighbors,f);
        float body=smooth(neighborhood/2.3f);
        // Density changes the material state: a solitary solver parcel
        // represents unresolved secondary spray, not a centimetre-wide ball.
        float radius=mix(.0014f+.0018f*rnd(unsigned(i)+seed),.0180f,body);
        float r=std::hypot(x,1.22f*z),waterline=.044f;
        radius*=smooth((y-waterline+.009f)/.021f);
        // Feather the undisturbed basin into the photographed pool. Only the
        // displaced surface, rim and free spray should reveal its boundary.
        radius*=1-smooth((r-.10f)/.058f)*smooth((.082f-y)/.037f);
        if(radius<.001f)continue;
        // Aerodynamic deflection applies to detached high droplets only.
        float airborne=smooth((y-.081f)/.070f);
        x+=o.windBias*.067f*cycle*cycle*airborne;
        radius*=1-.40f*sat((o.breakup-.55f)*airborne);
        float lateral=cs*x+sn*z,depth=-sn*x+cs*z;
        float screenX=p.out.w*.5f+o.x+span*lateral,screenY=H*.66f+o.y+span*(-cosine*y+sine*depth);
        if(neighborhood<.85f && airborne>.08f){
            float shutter=std::min(.040f,o.shutter*o.frame)*o.speed*p.l.tempo*(.55f*66.5f)*.5f;
            float deltaX=b.x-a.x,deltaZ=b.z-a.z;
            spray.push_back({screenX,screenY,shutter*span*(cs*deltaX+sn*deltaZ),
                shutter*span*(-cosine*(b.y-a.y)+sine*(-sn*deltaX+cs*deltaZ)),
                std::min(radius*span,H*.0025f*std::sqrt(o.size)),opacity*(.38f+.42f*rnd(unsigned(i)+seed)),
                -span*(cosine*depth+sine*y),-shutter*span*(cosine*(-sn*deltaX+cs*deltaZ)+sine*(b.y-a.y))});
        }else marks.push_back({screenX,screenY,span*(cosine*depth+sine*y),radius*span});
    }
}
inline void waveTrain(water::Painter& p,unsigned seed,bool alternate){
    // Dispersing surface waves follow the first water-column contact in the
    // bake. A local transmission gradient makes them inherit the pool plate.
    auto& o=p.o;float H=float(p.out.h),scale=H*std::sqrt(o.size);
    float cycle=fract(o.t*o.speed*p.l.tempo*.55f+.075f);
    float age=cycle-.092f;if(age<=0)return;
    float cx=p.out.w*.5f+o.x+(alternate?.041f:0)*scale,cy=.66f*H+o.y-.094f*scale;
    float projection=.245f+.044f*rnd(seed+21),phase=rnd(seed+64)*turn;
    int minY=std::clamp(int(cy-.18f*scale),0,p.out.h),maxY=std::clamp(int(cy+.18f*scale+1),0,p.out.h);
    int minX=std::clamp(int(cx-.78f*scale),0,p.out.w),maxX=std::clamp(int(cx+.78f*scale+1),0,p.out.w);
    float spread=.044f+.055f*age,ir=1/scale;
    float front=.075f+.64f*age;
    float fade=smooth(age*12)*smooth((1-cycle)*8)*std::exp(-age*2.1f)*sat(o.amount);
    if(fade<.006f)return;
    if(o.camera.hasCamera){
        for(int band=0;band<12;++band){
            auto point=[&](int j,int b){
                float a=turn*j/96.f,d=(b/12.f-.5f)*4.7f;
                float r=scale*(front+d*spread),cs=std::cos(a),sn=std::sin(a);
                float slope=.27f*fade*std::exp(-.84f*d*d)*std::sin(12*d+1.6f*age+phase);
                return water::SurfacePoint{cx+r*cs,cy+r*sn*projection,cs*slope,sn*slope,1.f,
                                           std::abs(slope)*1.8f,-r*sn};
            };
            for(int j=0;j<96;++j)p.quad(point(j,band),point(j+1,band),point(j+1,band+1),point(j,band+1),scale*.04f);
        }
        return;
    }
    std::array<float,256> amplitudes;
    for(size_t k=0;k<amplitudes.size();++k){
        float d=-2.35f+4.7f*k/255.f;
        amplitudes[k]=.27f*fade*std::exp(-.84f*d*d)*std::sin(12*d+1.6f*age+phase);
    }
    float outer=front+2.35f*spread,inner=std::max(.035f,front-2.35f*spread);
    for(int y=minY;y<maxY;++y){
        float yy=(y+.5f-cy)*ir/projection;
        if(std::abs(yy)>=outer)continue;
        float high=scale*std::sqrt(outer*outer-yy*yy);
        float low=scale*std::sqrt(std::max(0.f,inner*inner-yy*yy));
        int end=std::min(maxX,int(cx+high+1)),next=std::min(end,int(cx+low));
        for(int x=std::max(minX,int(cx-high));x<end;++x){
            if(x>cx-low && x<next)x=next;
            if(x>=end)break;
            float xx=(x+.5f-cx)*ir,r=std::sqrt(xx*xx+yy*yy);
            float d=(r-front)/spread;
            if(std::abs(d)>2.35f||r<.035f)continue;
            float invR=1/r,dx=xx*invR,dy=yy*invR;
            float bin=std::clamp((d+2.35f)*(255.f/4.7f),0.f,255.f);
            int k=std::min(254,int(bin));float slope=mix(amplitudes[k],amplitudes[k+1],bin-k);
            if(std::abs(slope)<.008f)continue;
            auto& dest=p.out.row(y)[x];
            if(!o.only&&p.plate.base&&p.plate.w>0&&p.plate.h>0){
                auto through=p.samplePlate(x-dx*slope*scale*.040f,y-dy*slope*scale*.038f);
                float adjust=slope*(.24f+.68f*dy+.17f*dx)*std::min(o.light,2.f);
                auto byte=[](float v){return static_cast<A_u_char>(std::clamp(v+.5f,0.f,255.f));};
                dest.red=byte(through.r+adjust*96*through.a/255);dest.green=byte(through.g+adjust*105*through.a/255);
                dest.blue=byte(through.b+adjust*111*through.a/255);dest.alpha=byte(through.a);
            }else{
                float value=90+150*sat(.48f+5*slope*dy)*std::min(1.f,o.light);
                scatter(p.out,x,y,std::abs(slope)*.48f,value*.90f,value*.98f,value);
            }
        }
    }
}
inline Vec guide(float u,float birth,float phase,bool alternate){
    // The guide is a prescribed moving force target; free droplets leave it
    // with its local velocity. Coordinates are fractions of composition height.
    if(alternate){
        float wave=turn*(.92f*u-.090f*birth);
        return {-.60f+1.12f*u,.026f+.21f*std::sin(wave-.73f)+.09f*u,
                .14f*std::sin(wave+.96f)};
    }
    float a=-1.40f+(4.25f+.64f*std::sin(.92f*birth+phase))*u,r=.16f+(.18f+.065f*std::cos(1.28f*birth))*u;
    return {-.46f+.72f*u+r*std::cos(a),
            .028f+r*std::sin(a)+.034f*std::sin(5*u-birth*1.43f+phase)*u,
            -.030f+.15f*std::sin(a-.55f)+.033f*std::sin(6*u-birth*.91f+phase)};
}
inline void bendingMarks(water::Painter& p,unsigned seed,bool alternate,std::vector<Mark>& marks,std::vector<Droplet>& spray){
    auto& o=p.o;float H=float(p.out.h),scale=H*std::sqrt(o.size),time=o.t*o.speed*p.l.tempo;
    float phase=rnd(seed)*turn,wind=o.windBias*.35f;
    int total=std::clamp(int((alternate?2450:2210)*std::sqrt(o.amount)),160,4000);
    for(int i=0;i<total;++i){
        unsigned id=hash(seed+unsigned(i)*179u);
        float life=1.18f+.15f*rnd(id),age=fract(time/life+rnd(id+2))*life,born=time-age;
        float frequency=.85f+.11f*rnd(id+5),u=age*frequency;
        float cutoff=.87f+(.040f+.071f*rnd(id+6))*std::sin(3.2f*born+phase)
                     -.13f*o.breakup*rnd(id+14)*rnd(id+14);
        float q=std::min(u,cutoff),h=.003f;
        Vec v=guide(q,born,phase,alternate),next=guide(q+h,born,phase,alternate);
        Vec tangent{(next.x-v.x)/h,(next.y-v.y)/h,(next.z-v.z)/h};
        float norm=std::max(.025f,std::hypot(tangent.x,tangent.y));
        float nx=-tangent.y/norm,ny=tangent.x/norm;
        // Volume flux conservation: a faster moving column narrows. Surface
        // folds travel downstream at the same rate as their fluid parcels.
        float surge=.5f+.5f*std::sin(3.16f*born+phase);
        float width=(.031f+.028f*surge*surge)/std::sqrt(std::max(.55f,norm));
        float eddy=std::sin(7.7f*born+phase+q*4)+.41f*std::sin(16.1f*born-3*q);
        width*=1+.26f*eddy;
        float lane=float(i%3)-1,angle=turn*rnd(id+11)+2.8f*q;
        float core=std::sqrt(rnd(id+9)),twist=10.3f*q-1.14f*born+phase;
        float longFold=std::sin(twist+lane*2.07f);
        float broad=width*(core*std::cos(angle)*.64f+lane*longFold*(alternate?1.56f:.82f));
        float deep=width*(core*std::sin(angle)*.72f+lane*std::cos(twist+lane*2.07f));
        v.x+=nx*broad;v.y+=ny*broad;v.z+=deep;
        float release=std::max(0.f,(u-cutoff)/frequency);
        float breakup=sat(release*12);
        if(release>0){
            float resistance=1.4f+2.7f*rnd(id+13),dist=(1-std::exp(-resistance*release))/resistance;
            v.x+=(tangent.x*frequency+wind+.29f*(rnd(id+4)-.5f)*o.breakup)*dist;
            v.y+=(tangent.y*frequency+.28f*(rnd(id+7)-.5f)*o.breakup)*dist-1.92f*release*release;
            v.z+=tangent.z*frequency*dist;
        }
        float radius=(.0188f+.0031f*rnd(id+3))*(1-.86f*breakup)*smooth(q*30)*(.8f+.2f*smooth((life-age)*22));
        float x=p.out.w*.5f+o.x+scale*(v.x+wind*.23f*q*q),y=H*.53f+o.y+scale*(-.965f*v.y+.26f*v.z);
        if(release>.086f){
            float exposure=std::min(.014f,o.shutter*o.frame)*o.speed*p.l.tempo*.5f;
            float drag=std::exp(-(1.4f+2.7f*rnd(id+13))*release);
            float vx=(tangent.x*frequency+wind+.29f*(rnd(id+4)-.5f)*o.breakup)*drag;
            float vy=(tangent.y*frequency+.28f*(rnd(id+7)-.5f)*o.breakup)*drag-3.84f*release;
            spray.push_back({x,y,exposure*scale*vx,exposure*scale*(-.965f*vy+.26f*tangent.z*frequency*drag),
                             scale*(.00065f+.00135f*rnd(id+6)),.46f*smooth((life-age)*18)*sat(1-release*1.8f),
                             -scale*(.965f*v.z+.26f*v.y),-exposure*scale*(.965f*tangent.z*frequency*drag+.26f*vy)});
        }else marks.push_back({x,y,scale*(.965f*v.z+.26f*v.y),radius*scale});
    }
}

struct Sample {float depth=-1e8f,density=0,weightedDepth=0,weightedSquare=0;};
inline void surface(water::Painter& p,const std::vector<Mark>& points,float opacity){
    if(points.empty()||opacity<.002f)return;
    int W=p.out.w,H=p.out.h;
    float xmin=float(W),xmax=0,ymin=float(H),ymax=0;
    float zOrigin=points.front().z;
    for(auto& v:points){
        xmin=std::min(xmin,v.x-v.r-2);xmax=std::max(xmax,v.x+v.r+2);
        ymin=std::min(ymin,v.y-v.r-2);ymax=std::max(ymax,v.y+v.r+2);
    }
    int left=std::clamp(int(std::floor(xmin)),0,W),right=std::clamp(int(std::ceil(xmax)),0,W);
    int top=std::clamp(int(std::floor(ymin)),0,H),bottom=std::clamp(int(std::ceil(ymax)),0,H);
    if(left>=right||top>=bottom)return;
    float step=std::max(1.f,std::max(H/float(p.o.quality==0?260:(p.o.quality==1?1080:1600)),(right-left)/2400.f));  // ~1 px cells: coarser shows stair-steps
    int cols=3+int(std::ceil((right-left)/step)),rows=3+int(std::ceil((bottom-top)/step));
    std::vector<Sample> field(size_t(cols)*rows);
    for(auto& v:points){
        float x=1+(v.x-left)/step,y=1+(v.y-top)/step,r=std::max(.76f,v.r/step);
        int x0=std::clamp(int(x-r),1,cols-1),x1=std::clamp(int(x+r+1),1,cols-1);
        int y0=std::clamp(int(y-r),1,rows-1),y1=std::clamp(int(y+r+1),1,rows-1);
        float rr=r*r;
        for(int j=y0;j<y1;++j){
            float dy=j-y,limit=rr-dy*dy;if(limit<=0)continue;
            for(int i=x0;i<x1;++i){
                float dx=i-x,dist=limit-dx*dx;if(dist<=0)continue;
                auto& s=field[size_t(j)*cols+i];
                float d=dist/rr,weight=d*d*d;
                float front=v.z-zOrigin+std::sqrt(dist)*step;
                s.density+=weight;s.weightedDepth+=weight*front;s.weightedSquare+=weight*front*front;
                s.depth=std::max(s.depth,front);
            }
        }
    }
    // Edge-preserving depth smoothing removes the particle imprint on thick
    // water and retains silhouettes, separate beads and overlapping folds.
    std::vector<float> depth(field.size()),other(field.size());
    for(size_t k=0;k<field.size();++k){
        const auto& s=field[k];depth[k]=s.depth;
        if(s.density<.001f)continue;
        float mean=s.weightedDepth/s.density;
        float deviation=std::sqrt(std::max(0.f,s.weightedSquare/s.density-mean*mean));
        // A single grazing particle has vanishing kernel weight at its rim.
        // Smooth the front envelope there without bridging disconnected streams.
        depth[k]=std::min(s.depth,mean+1.20f*deviation);
    }
    const int radius=std::clamp(int(std::round(.0075f*H*std::sqrt(p.o.size)/step)),2,7);
    // Separable bilateral smoothing spans roughly one particle radius.
    // Normal gradients across a thick pool should represent its outer surface,
    // not every kernel crossing inside the liquid.
    for(int pass=0;pass<4;++pass){
        int stride=pass%2?cols:1;
        for(int j=0;j<rows;++j)for(int i=0;i<cols;++i){
            int k=j*cols+i;float center=depth[k];
            if(center< -1e7f){other[k]=center;continue;}
            int coord=pass%2?j:i,extent=pass%2?rows:cols;
            float sum=center,weight=1;
            int from=std::max(-radius,-coord),to=std::min(radius,extent-1-coord);
            for(int a=from;a<=to;++a){
                if(!a)continue;
                float d=depth[k+a*stride];if(d< -1e7f)continue;
                float range=(d-center)/(.022f*H*std::sqrt(p.o.size)+1);
                float w=(1.f-float(std::abs(a))/(radius+1))/(1+range*range);
                sum+=w*d;weight+=w;
            }
            other[k]=sum/weight;
        }
        depth.swap(other);
    }
    struct Optical {float red=0,green=0,blue=0,alpha=0;};
    std::vector<Optical> optical(field.size());
    bool hasPlate=!p.o.only&&p.plate.base&&p.plate.w>0&&p.plate.h>0;
    float strength=opacity*sat(p.o.amount*1.8f);
    for(int j=1;j<rows-1;++j)for(int i=1;i<cols-1;++i){
        int k=j*cols+i;auto s=field[k];if(s.density<.018f)continue;
        auto derivative=[&](int stride){
            float a=depth[k-stride],b=depth[k+stride];
            if(a< -1e7f)return b< -1e7f?0.f:(b-depth[k])/step;
            if(b< -1e7f)return (depth[k]-a)/step;
            return (b-a)/(.0001f+2*step);
        };
        float nx=-derivative(1),up=derivative(cols),norm=1/std::sqrt(nx*nx+up*up+1);
        float facing=norm,nz=up*norm;nx*=norm;
        float x=left+(i-1)*step,y=top+(j-1)*step;
        float rx=2*facing*nx,ry=2*facing*nz;
        float sky=smooth(.52f+.85f*ry);
        // A horizon, broad sky, dark ground and a narrow backlight keep surface
        // changes readable even on a plate without an HDR environment.
        float shoulder=smooth((ry+.17f)*4.5f)*smooth((.69f-ry)*3.8f);
        float band=ry-.09f+.18f*rx;
        float horizon=1.f/(1.f+50.f*band*band+1.9f*rx*rx);
        float sun=1.f/(1.f+6.f*(rx+.55f)*(rx+.55f)+13.f*(ry-.54f)*(ry-.54f));
        float rim=smooth((.61f-facing)*2.1f);
        float rough=smooth((.72f-facing)*2.15f);
        float spec=p.o.light*(.16f*horizon+.47f*sun*sun+.075f*rim*shoulder);
        float fres=.0204f+.9796f*std::pow(1-facing,5.f);
        float thickness=s.density/(s.density+4);
        float bend=(.011f+.044f*thickness)*H*std::sqrt(p.o.size);
        float alpha=strength*smooth((s.density-.016f)/.22f);
        float opacityBody=sat(.14f+.28f*thickness+.36f*fres+.50f*spec);
        float envR=12+114*sky,envG=17+126*sky,envB=24+139*sky;
        water::Painter::Sample bg{},env{};
        if(hasPlate){
            bg=p.samplePlate(x-nx*bend,y+nz*bend);
            env=p.samplePlate(x+rx*H*.50f,y-(ry+.24f)*H*.52f);
            float e=.38f*env.a/255;
            envR=mix(envR,env.r,e);envG=mix(envG,env.g,e);envB=mix(envB,env.b,e);
        }
        float gloss=.13f+.64f*fres+.22f*rough;
        // Mild differential extinction and in-scattering down the water
        // column; only displace the plate where there is fluid coverage.
        float r=(2+14*sky)*thickness+envR*gloss+242*spec;
        float g=(6+25*sky)*thickness+envG*gloss+241*spec;
        float b=(9+35*sky)*thickness+envB*gloss+234*spec;
        float transmit=hasPlate?1-opacityBody:0.f;
        r+=transmit*bg.r*(1-.28f*thickness); g+=transmit*bg.g*(1-.11f*thickness);
        b+=transmit*bg.b*(1-.055f*thickness);
        float a=std::max(opacityBody,std::max({r,g,b})/255.f);
        if(hasPlate)a=std::max(a,opacityBody+transmit*bg.a/255.f);
        auto& out=optical[k];out.alpha=alpha*sat(a);out.red=alpha*std::min(255.f,r);
        out.green=alpha*std::min(255.f,g);out.blue=alpha*std::min(255.f,b);
    }
    for(int y=top;y<bottom;++y){
        float ygrid=1+(y+.5f-top)/step;int j=int(ygrid);float v=fract(ygrid);
        for(int i=1;i<cols-1;++i){
            auto a=optical[j*cols+i],b=optical[j*cols+i+1],c=optical[(j+1)*cols+i],d=optical[(j+1)*cols+i+1];
            if(std::max({a.alpha,b.alpha,c.alpha,d.alpha})<.004f)continue;
            int low=std::max(left,int(std::ceil(left+(i-1)*step-.5f)));
            int high=std::min(right,int(std::ceil(left+i*step-.5f)));
            float al=mix(a.alpha,c.alpha,v),ar=mix(b.alpha,d.alpha,v);
            float rl=mix(a.red,c.red,v),rr=mix(b.red,d.red,v),gl=mix(a.green,c.green,v),gr=mix(b.green,d.green,v);
            float bl=mix(a.blue,c.blue,v),br=mix(b.blue,d.blue,v);
            for(int x=low;x<high;++x){
                float u=1+(x+.5f-left)/step-i;
                auto& pix=p.out.row(y)[x];float a2=mix(al,ar,u),keep=1-a2;
                auto byte=[](float v){return static_cast<A_u_char>(std::clamp(v+.5f,0.f,255.f));};
                pix.red=byte(mix(rl,rr,u)+keep*pix.red);pix.green=byte(mix(gl,gr,u)+keep*pix.green);
                pix.blue=byte(mix(bl,br,u)+keep*pix.blue);pix.alpha=byte(255*a2+keep*pix.alpha);
            }
        }
    }
}
inline void render(Img& dst,const Img& plate,const Options& o,const Look& l,unsigned salt,int style){
    if(dst.w<1||dst.h<1||o.size<=0||o.amount<=0)return;
    water::Painter p{dst,plate,o,l};bool alternate=style>=5;
    switch(style%5){
        case 0:mist(p,salt,false,alternate);return;
        case 1:rain(p,salt,alternate);return;
        case 2:mist(p,salt,true,alternate);return;
        default:break;
    }
    float opacity=1;std::vector<Mark> marks;marks.reserve(std::max(baked::count0,baked::count1));
    std::vector<Droplet> spray;
    if(style%5==3){waveTrain(p,salt,alternate);impactMarks(p,salt,alternate,marks,spray,opacity);}
    else bendingMarks(p,salt,alternate,marks,spray);
    if(o.camera.hasCamera){
        auto clipped=std::remove_if(marks.begin(),marks.end(),[&](Mark& m){
            float depth=0,scale=project(o,m.x,m.y,-m.z,&depth);
            m.r*=scale;m.z=-depth;
            return scale==0;
        });
        marks.erase(clipped,marks.end());
    }
    surface(p,marks,opacity);
    for(auto& s:spray)cameraStreak(p,s.x,s.y,s.z,s.dx,s.dy+.01f,s.dz,s.r,s.alpha,.75f);
}
} // namespace ztfx::practical::waterforms
