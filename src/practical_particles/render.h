#pragma once
#include "../ZTFX_Common.h"
#include "motion.h"
#include "water.h"
#include "water_forms.h"
#include "bow_spray.h"
#include "flame.h"
#include "heat_shimmer.h"
#include "fire_volume.h"
#include "camera_fire.h"
#include "photo.h"
#include <vector>
namespace ztfx::practical {
inline unsigned char channel(float x){return static_cast<unsigned char>(std::clamp(x,0.f,255.f)+.5f);}
struct Stamp {float x,y,rx,ry,angle,energy,alpha,depth,phase;float defocus=0;bool disc=false;};
inline void draw(Img& dst,const Img& plate,const Options& o,const Look& l,const Stamp& p){
    const float cs=std::cos(p.angle),sn=std::sin(p.angle);
    const bool glint=l.motion==Glint, liquid=l.motion==Bubble||l.motion==Glass||l.motion==Crown||l.motion==Spray;
    const bool hot=l.motion==Ember||l.motion==Abrasive;
    const float blur=std::abs(p.depth-.94f)*(l.motion==Motes?.38f:.12f);
    float ex=std::abs(cs)*p.rx+std::abs(sn)*p.ry+1,ey=std::abs(sn)*p.rx+std::abs(cs)*p.ry+1;
    if(glint){ex=ey=std::max(p.rx,p.ry)+1;}
    int x0=std::clamp(int(std::floor(p.x-ex)),0,dst.w),x1=std::clamp(int(std::ceil(p.x+ex)),0,dst.w);
    int y0=std::clamp(int(std::floor(p.y-ey)),0,dst.h),y1=std::clamp(int(std::ceil(p.y+ey)),0,dst.h);
    float red=float((l.tint>>16)&255),green=float((l.tint>>8)&255),blue=float(l.tint&255);
    float texture=.78f+.22f*std::cos(p.phase);float invX=1/p.rx,invY=1/p.ry;
    water::Painter liquidPainter{dst,plate,o,l};
    float soft=.12f+blur+.52f/std::max(.6f,p.ry)+1.1f*p.defocus;
    photo::Film* film=photo::active();
    float twist=std::sin(p.phase),variation=std::cos(p.phase);
    // Fracture planes of a broken chip, fixed per particle by its phase.
    auto hashf=[&](int k){float s=std::sin(p.phase*12.9898f+k*78.233f)*43758.5453f;return s-std::floor(s);};
    const int sides=5+int(hashf(0)*2.99f);
    float facetC[8],facetS[8],facetInv[8],facetTilt[8];
    for(int k=0;k<sides;++k){
        float a=6.2831853f*(k+.7f*(hashf(k+1)-.5f))/sides;
        facetC[k]=std::cos(a);facetS[k]=std::sin(a);
        facetInv[k]=1.f/(.62f+.42f*hashf(k+11));
        facetTilt[k]=.25f+.6f*hashf(k+21);
    }
    const float topTilt=.35f*(hashf(31)-.5f),topTilt2=.35f*(hashf(32)-.5f);
    const float detail=1.f/(1.f+3.f*p.defocus);
    // Seed parachute: seen side-on it is a narrow fan, seen from below a full star of hairs.
    const float seedView=std::abs(std::sin(p.phase*.7f+1.f));
    const float seedSpread=.55f+2.55f*seedView*seedView*seedView,seedHairs=std::round(40.f+40.f*hashf(51))*seedSpread/1.6f+8.f;
    const float seedCurl=.6f*(hashf(52)-.5f);
    const float leafLobes=float(3+2*int(hashf(41)*2.99f)),leafLobeAmp=hashf(42)<.4f?.04f:.12f+.3f*hashf(43),leafTeeth=18.f+14.f*hashf(44);
    int facet=-1;
    for(int y=y0;y<y1;++y){
        PF_Pixel* row=dst.row(y);
        float dx=x0+.5f-p.x,dy=y+.5f-p.y;
        float u=(cs*dx+sn*dy)*invX,v=(-sn*dx+cs*dy)*invY;
        for(int x=x0;x<x1;++x,u+=cs*invX,v-=sn*invY){
            float U=std::abs(u),V=std::abs(v),q=u*u+v*v,coverage=0,shade=1,spec=0;
            if(U>1.13f||V>1.13f)continue;
            if(liquid){
                if(q>1.10f)continue;
                float edge=sat((1.10f-q)/soft),face=std::sqrt(std::max(0.f,1-q));
                float nx=u*cs-v*sn,up=-(u*sn+v*cs);
                // A glass bead lenses its background inward; an air inclusion in water has the opposite sign.
                float bend=l.motion==Bubble?-1.28f:.91f;
                liquidPainter.pixel(x,y,nx,.91f*face-.415f*up,.415f*face+.91f*up,
                                    edge*p.alpha,p.rx*bend);
                continue;
            }else if(l.motion==Timber||l.motion==Chips||l.motion==Ice||l.motion==Leaf||l.motion==Paper){
                bool sheet=l.motion==Leaf||l.motion==Paper;
                float ridge=v-(.11f+.10f*twist)*u-.09f*u*u;
                float edge=sheet?(l.motion==Leaf?U+.78f*ridge*ridge:std::max(U,.91f*V+.11f*U*U)):
                                 std::max({U*.94f+.24f*V,V+.16f*u,.70f*U+.57f*V});
                if(l.motion==Leaf){
                    // One edge curls toward the lens while the other rolls away.
                    float cross=ridge*(1.f+.22f*u+.13f*variation*ridge);
                    edge=.97f*u*u+1.11f*cross*cross+.16f*u+
                         .055f*std::sin(5*u+2.8f*v+p.phase)*v;
                    // Lobes and a serrated margin (some leaves nearly entire, some deeply lobed).
                    float th=std::atan2(ridge,u+.15f);
                    float lobe=1-std::abs(std::cos(leafLobes*.5f*th));
                    edge+=leafLobeAmp*lobe*sat(q*1.4f)+.035f*std::abs(std::sin(leafTeeth*th))*sat(q*2.f);
                    // The stalk.
                    if(u<-.85f&&u>-1.12f&&std::abs(ridge)<.045f)edge=std::min(edge,.9f);
                }else if(l.motion==Ice||l.motion==Chips){
                    // A broken flake: an irregular convex polygon (5-7 fracture planes), flat-faced.
                    edge=0;facet=-1;
                    for(int k=0;k<sides;++k){
                        float d=(u*facetC[k]+v*facetS[k])*facetInv[k];
                        if(d>edge){edge=d;facet=k;}
                    }
                }else if(l.motion==Timber){
                    // A splinter: fibres tear unevenly, so the ends are ragged.
                    float tear=.10f*std::abs(std::sin(9.f*v+p.phase))+.06f*std::abs(std::sin(23.f*v+2.1f*p.phase));
                    edge=std::max(edge,U+tear*sat(U*1.6f-.4f));
                }else if(l.motion==Paper){
                    edge=std::max(U+.055f*std::sin(3*v+p.phase),std::abs(ridge+.16f*twist*u*u));
                }
                coverage=sat((1.04f-edge)/soft);
                if(coverage<=0)continue;
                // A folded lamina or a worn chip has continuously varying normals.
                // Rotate its tangent-space slopes into the fixed studio light.
                float dx=.24f*u+.15f*ridge+.18f*std::cos(p.phase+2*u);
                float dy=(sheet?.63f:.85f)*ridge/std::sqrt(.13f+ridge*ridge)+.29f*v;
                if(sheet){
                    dx+=.28f*std::sin(3*u+v+p.phase);
                    dy+=.34f*u*twist;
                }
                const bool faceted=(l.motion==Ice||l.motion==Chips)&&facet>=0;
                if(faceted){
                    // A flat top face, ringed by steeper fracture faces.
                    float bevel=sat((edge-.48f)*5.f);
                    dx=topTilt+bevel*facetC[facet]*facetTilt[facet]*1.6f;
                    dy=topTilt2+bevel*facetS[facet]*facetTilt[facet]*1.6f;
                }
                float inv=1.f/std::sqrt(1+dx*dx+dy*dy);
                float nx=(dx*cs-dy*sn)*inv,ny=(dx*sn+dy*cs)*inv;
                float lambert=sat(.76f*inv-.46f*nx-.46f*ny);
                float grain;
                if(l.motion==Timber){
                    // Fine fibres along the length, with a slow figure across them.
                    float fib=v*38.f+2.2f*std::sin(u*3.f+p.phase)+1.3f*std::sin(v*9.f+u*7.f);
                    grain=std::min(1.f,p.ry*.12f)*(.6f*std::sin(fib)+.4f*std::sin(fib*2.7f+1.f));
                }else if(faceted){
                    // Mineral speckle: a fine crystalline grain, darker in the fracture faces.
                    const float ox=p.phase*17.f;
                    float s=water::valueNoise(u*6.f+ox,v*6.f)+.6f*water::valueNoise(u*15.f-ox,v*15.f+3.f)+.35f*water::valueNoise(u*34.f,v*34.f+ox);
                    grain=std::min(1.f,p.ry*.10f)*(s-.98f)*1.6f-.25f*sat((edge-.45f)*4.f);
                }else grain=std::min(1.f,p.ry*.17f)*std::cos((sheet?10.f:18.f)*ridge+2.8f*u+p.phase);
                grain*=detail;
                shade=(.30f+.80f*lambert+(l.motion==Timber?.10f:faceted?.09f:.045f)*grain)*texture;
                if(l.motion==Leaf){
                    float vein=std::abs(ridge+.09f*std::sin(3*u+p.phase));
                    float midrib=1.f/(1.f+1800.f*vein*vein);
                    float rib=std::cos(26*u-11*std::abs(ridge)+p.phase);
                    shade+=std::min(1.f,p.ry*.09f)*(.08f*midrib+.030f*rib*(1.f-sat(U)));
                }
                float halfDot=sat(.915f*inv-.27f*nx-.30f*ny);
                float lobe=halfDot*halfDot;lobe*=lobe;lobe*=lobe;
                spec=(l.motion==Ice?.40f:(sheet?.16f:.07f))*lobe*lobe;
            }else if(l.motion==Seed){
                // A wind-dispersed seed: body (achene), thin beak, and an umbrella of fine hairs (pappus).
                // Distances are in pixels so the hairs stay hairline-thin at any size.
                const float R=p.rx,line=.55f+1.6f*p.defocus;
                const float tx=u+.38f,ty=v;                          // from the top of the beak
                const float r=std::sqrt(tx*tx+ty*ty);
                float hair=0;
                if(tx<.05f&&r<.66f&&r>.004f){
                    float th=std::atan2(ty,-tx)-seedCurl*r*r;           // hairs bow slightly in the airflow
                    float a=std::abs(th);
                    if(a<seedSpread){
                        float spacing=r*R*2*seedSpread/seedHairs;       // pixel gap between neighbouring hairs
                        float f=th*seedHairs/(2*seedSpread)+.5f*seedHairs;
                        const int hid=int(std::floor(f));
                        // Each hair has its own small angle error, bow and length.
                        float jit=std::sin(hid*12.9898f+p.phase*7.f)*43758.5453f;jit-=std::floor(jit);
                        float jit2=std::sin(hid*39.346f+p.phase*3.f)*24634.6345f;jit2-=std::floor(jit2);
                        float off=(jit-.5f)*.55f+(jit2-.5f)*.35f*r*3.f;
                        float d=std::abs(f-hid-.5f-off)*spacing;          // pixels to this hair
                        if(r>.66f*(.72f+.28f*jit2))d=1e3f;
                        float single=sat(1-d/line);
                        float dense=std::min(1.f,line/std::max(.01f,spacing));
                        hair=(single*.62f+(dense*.3f-single*.62f)*sat(1.6f-spacing));
                        hair*=sat((.66f-r)*R/1.5f)*sat(1.15f-a/seedSpread)*(.7f+.3f*sat(r*3));
                    }
                }
                float beak=(u>-.38f&&u<.5f)?sat(1-std::abs(v)*R/(line*.8f))*.85f:0.f;
                float body=sat((1-((u-.74f)*(u-.74f)/.07f+v*v/(.0035f+.06f/R)))*3.f);
                coverage=std::max({hair,beak,body});
                shade=body>std::max(hair,beak)?.42f:(beak>hair?.7f:.98f);
            }else if(glint){
                float core=sat(1-q*8),ray=std::max(sat(1-V*11)*(1-U),sat(1-U*13)*(1-V)*.77f);
                coverage=std::max(core,ray*ray);spec=.48f*core;shade=.85f;
            }else if(l.motion==Fibre){
                float curl=v-.33f*std::sin((u+.4f)*3.8f+p.phase);
                coverage=sat(1-curl*curl*1.5f)*sat((1-U)*3.1f);shade=.8f+.2f*u;
            }else if(hot&&film){
                // Incandescent: emitted light, hotter and whiter along the core and at the leading end.
                float core;
                if(p.disc){                         // well out of focus: a bokeh disc with a brighter rim
                    // Screen-space disc (a lens disc does not rotate with the particle).
                    const float R=std::max(p.rx,p.ry),sx=(x+.5f-p.x)/R,sy=(y+.5f-p.y)/R;
                    float r=std::sqrt(sx*sx+sy*sy);
                    core=sat((1.02f-r)/(.08f+.12f*p.defocus))*(.8f+.25f*sat((r-.6f)*2.5f));
                    // Cat's eye: toward the frame edges the lens barrel cuts the disc into a lemon shape.
                    const float cxn=(p.x-.5f*dst.w)/(.5f*dst.h),cyn=(p.y-.5f*dst.h)/(.5f*dst.h);
                    const float shift=.55f*std::min(1.6f,std::sqrt(cxn*cxn+cyn*cyn));
                    const float len=std::max(1e-3f,std::sqrt(cxn*cxn+cyn*cyn));
                    const float bx=sx+shift*cxn/len,by=sy+shift*cyn/len;
                    core*=sat((1.02f-std::sqrt(bx*bx+by*by))/(.08f+.12f*p.defocus));
                    // Faint onion rings from aspheric elements; slightly uneven fill.
                    core*=1.f-.07f*sat((R-8.f)/12.f)*(.5f+.5f*std::cos(r*19.f+p.phase));
                }else{
                    float across=std::exp(-V*V*(7.5f-5.f*p.defocus));
                    // Ends blur with the rest of the streak; the trail cools and flickers behind the hot head.
                    float along=sat((1.04f-U)*5.f/(1.f+4.f*p.defocus))*(.35f+.65f*sat(.5f+.5f*u));
                    along*=.72f+.28f*std::sin(u*(6.f+3.f*twist)+p.phase*5.f);
                    core=across*along;
                }
                float heat=sat(p.energy*.75f);
                // Measured: grinding sparks ~2000-2400K at the head, cooling along the trail; firebrands ~1000-1200K.
                const float headward=p.disc?1.f:sat(.5f+.5f*u);
                float T=l.motion==Ember?950.f+700.f*heat*(.5f+.5f*core):1700.f+(700.f+500.f*heat)*headward*(.6f+.4f*core);   // camera white-balanced for daylight: head reads yellow-white
                float bb[3];photo::blackbody(T,bb);
                // A moving spark spreads the same light along its streak: the longer the streak, the dimmer each pixel.
                float spreadOut=std::clamp(std::sqrt(2.6f*p.ry/std::max(p.ry,p.rx)),.22f,1.f);
                float I=core*p.alpha*spreadOut*(l.motion==Ember?.9f+2.2f*heat:1.f+2.4f*heat)*255.f*o.light;
                if(I>.05f)film->glow(x,y,bb[0]*I,bb[1]*I,bb[2]*I);
                continue;
            }else if(l.motion==Rain&&film){
                // A falling drop exposed over the shutter: a thin streak, soft across, fading at both ends.
                float across=std::exp(-V*V*(3.2f-1.8f*p.defocus));
                float along=sat((1.02f-U)*3.2f);along*=along*(3-2*along);
                coverage=across*along*(.68f+.32f*std::cos(p.phase+u*(6.f+2.f*twist))*std::cos(u*2.3f+2.f*p.phase));
                shade=.95f;spec=.25f*across*along;
            }else if(hot||l.motion==Rain){
                float cap=std::max(0.f,(U-.67f)*3);
                coverage=sat((1.04f-v*v-cap*cap)/soft)*(.59f+.40f*(u+1)*.5f);
                if(hot)spec=.47f*sat(1-2.3f*V)*sat(.6f+.5f*u);
            }else if(l.motion==Snow && p.rx>2.1f){
                float edge=q+.16f*u*v+.075f*std::sin(7*u+p.phase)*std::cos(6*v-p.phase);
                coverage=sat((1-edge)/(.42f+soft))*(.74f+.26f*sat(1-q));
                shade=.88f+.10f*std::cos(4*u+2*v+p.phase);
            }else{
                float chord=std::sqrt(sat(1-q));
                coverage=sat((1-q)/soft)*chord;
                float nx=u*cs-v*sn,ny=u*sn+v*cs;
                float diffuse=sat(.78f*chord-.46f*nx-.42f*ny);
                shade=(.52f+.52f*diffuse)*(.89f+.11f*texture);
            }
            float alpha=sat(coverage*p.alpha);if(alpha<.002f)continue;
            if(film&&glint){                       // a glint is a reflection of the light itself: emitted
                float I=alpha*p.energy*o.light*(150.f+260.f*spec);
                film->glow(x,y,I*float((l.tint>>16)&255)/255.f,I*float((l.tint>>8)&255)/255.f,I*float(l.tint&255)/255.f);
                continue;
            }
            float e=p.energy*shade;
            spec*=o.light;
            float rr=red*e+spec*216,gg=green*e+spec*225,bb=blue*e+spec*245;
            if(hot){gg*=std::clamp(.49f+.24f*p.energy,.51f,1.f);bb*=std::clamp(.26f+.21f*p.energy,.34f,.86f);}
            // Preserve hue through the highlight shoulder before premultiplication.
            float peak=std::max({rr,gg,bb}),excess=std::max(0.f,peak-178.f);
            float gain=peak>178.f?(178.f+77.f*excess/(77.f+excess))/peak:1.f;
            rr*=gain;gg*=gain;bb*=gain;
            if(film){film->over(x,y,std::min(255.f,rr),std::min(255.f,gg),std::min(255.f,bb),alpha);continue;}
            auto& d=row[x];float keep=1-alpha;
            d.red=channel(std::min(255.f,rr)*alpha+d.red*keep);
            d.green=channel(std::min(255.f,gg)*alpha+d.green*keep);
            d.blue=channel(std::min(255.f,bb)*alpha+d.blue*keep);
            d.alpha=channel(255*alpha+d.alpha*keep);
        }
    }
}
inline void render(const Img& src,Img& dst,const Options& o){
    if(!dst.base||dst.w<=0||dst.h<=0)return;
    for(int y=0;y<dst.h;++y){
        int n=(!o.only&&src.base&&y<src.h)?std::min(src.w,dst.w):0;
        if(n&&src.row(y)!=dst.row(y))std::memmove(dst.row(y),src.row(y),n*sizeof(PF_Pixel));
        if(n<dst.w)std::fill(dst.row(y)+n,dst.row(y)+dst.w,PF_Pixel{});
    }
    if(o.amount<=0||o.size<=0)return;
    const auto& l=looks[std::clamp(o.look,0,lookCount-1)];
    Img opticalPlate=src;
    std::vector<PF_Pixel> stablePlate;
    if(!o.only && src.base==dst.base && (l.motion==Glass||l.motion==Bubble||l.motion==Spray||l.motion==Crown||l.motion==WaterForms||l.motion==Flame)){
        stablePlate.resize(size_t(src.w)*src.h);
        for(int y=0;y<src.h;++y)std::copy_n(src.row(y),src.w,stablePlate.data()+size_t(y)*src.w);
        opticalPlate.base=stablePlate.data();opticalPlate.rowbytes=int(src.w*sizeof(PF_Pixel));
    }
    const float t=o.t*o.speed,ratio=float(dst.w)/dst.h,scale=dst.h/1080.f;
    // Scene light for water reflections (all liquid shelves).
    photo::Surround waterLight;
    if(!o.only){waterLight.build(opticalPlate,true);water::sceneLight()=&waterLight;}
    struct ClearLight{~ClearLight(){water::sceneLight()=nullptr;}} clearLight;
    const unsigned salt=hash(unsigned(o.seed)^hash(unsigned(o.look)+97u));
    if(l.motion==WaterForms){
        waterforms::render(dst,opticalPlate,o,l,salt,o.look-waterStart);
        return;
    }
    if(l.motion==Flame){
        if(o.camera.hasCamera){
            int style=o.look-flameStart;
            if(style==2&&std::abs(o.camera.zy)<.85f)
                flame::render(dst,opticalPlate,o,l,salt,style);
            else spatialfire::render(dst,opticalPlate,o,l,salt,style);
            return;
        }
        thermal::refract(dst,opticalPlate,o,l,salt,o.look-flameStart);
        if(o.look>=flameStart+4)volume::render(dst,o,salt,o.look==flameStart+5);
        else flame::render(dst,opticalPlate,o,l,salt,o.look-flameStart);
        return;
    }
    if(l.motion==Crown||l.motion==Spray){
        auto paint=[&](water::Painter& painter){
            painter.foam=l.motion==Spray?.95f:0.f;
            if(l.motion==Crown)water::renderImpacts(painter,salt);
            else if(o.look==42)bow::render(painter,salt);
            else water::fan(painter,salt);
        };
        if(o.camera.hasCamera){water::Painter painter{dst,opticalPlate,o,l};paint(painter);return;}
        // The water surfaces are rasterised one sample per pixel, which leaves stair-stepped outlines.
        // Paint at twice the size and average down: clean, anti-aliased edges and finer droplets.
        const int W=dst.w*2,H=dst.h*2;
        static thread_local std::vector<PF_Pixel> big,bigPlate;
        big.resize(size_t(W)*H);
        for(int y=0;y<dst.h;++y){
            const PF_Pixel* s=dst.row(y);PF_Pixel* a=&big[size_t(2*y)*W];PF_Pixel* b=a+W;
            for(int x=0;x<dst.w;++x){a[2*x]=a[2*x+1]=b[2*x]=b[2*x+1]=s[x];}
        }
        Img bigOut=dst;bigOut.base=big.data();bigOut.w=W;bigOut.h=H;bigOut.rowbytes=int(W*sizeof(PF_Pixel));
        Img bigIn=opticalPlate;
        if(opticalPlate.base&&opticalPlate.w>0&&opticalPlate.h>0){
            const int pw=opticalPlate.w*2,ph=opticalPlate.h*2;bigPlate.resize(size_t(pw)*ph);
            for(int y=0;y<opticalPlate.h;++y){
                const PF_Pixel* s=opticalPlate.row(y);PF_Pixel* a=&bigPlate[size_t(2*y)*pw];PF_Pixel* b=a+pw;
                for(int x=0;x<opticalPlate.w;++x){a[2*x]=a[2*x+1]=b[2*x]=b[2*x+1]=s[x];}
            }
            bigIn.base=bigPlate.data();bigIn.w=pw;bigIn.h=ph;bigIn.rowbytes=int(pw*sizeof(PF_Pixel));
        }
        Options twice=o;twice.x*=2;twice.y*=2;
        {water::Painter painter{bigOut,bigIn,twice,l};paint(painter);}
        for(int y=0;y<dst.h;++y){
            PF_Pixel* d=dst.row(y);const PF_Pixel* a=&big[size_t(2*y)*W];const PF_Pixel* b=a+W;
            for(int x=0;x<dst.w;++x){
                const PF_Pixel &p=a[2*x],&q=a[2*x+1],&r=b[2*x],&s=b[2*x+1];
                d[x].alpha=A_u_char((p.alpha+q.alpha+r.alpha+s.alpha+2)>>2);
                d[x].red=A_u_char((p.red+q.red+r.red+s.red+2)>>2);
                d[x].green=A_u_char((p.green+q.green+r.green+s.green+2)>>2);
                d[x].blue=A_u_char((p.blue+q.blue+r.blue+s.blue+2)>>2);
            }
        }
        return;
    }
    const bool liquidShelf=l.motion==Bubble||l.motion==Glass;
    photo::Film& film=photo::scratch();
    if(!liquidShelf){film.reset(dst.w,dst.h);photo::active()=&film;}
    struct Deactivate{~Deactivate(){photo::active()=nullptr;}} deactivate;
    const float focusDepth=.94f, cocScale=scale*(l.framing==Close?8.f:4.2f);
    const int count=std::clamp(int(l.count*o.amount+.5f),0,6000);
    struct Visible {float distance;Stamp stamp;};
    std::vector<Visible> visible;
    if(o.camera.hasCamera)visible.reserve(count);
    auto stamp=[&](float distance,const Stamp& s){
        if(o.camera.hasCamera)visible.push_back({distance,s});
        else draw(dst,opticalPlate,o,l,s);
    };
    // Far-to-near strata give stable occlusion. Changing density preserves the existing particle IDs.
    for(int layer=0;layer<8;++layer)for(int i=layer;i<count;i+=8){
        unsigned id=hash(salt+unsigned(i)*2654435761u);
        auto g=grain(id,(layer+rnd(id+27))*.125f);
        Pose pos=pose(l,g,t,ratio);if(pos.alpha<.003f)continue;
        float x=dst.w*.5f+o.x+pos.x*dst.h,y=dst.h*.5f+o.y+pos.y*dst.h;
        const float z=(.95f-g.depth)*dst.h;
        const float worldX=x,worldY=y;
        float distance=0, perspective=project(o,x,y,z,&distance);
        if(!perspective)continue;
        if(o.camera.hasCamera){
            float endX=worldX+std::cos(pos.angle),endY=worldY+std::sin(pos.angle);
            if(project(o,endX,endY,z))pos.angle=std::atan2(endY-y,endX-x);
        }
        float front=sat((g.depth-1.2f)/.43f);
        float magnification=1.f+front*front*(l.framing==Close?3.8f:1.65f);
        if(l.motion==Glint||l.motion==Timber||l.motion==Seed||l.motion==Glass)magnification*=1.58f;
        if(l.motion==Bubble)magnification*=1.85f;
        if(l.motion==Abrasive)magnification*=1.38f;
        float rad=l.radius*scale*g.depth*(.53f+.78f*g.mass)*o.size*magnification;
        rad*=perspective;
        float minor=rad*pos.aspect,major=rad;float alpha0Scale=1.f;
        auto displacement=[&](const Pose& previous,float& vx,float& vy){
            vx=(pos.x-previous.x)*dst.h;vy=(pos.y-previous.y)*dst.h;
            if(o.camera.hasCamera){
                float px=worldX-vx,py=worldY-vy;
                if(project(o,px,py,z)){vx=x-px;vy=y-py;}else vx=vy=0;
            }
        };
        if((l.motion==Rain||l.motion==Abrasive||l.motion==Spray||l.motion==Ember||l.motion==Snow||l.motion==Ice||
            l.motion==Grains||l.motion==Motes||l.motion==Insect)&&o.shutter>0){
            Pose prev=pose(l,g,t-o.frame*o.shutter*o.speed,ratio);
            float vx,vy;displacement(prev,vx,vy);
            float len=std::hypot(vx,vy);
            if(len>.22f&&len<dst.h*(l.motion==Rain?.45f:.12f)){
                x-=vx*.5f;y-=vy*.5f;
                if(l.motion!=Ember&&l.motion!=Abrasive)alpha0Scale=std::sqrt(major/(major+.5f*len));   // emitters spread light in draw()
                major+=.5f*len;pos.angle=std::atan2(vy,vx);
            }
        }
        if(l.motion==Glint)major*=.78f+.56f*pos.light;
        float energy=pos.light*o.light*(.83f+.32f*rnd(id+12));
        float alpha=pos.alpha*(.67f+.32f*rnd(id+17))*std::min(1.f,(minor+.29f)/.58f)*alpha0Scale;
        // Aerial perspective: the farthest particles thin into a veil over the plate.
        if(!liquidShelf&&!o.camera.hasCamera)alpha*=std::exp(-2.2f*std::max(0.f,.62f-g.depth));
        if(l.motion==Glint)alpha*=sat(pos.light);
        if(l.motion==Glass && rad>1.1f){
            // The meniscus leaves a narrow wet track while a previously pinned bead slips.
            Pose last=pose(l,g,t-.14f*o.speed,ratio);
            float vx,vy;displacement(last,vx,vy);
            float length=std::hypot(vx,vy);
            if(length>rad && length<.12f*dst.h){
                stamp(distance,{x-vx*.48f,y-vy*.48f,length*.58f,std::max(.65f,rad*.19f),
                    std::atan2(vy,vx),energy*.79f,alpha*.29f,g.depth,g.phase,0.f,false});
            }
        }
        // Depth of field: near particles (large depth) and far ones spread into soft discs. The light is
        // conserved, so a defocused speck gets dimmer as it gets bigger, as through a real lens.
        float defocus=0;bool disc=false;
        if(!liquidShelf){
            const float off=g.depth-focusDepth;
            const float coc=cocScale*(off>0?off*off*2.4f:-off*.35f)*o.size;
            if(coc>.35f){
                const float a0=std::max(.72f,major)*std::max(.66f,minor);
                const bool streak=major>2.5f*minor;            // a motion streak widens, it does not round off
                disc=!streak&&coc>3.f*scale;
                major+=streak?coc*.5f:coc;minor+=streak?coc*.6f:coc;
                if(disc){const float m=std::max(major,minor);major=minor=m;}   // a lens disc is round
                const float a1=major*minor;
                // Emitters (embers, sparks) conserve their light exactly; reflective solids a little softer.
                const bool emitter=l.motion==Ember||l.motion==Abrasive;
                alpha*=emitter?std::max(.015f,a0/a1):std::max(.06f,std::pow(a0/a1,.8f));
                defocus=std::min(1.f,coc/std::max(1.f,minor));
            }
        }
        if(l.motion==Abrasive&&!disc&&rnd(id+41)<.32f){
            const float cyc=float(t)*2.6f+rnd(id+42);
            const float when=cyc-std::floor(cyc);
            if(when<.11f){
                const unsigned b=hash(id+unsigned(int(std::floor(cyc)))*7919u);
                const int kids=2+int(rnd(b)*3.99f);
                const float hx=x+std::cos(pos.angle)*major*.9f,hy=y+std::sin(pos.angle)*major*.9f;
                const float flash=1.f+2.f*(1-when/.11f);
                for(int k=0;k<kids;++k){
                    const float side=(k&1)?1.f:-1.f;
                    const float a=pos.angle+side*(.5f+.9f*rnd(b+k*13+1));
                    const float len=std::max(1.5f,major*(.18f+.25f*rnd(b+k*13+2)));
                    stamp(distance,{hx+std::cos(a)*len,hy+std::sin(a)*len,len,std::max(.6f,minor*.7f),a,
                                    energy*flash,alpha*.8f,g.depth,g.phase+k,defocus,false});
                }
            }
        }
        stamp(distance,{x,y,std::max(.72f,major),std::max(.66f,minor),pos.angle,energy,alpha,g.depth,g.phase,defocus,disc});
    }
    std::stable_sort(visible.begin(),visible.end(),[](const Visible& a,const Visible& b){return a.distance>b.distance;});
    for(const auto& v:visible)draw(dst,opticalPlate,o,l,v.stamp);
    if(!liquidShelf){
        photo::active()=nullptr;
        photo::FinishOptions fo;fo.only=o.only;fo.light=o.light;{float tt=float(o.t)*977.f;fo.seed=uint32_t(int64_t(std::floor(tt)))*2654435761u+1u;}
        switch(l.motion){                   // how much light the material lets through and scatters forward
        case Rain:fo.scatter=1.7f;fo.reflect=.6f;break;  case Motes:fo.scatter=2.2f;break;  case Snow:fo.scatter=1.f;break;
        case Ice:fo.scatter=.8f;break;    case Seed:case Fibre:fo.scatter=1.1f;break;  case Insect:fo.scatter=.7f;break;
        case Leaf:case Paper:fo.scatter=.9f;fo.ownColour=true;break;  case Grains:fo.scatter=.35f;break;  default:break;
        }
        photo::finish(dst,opticalPlate,film,fo);
    }
}
}
