// ZT AI Parallax - turns a flat frame into a 2.5D camera move. Depth Anything V2 Small (Apache-2.0)
// estimates depth, then near things shift more than far things, with ready-made camera motions.
//
// Crisp Layers (the default method) keeps the drawing sharp in three ways:
//  1. the depth map is snapped to the picture's own edges (guided filter), so a depth step sits
//     exactly on the outline and flat areas carry no ripple that would bend line art;
//  2. each output pixel is found by marching a ray into the depth surface from the front, so the
//     nearest thing always wins and outlines are never eaten by what is behind them;
//  3. where the camera looks behind a foreground edge, the picture is NOT stretched across the gap:
//     those pixels come from a background plate with the foreground removed and filled in.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/depth.h"
#include "zt_ai/matte.h"
#include "AE_GeneralPlug.h"
#include <atomic>
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 3

namespace {
using namespace ztai;
enum {Input, MotionTopic, Motion, MotionAmount, MotionSpeed, MotionOffset, MotionEnd,
      CameraTopic, ShiftX, ShiftY, Dolly, CameraEnd,
      DepthTopic, Detail, FocusPlane, Strength, DepthSoften, ShowDepth, DepthEnd,
      FrameTopic, AutoFit, CropIn, Edges, FrameEnd,
      DefinitionTopic, Method, EdgeSnap, OutlineGuard, ShowFill, UseMatte, DefinitionEnd,
      SpaceTopic, FollowCamera, Thickness, SpaceEnd, Count};
enum {None=1, SwaySide, SwayUp, Orbit, FigureEight, DollyIn, DollyOut, PushPull, SlideAcross, RiseUp, Handheld, BreathingZoom};
Depth depth;
Character character;

// Everything that depends on the picture and the depth settings but not on the camera position.
struct Scene {
    int w=0,h=0;
    std::vector<float> nearness;              // full size, 0 far .. 1 near, snapped to picture edges
    int ps=1,pw=0,ph=0;                       // background plate, at 1/ps size
    std::vector<float> plate;                 // 5 per pixel: alpha, premultiplied r g b (0..255), nearness
    int tw=0,th=0; std::vector<float> lo,hi;  // nearness bounds per 16-pixel tile, widened by the camera's reach
};
Cache<Scene> scenes{3};
constexpr int Tile=16;

// Fills the empty parts (weight 0) of a 5-channel image from the filled parts around them (push-pull).
void fillHoles(std::vector<float>& c,std::vector<float>& weight,int w,int h) {
    if(w<2 && h<2) return;
    const int nw=(w+1)/2, nh=(h+1)/2;
    std::vector<float> pc(size_t(nw)*nh*5,0.f), pwgt(size_t(nw)*nh,0.f);
    concurrency::parallel_for(0,nh,[&](int y) {
        for(int x=0;x<nw;++x) {
            float sum[5]={0,0,0,0,0}, total=0;
            for(int j=0;j<2;++j) for(int i=0;i<2;++i) {
                int sx=2*x+i, sy=2*y+j; if(sx>=w || sy>=h) continue;
                float k=weight[size_t(sy)*w+sx]; if(k<=0) continue;
                const float* v=&c[(size_t(sy)*w+sx)*5]; for(int n=0;n<5;++n) sum[n]+=v[n]*k; total+=k;
            }
            if(total>0) {float* o=&pc[(size_t(y)*nw+x)*5]; for(int n=0;n<5;++n) o[n]=sum[n]/total;}
            pwgt[size_t(y)*nw+x]=std::min(1.f,total);
        }
    });
    fillHoles(pc,pwgt,nw,nh);
    concurrency::parallel_for(0,h,[&](int y) {
        for(int x=0;x<w;++x) {
            float k=weight[size_t(y)*w+x]; if(k>=1) continue;
            float u=std::clamp((x+.5f)*.5f-.5f,0.f,float(nw-1)), v=std::clamp((y+.5f)*.5f-.5f,0.f,float(nh-1));
            int x0=int(u),y0=int(v),x1=std::min(x0+1,nw-1),y1=std::min(y0+1,nh-1); float tx=u-x0,ty=v-y0;
            float* o=&c[(size_t(y)*w+x)*5];
            for(int n=0;n<5;++n) {
                float up=(pc[(size_t(y0)*nw+x0)*5+n]*(1-tx)+pc[(size_t(y0)*nw+x1)*5+n]*tx)*(1-ty)
                        +(pc[(size_t(y1)*nw+x0)*5+n]*(1-tx)+pc[(size_t(y1)*nw+x1)*5+n]*tx)*ty;
                o[n]=o[n]*k+up*(1-k);
            }
        }
    });
    std::fill(weight.begin(),weight.end(),1.f);
}

// Turns the soft ramp at every depth edge into a clean step that follows the drawing: pixels clearly on the
// near or far side keep their side, and the undecided ones in between join whichever side they match in colour.
// Where the character matte has an edge it decides the side outright: it knows the silhouette to the pixel.
void sharpenSteps(std::vector<float>& v,const Img& src,int w,int h,int radius,const std::vector<float>* subject) {
    const size_t count=size_t(w)*h;
    std::vector<float> lo=v,hi=v; spread(lo,w,h,-radius); spread(hi,w,h,radius);
    std::vector<signed char> label(count,-2);          // -2 not near an edge, -1 undecided, 0 far side, 1 near side
    std::vector<float> subjectLo,subjectHi;
    if(subject) {subjectLo=*subject; subjectHi=*subject; spread(subjectLo,w,h,-radius); spread(subjectHi,w,h,radius);}
    concurrency::parallel_for(0,h,[&](int y) {
        for(size_t i=size_t(y)*w,end=i+w;i<end;++i) {
            float range=hi[i]-lo[i]; if(range<=.09f) continue;
            float t=(v[i]-lo[i])/range; label[i]=t>.72f?1:t<.28f?0:-1;
            // Ink belongs to the thing it outlines, and that is the nearer one.
            const PF_Pixel& p=src.row(y)[i-size_t(y)*w];
            if(label[i]==-1 && p.alpha>128 && std::max({p.red,p.green,p.blue})<64) label[i]=1;
            if(subject && subjectHi[i]-subjectLo[i]>.6f) label[i]=(*subject)[i]>.5f?1:0;
        }
    });
    for(int pass=0;pass<radius+2;++pass) {
        std::vector<signed char> before=label; std::atomic<bool> changed{false};
        concurrency::parallel_for(0,h,[&](int y) {
            for(int x=0;x<w;++x) {
                const size_t i=size_t(y)*w+x; if(before[i]!=-1) continue;
                const PF_Pixel p=*src.px(x,y); int best=70, pick=-1;
                for(int j=-1;j<=1;++j) for(int k=-1;k<=1;++k) {
                    int nx=x+k, ny=y+j; if((!j && !k) || nx<0 || ny<0 || nx>=w || ny>=h) continue;
                    signed char side=before[size_t(ny)*w+nx]; if(side<0) continue;
                    const PF_Pixel q=*src.px(nx,ny);
                    int diff=std::abs(p.red-q.red)+std::abs(p.green-q.green)+std::abs(p.blue-q.blue)+std::abs(p.alpha-q.alpha);
                    if(diff<best) {best=diff; pick=side;}
                }
                if(pick>=0) {label[i]=static_cast<signed char>(pick); changed=true;}
            }
        });
        if(!changed) break;
    }
    // Settle the undecided by depth, then smooth the outline of each side (majority of the 5x5 around a pixel).
    for(size_t i=0;i<count;++i) if(label[i]==-1) label[i]=v[i]-lo[i]>.5f*(hi[i]-lo[i])?1:0;
    for(int pass=0;pass<2;++pass) {
        std::vector<signed char> before=label;
        concurrency::parallel_for(2,h-2,[&](int y) {
            for(int x=2;x<w-2;++x) {
                const size_t i=size_t(y)*w+x; if(before[i]<0) continue;
                int nearCount=0,total=0;
                for(int j=-2;j<=2;++j) for(int k=-2;k<=2;++k) {signed char side=before[i+j*w+k]; if(side>=0) {nearCount+=side; ++total;}}
                label[i]=static_cast<signed char>(2*nearCount>total?1:0);
            }
        });
    }
    concurrency::parallel_for(0,h,[&](int y) {
        for(size_t i=size_t(y)*w,end=i+w;i<end;++i) {
            if(label[i]==-2) continue;
            float range=hi[i]-lo[i];
            bool nearSide=label[i]==1 || (label[i]==-1 && v[i]-lo[i]>.5f*range);
            v[i]+=smooth(.09f,.18f,range)*((nearSide?hi[i]:lo[i])-v[i]);
        }
    });
}

std::shared_ptr<Scene> build(const Img& src,const DepthMap& map,float softenPx,float snapPx,float guardPx,float reachPx,const MatteMap* matte,uint64_t key) {
    Scene sc; const int w=sc.w=src.w, h=sc.h=src.h; const size_t count=size_t(w)*h;
    std::vector<float> raw=fit(map,w,h,softenPx);
    // Guide: brightness and coverage of the picture itself.
    std::vector<float> guide(count);
    concurrency::parallel_for(0,h,[&](int y) {
        const PF_Pixel* p=src.row(y); float* g=guide.data()+size_t(y)*w;
        for(int x=0;x<w;++x) g[x]=(.5f+.5f*(.299f*p[x].red+.587f*p[x].green+.114f*p[x].blue)/255.f)*(p[x].alpha/255.f);
    });
    // The character matte, when it found something, joins the guide and later settles the silhouette.
    std::vector<float> subject;
    if(matte && matte->coverage>.01f && matte->coverage<.97f) {
        subject.resize(count);
        const float mx=float(matte->w)/w, my=float(matte->h)/h;
        concurrency::parallel_for(0,h,[&](int y) {
            for(int x=0;x<w;++x) {
                float m=sample(matte->v.data(),matte->w,matte->h,(x+.5f)*mx,(y+.5f)*my);
                subject[size_t(y)*w+x]=m; guide[size_t(y)*w+x]=guide[size_t(y)*w+x]*.65f+.35f*m;
            }
        });
    }
    // Fast guided filter: the linear model depth = a*guide + b is fitted on a reduced image, then applied at full size.
    const int s=count>600000?4:(w>=64 && h>=64?2:1), gw=(w+s-1)/s, gh=(h+s-1)/s; const size_t reduced=size_t(gw)*gh;
    std::vector<float> I(reduced),P(reduced),II(reduced),IP(reduced);
    concurrency::parallel_for(0,gh,[&](int y) {
        for(int x=0;x<gw;++x) {
            float si=0,sp=0; int n=0;
            for(int j=y*s;j<std::min(h,y*s+s);++j) for(int i=x*s;i<std::min(w,x*s+s);++i) {si+=guide[size_t(j)*w+i]; sp+=raw[size_t(j)*w+i]; ++n;}
            size_t at=size_t(y)*gw+x; I[at]=si/n; P[at]=sp/n; II[at]=I[at]*I[at]; IP[at]=I[at]*P[at];
        }
    });
    const int radius=std::max(1,int(snapPx/s+.5f));
    blur(I,gw,gh,radius,1); blur(P,gw,gh,radius,1); blur(II,gw,gh,radius,1); blur(IP,gw,gh,radius,1);
    std::vector<float>& A=II; std::vector<float>& B=IP;
    for(size_t i=0;i<reduced;++i) {float a=(IP[i]-I[i]*P[i])/(II[i]-I[i]*I[i]+4e-4f); A[i]=a; B[i]=P[i]-a*I[i];}
    blur(A,gw,gh,radius,1); blur(B,gw,gh,radius,1);
    sc.nearness.resize(count);
    concurrency::parallel_for(0,h,[&](int y) {
        const PF_Pixel* p=src.row(y);
        for(int x=0;x<w;++x) {
            float u=(x+.5f)/s, v=(y+.5f)/s;
            float d=snapPx>0?sample(A.data(),gw,gh,u,v)*guide[size_t(y)*w+x]+sample(B.data(),gw,gh,u,v):raw[size_t(y)*w+x];
            sc.nearness[size_t(y)*w+x]=std::clamp(d,0.f,1.f)*std::min(1.f,p[x].alpha/32.f);   // nothing there = far away
        }
    });
    if(snapPx>0) {
        const int radius=std::clamp(int(snapPx*.6f+.5f),2,10);
        // Twice: the second pass folds what is left of a staircase into one clean step.
        for(int pass=0;pass<2;++pass) sharpenSteps(sc.nearness,src,w,h,radius,subject.empty()?nullptr:&subject);
        // An ink line belongs to the nearer of the two things it separates: let the near depth run across its whole width.
        // Ink = clearly darker than its surroundings, so a thin line and never a whole dark area.
        std::vector<unsigned char> ink(count); std::vector<float> light(count);
        concurrency::parallel_for(0,h,[&](int y) {
            const PF_Pixel* p=src.row(y);
            for(int x=0;x<w;++x) light[size_t(y)*w+x]=(.299f*p[x].red+.587f*p[x].green+.114f*p[x].blue)/255.f;
        });
        std::vector<float> around=light; blur(around,w,h,std::max(4,radius),2);
        concurrency::parallel_for(0,h,[&](int y) {
            const PF_Pixel* p=src.row(y);
            for(int x=0;x<w;++x) {const size_t i=size_t(y)*w+x; ink[i]=p[x].alpha>128 && (light[i]<.72f*around[i]-.03f || std::max({p[x].red,p[x].green,p[x].blue})<56);}
        });
        for(int pass=0,passes=int(guardPx+2.5f);guardPx>0 && pass<passes;++pass) {
            std::vector<float> before=sc.nearness;
            concurrency::parallel_for(1,h-1,[&](int y) {
                for(int x=1;x<w-1;++x) {
                    const size_t i=size_t(y)*w+x; if(!ink[i]) continue;
                    float best=before[i];
                    for(int j=-1;j<=1;++j) for(int k=-1;k<=1;++k) best=std::max(best,before[i+j*w+k]);
                    sc.nearness[i]=best;
                }
            });
        }
    }
    // The foreground wins by a few pixels, so the ink outline drawn around it travels with it -
    // except across the matte's or the alpha's own edge, which is already exact.
    {
        std::vector<float> before=sc.nearness;
        spread(sc.nearness,w,h,std::clamp(int(guardPx+.5f),0,2));   // the ink itself is handled above: this only covers its soft rim
        concurrency::parallel_for(0,h,[&](int y) {
            const PF_Pixel* p=src.row(y);
            for(int x=0;x<w;++x) {
                const size_t i=size_t(y)*w+x;
                if(p[x].alpha<128 || (!subject.empty() && subject[i]<.5f)) sc.nearness[i]=before[i];
            }
        });
    }
    // Tile bounds for the ray march.
    sc.tw=(w+Tile-1)/Tile; sc.th=(h+Tile-1)/Tile; sc.lo.assign(size_t(sc.tw)*sc.th,1.f); sc.hi.assign(size_t(sc.tw)*sc.th,0.f);
    for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
        size_t t=size_t(y/Tile)*sc.tw+x/Tile; float d=sc.nearness[size_t(y)*w+x];
        sc.lo[t]=std::min(sc.lo[t],d); sc.hi[t]=std::max(sc.hi[t],d);
    }
    const int tiles=int(std::ceil(reachPx/Tile))+1;
    spread(sc.hi,sc.tw,sc.th,tiles); spread(sc.lo,sc.tw,sc.th,-tiles);
    // Background plate: the picture with everything that stands in front of its surroundings removed and filled in.
    const int ps=sc.ps=count>1200000?2:1, pw=sc.pw=(w+ps-1)/ps, ph=sc.ph=(h+ps-1)/ps; const size_t pcount=size_t(pw)*ph;
    std::vector<float> depthSmall(pcount); sc.plate.assign(pcount*5,0.f);
    concurrency::parallel_for(0,ph,[&](int y) {
        for(int x=0;x<pw;++x) {
            float sum[4]={0,0,0,0}, farthest=1; int n=0;
            for(int j=y*ps;j<std::min(h,y*ps+ps);++j) {
                const PF_Pixel* p=src.row(j);
                for(int i=x*ps;i<std::min(w,x*ps+ps);++i) {
                    float a=p[i].alpha/255.f; sum[0]+=p[i].alpha; sum[1]+=p[i].red*a; sum[2]+=p[i].green*a; sum[3]+=p[i].blue*a;
                    farthest=std::min(farthest,sc.nearness[size_t(j)*w+i]); ++n;
                }
            }
            float* o=&sc.plate[(size_t(y)*pw+x)*5]; for(int c=0;c<4;++c) o[c]=sum[c]/n; o[4]=farthest; depthSmall[size_t(y)*pw+x]=farthest;
        }
    });
    std::vector<float> ground=depthSmall;
    spread(ground,pw,ph,-(int(std::ceil(std::min(reachPx,160.f)/ps))+2));
    std::vector<float> keep(pcount);
    for(size_t i=0;i<pcount;++i) {
        keep[i]=depthSmall[i]<=ground[i]+.1f?1.f:0.f;
        if(keep[i]==0) for(int c=0;c<5;++c) sc.plate[i*5+c]=0;
    }
    // Drop the rim of what is kept as well: those pixels still carry some of the foreground's outline.
    {
        std::vector<float> rim=keep; spread(rim,pw,ph,-std::max(1,int(std::ceil(2.f/ps))));
        for(size_t i=0;i<pcount;++i) if(keep[i]>0 && rim[i]==0) {keep[i]=0; for(int c=0;c<5;++c) sc.plate[i*5+c]=0;}
    }
    fillHoles(sc.plate,keep,pw,ph);
    return scenes.put(key,std::move(sc));
}

// Catmull-Rom sample of the layer as premultiplied {a,r,g,b}; x,y in pixels with centres on integers.
inline void cubic(const Img& im,float x,float y,float out[4]) {
    x=std::clamp(x,0.f,float(im.w-1)); y=std::clamp(y,0.f,float(im.h-1));
    const int ix=int(x), iy=int(y); const float fx=x-ix, fy=y-iy;
    auto weights=[](float t,float k[4]) {
        k[0]=((-.5f*t+1)*t-.5f)*t; k[1]=(1.5f*t-2.5f)*t*t+1; k[2]=((-1.5f*t+2)*t+.5f)*t; k[3]=(.5f*t-.5f)*t*t;
    };
    float kx[4],ky[4]; weights(fx,kx); weights(fy,ky);
    float sum[4]={0,0,0,0};
    for(int j=0;j<4;++j) {
        const PF_Pixel* row=im.row(std::clamp(iy+j-1,0,im.h-1));
        float line[4]={0,0,0,0};
        for(int i=0;i<4;++i) {
            const PF_Pixel& p=row[std::clamp(ix+i-1,0,im.w-1)]; const float a=p.alpha*(1.f/255.f)*kx[i];
            line[0]+=p.alpha*kx[i]; line[1]+=p.red*a; line[2]+=p.green*a; line[3]+=p.blue*a;
        }
        for(int c=0;c<4;++c) sum[c]+=line[c]*ky[j];
    }
    out[0]=std::clamp(sum[0],0.f,255.f);
    for(int c=1;c<4;++c) out[c]=std::clamp(sum[c],0.f,out[0]);
}

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.topic("Camera Motion",MotionTopic,true);
    p.menu("Motion",12,"None|Sway Sideways|Sway Up and Down|Orbit|Figure Eight|Dolly In|Dolly Out|Push Pull|Slide Across|Rise Up|Handheld|Breathing Zoom",4,Motion);
    p.slider("Amount",0,400,100,MotionAmount,PF_Precision_INTEGER);
    p.slider("Speed",0,400,100,MotionSpeed,PF_Precision_INTEGER);
    p.slider("Start (s)",-60,60,0,MotionOffset,PF_Precision_HUNDREDTHS);
    p.end(MotionEnd);
    p.topic("Manual Camera",CameraTopic);
    p.slider("Shift X",-10,10,0,ShiftX,PF_Precision_HUNDREDTHS);
    p.slider("Shift Y",-10,10,0,ShiftY,PF_Precision_HUNDREDTHS);
    p.slider("Dolly",-40,40,0,Dolly,PF_Precision_HUNDREDTHS);
    p.end(CameraEnd);
    p.topic("Depth",DepthTopic);
    p.menu("Detail",3,"Fast|Balanced|Fine",2,Detail);
    p.slider("Still Plane",0,100,50,FocusPlane);
    p.slider("Depth Strength",0,300,100,Strength,PF_Precision_INTEGER);
    p.slider("Depth Soften (px)",0,60,4,DepthSoften);
    p.box("Show Depth",false,ShowDepth);
    p.end(DepthEnd);
    p.topic("Framing",FrameTopic);
    p.box("Auto Fit Edges",true,AutoFit);
    p.slider("Extra Crop In",0,40,0,CropIn);
    p.menu("Edges",3,"Stretch|Mirror|Transparent",1,Edges);
    p.end(FrameEnd);
    p.topic("Definition",DefinitionTopic);
    p.menu("Method",2,"Crisp Layers|Classic Stretch",1,Method);
    p.slider("Edge Snap (px)",0,40,10,EdgeSnap);
    p.slider("Outline Guard (px)",0,12,3,OutlineGuard);
    p.box("Show Filled Areas",false,ShowFill);
    p.box("Character Edges (AI Matte)",true,UseMatte);
    p.end(DefinitionEnd);
    p.topic("3D Camera",SpaceTopic,true);
    p.box("Follow Comp Camera (3D Layer)",true,FollowCamera);
    p.slider("3D Depth (px)",0,2000,150,Thickness,PF_Precision_INTEGER);
    p.end(SpaceEnd);
    out_data->num_params=Count;
    return p.err;
}

// Where the comp camera stands, in this layer's own pixel coordinates (x right, y down, z away from the
// viewer, so a camera in front of the layer has a negative z). False for a 2D layer or a comp with no camera.
bool cameraInLayer(PF_InData* in,float out[3]) {
    wchar_t test[96];   // ZT_PARALLAX_TESTCAM="x,y,z" stands in for the comp camera in the offline test host
    if(GetEnvironmentVariableW(L"ZT_PARALLAX_TESTCAM",test,96)) return swscanf_s(test,L"%f,%f,%f",out,out+1,out+2)==3;
    if(!in || !in->pica_basicP || !in->effect_ref) return false;
    const AEGP_PFInterfaceSuite1* effects=nullptr; const AEGP_LayerSuite5* layers=nullptr;
    if(in->pica_basicP->AcquireSuite(kAEGPPFInterfaceSuite,kAEGPPFInterfaceSuiteVersion1,reinterpret_cast<const void**>(&effects))!=kSPNoError || !effects) return false;
    bool found=false;
    if(in->pica_basicP->AcquireSuite(kAEGPLayerSuite,kAEGPLayerSuiteVersion5,reinterpret_cast<const void**>(&layers))==kSPNoError && layers) {
        A_Time when={0,1}; AEGP_LayerH camera=nullptr, layer=nullptr; A_Boolean is3D=FALSE;
        A_Matrix4 cam,own; AEFX_CLR_STRUCT(cam); AEFX_CLR_STRUCT(own);
        A_Err err=effects->AEGP_ConvertEffectToCompTime(in->effect_ref,in->current_time,in->time_scale,&when);
        if(!err) err=effects->AEGP_GetEffectLayer(in->effect_ref,&layer);
        if(!err && layer) err=layers->AEGP_IsLayer3D(layer,&is3D);
        if(!err && layer && is3D) err=effects->AEGP_GetEffectCamera(in->effect_ref,&when,&camera);
        if(!err && camera) err=layers->AEGP_GetLayerToWorldXform(camera,&when,&cam);
        if(!err && camera) err=layers->AEGP_GetLayerToWorldXform(layer,&when,&own);
        if(!err && camera) {
            // world = local * own (row vectors): undo the layer's rotation, scale and position
            const double (*m)[4]=own.mat;
            const double d[3]={cam.mat[3][0]-m[3][0],cam.mat[3][1]-m[3][1],cam.mat[3][2]-m[3][2]};
            const double det=m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])-m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0])+m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
            if(std::abs(det)>1e-9) {
                double inv[3][3];
                inv[0][0]=(m[1][1]*m[2][2]-m[1][2]*m[2][1])/det; inv[0][1]=(m[0][2]*m[2][1]-m[0][1]*m[2][2])/det; inv[0][2]=(m[0][1]*m[1][2]-m[0][2]*m[1][1])/det;
                inv[1][0]=(m[1][2]*m[2][0]-m[1][0]*m[2][2])/det; inv[1][1]=(m[0][0]*m[2][2]-m[0][2]*m[2][0])/det; inv[1][2]=(m[0][2]*m[1][0]-m[0][0]*m[1][2])/det;
                inv[2][0]=(m[1][0]*m[2][1]-m[1][1]*m[2][0])/det; inv[2][1]=(m[0][1]*m[2][0]-m[0][0]*m[2][1])/det; inv[2][2]=(m[0][0]*m[1][1]-m[0][1]*m[1][0])/det;
                for(int i=0;i<3;++i) out[i]=float(d[0]*inv[0][i]+d[1]*inv[1][i]+d[2]*inv[2][i]);
                found=true;
            }
        }
        in->pica_basicP->ReleaseSuite(kAEGPLayerSuite,kAEGPLayerSuiteVersion5);
    }
    in->pica_basicP->ReleaseSuite(kAEGPPFInterfaceSuite,kAEGPPFInterfaceSuiteVersion1);
    return found;
}

void render(PF_InData* in,PF_ParamDef* params[],const Img& src,const Img& dst) {
    constexpr float tau=6.2831853f;
    static const int sides[]={392,518,770};
    const float down=float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    auto base=depth.get(src,sides[std::clamp(choice(params,Detail),1,3)-1]);
    const bool crisp=choice(params,Method)==1;
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h);
    // Camera: shift in % of the frame, dolly in % of scale, both at full depth difference.
    float sx=number(params,ShiftX), sy=number(params,ShiftY), dolly=number(params,Dolly);
    // Largest travel the chosen motion ever reaches, so Auto Fit can hold one steady crop for the whole move.
    float reachX=std::abs(sx), reachY=std::abs(sy), reachDolly=std::abs(dolly);
    const float amount=number(params,MotionAmount)*.01f;
    const float t=(float(seconds(in))-number(params,MotionOffset))*number(params,MotionSpeed)*.01f;
    const float turn=tau*t*.25f;                      // one cycle every four seconds at Speed 100
    const float along=progress(in);
    switch(choice(params,Motion)) {
    case SwaySide: sx+=1.5f*amount*std::sin(turn); reachX+=1.5f*amount; break;
    case SwayUp: sy+=1.2f*amount*std::sin(turn); reachY+=1.2f*amount; break;
    case Orbit: sx+=1.5f*amount*std::sin(turn); sy+=.8f*amount*std::cos(turn); reachX+=1.5f*amount; reachY+=.8f*amount; break;
    case FigureEight: sx+=1.5f*amount*std::sin(turn); sy+=.8f*amount*std::sin(2*turn); reachX+=1.5f*amount; reachY+=.8f*amount; break;
    case DollyIn: dolly+=8*amount*along; reachDolly+=8*amount; break;
    case DollyOut: dolly+=8*amount*(1-along); reachDolly+=8*amount; break;
    case PushPull: dolly+=5*amount*std::sin(turn); reachDolly+=5*amount; break;
    case SlideAcross: sx+=2.5f*amount*(2*along-1); reachX+=2.5f*amount; break;
    case RiseUp: sy+=2*amount*(2*along-1); reachY+=2*amount; break;
    case Handheld:
        sx+=amount*(.7f*std::sin(turn*1.3f)+.4f*std::sin(turn*3.1f+1.7f)+.2f*std::sin(turn*7.3f+.4f));
        sy+=amount*(.6f*std::sin(turn*1.7f+2.1f)+.35f*std::sin(turn*4.3f+.9f)+.2f*std::sin(turn*8.9f+3.3f));
        dolly+=amount*.8f*std::sin(turn*.9f+1.1f);
        reachX+=1.3f*amount; reachY+=1.15f*amount; reachDolly+=.8f*amount;
        break;
    case BreathingZoom: dolly+=2.5f*amount*(.5f-.5f*std::cos(turn)); sy+=.25f*amount*std::sin(turn); reachDolly+=2.5f*amount; reachY+=.25f*amount; break;
    default: break;
    }
    const float strength=number(params,Strength)*.01f, plane=number(params,FocusPlane)*.01f;
    float moveX=sx*.01f*src.w*strength, moveY=sy*.01f*src.h*strength, zoom=dolly*.01f*strength;
    // A 3D layer under a comp camera: treat the picture as a relief `3D Depth` pixels thick and look at it from
    // where the camera really is. A point raised z above the layer is seen at p + (p - camera) * z / distance.
    float cameraReach=0, eye[3];
    if(ticked(params,FollowCamera) && number(params,Thickness)>0 && cameraInLayer(in,eye) && std::abs(eye[2])>1) {
        const float k=std::min(.45f,number(params,Thickness)*strength/std::abs(eye[2]));
        const float addX=k*(src.w*.5f-eye[0]*down), addY=k*(src.h*.5f-eye[1]*down);
        moveX+=addX; moveY+=addY; zoom+=k;
        // Rounded up in big steps, so moving the camera does not rebuild the scene every frame.
        const float needed=std::hypot(addX,addY)+k*.5f*std::hypot(float(src.w),float(src.h));
        cameraReach=64; while(cameraReach<needed) cameraReach*=2;
    }
    float cropIn=1;
    if(ticked(params,AutoFit)) {
        // The farthest any point can be pulled, as a fraction of the half frame.
        const float depthSpan=std::max(plane,1-plane)*strength;
        const float pull=depthSpan*(reachDolly*.01f+.02f*std::max(reachX,reachY));
        cropIn=1/std::max(.5f,1-pull);
    }
    cropIn*=1+number(params,CropIn)*.01f;
    const int edges=choice(params,Edges);
    const float cx=src.w*.5f, cy=src.h*.5f;
    const bool showDepth=ticked(params,ShowDepth);
    auto drawDepth=[&](const float* nearness) {
        concurrency::parallel_for(0,h,[&](int y) {
            const PF_Pixel* sp=src.row(y); PF_Pixel* d=dst.row(y);
            for(int x=0;x<w;++x) {d[x].alpha=sp[x].alpha; d[x].red=d[x].green=d[x].blue=byte(255*nearness[size_t(y)*src.w+x]);}
        });
    };
    if(crisp) {
        // The farthest two depths can be pulled apart, in pixels: sizes the background plate and the search.
        const float reachPx=cameraReach+strength*(std::hypot(reachX*.01f*src.w,reachY*.01f*src.h)+reachDolly*.01f*.5f*std::hypot(float(src.w),float(src.h)));
        const float soften=number(params,DepthSoften)*down, snap=number(params,EdgeSnap)*down, guard=number(params,OutlineGuard)*down;
        const int reachStep=int(std::ceil(reachPx/Tile));
        uint64_t seed=uint64_t(choice(params,Detail))*0x9E3779B97F4A7C15ull^uint64_t(int(soften*8))<<20^uint64_t(int(snap*8))<<34^uint64_t(reachStep)<<48^uint64_t(int(guard*4))<<58;
        const bool useMatte=ticked(params,UseMatte);
        const uint64_t key=fingerprint(src,seed^(useMatte?0x5555u:0));
        auto scene=scenes.find(key);
        if(!scene) {
            std::shared_ptr<MatteMap> matte=useMatte?character.get(src):nullptr;
            scene=build(src,*base,soften,snap,guard,float(reachStep*Tile),matte.get(),key);
        }
        const Scene& sc=*scene;
        if(showDepth) {drawDepth(sc.nearness.data()); return;}
        const bool showFill=ticked(params,ShowFill);
        if(moveX==0 && moveY==0 && zoom==0 && cropIn==1 && !showFill) {copy(src,dst); return;}
        const float* depthMap=sc.nearness.data();
        auto mirror=[](float v,float n){v=std::fmod(std::abs(v),2*n); return v>n?2*n-v:v;};
        // Pass 1: the visible surface, and how much of a gap each pixel is looking into.
        std::vector<PF_Pixel> front(size_t(w)*h),behind(size_t(w)*h); std::vector<float> gaps(size_t(w)*h,0.f),behindDepth(size_t(w)*h,-1.f);
        std::atomic<bool> anyGap{false};
        concurrency::parallel_for(0,h,[&](int y) {
            for(int x=0;x<w;++x) {
                const float vx=cx+(x+.5f-cx)/cropIn, vy=cy+(y+.5f-cy)/cropIn;
                // A source point q at depth s is seen at q + s*(move + (q-c)*zoom); solved for q:
                auto at=[&](float s,float& qx,float& qy) {float k=1/(1+s*zoom); qx=(vx-s*moveX+s*zoom*cx)*k; qy=(vy-s*moveY+s*zoom*cy)*k;};
                const size_t tile=size_t(std::clamp(int(vy)/Tile,0,sc.th-1))*sc.tw+std::clamp(int(vx)/Tile,0,sc.tw-1);
                const float sLo=sc.lo[tile]-plane, sHi=sc.hi[tile]-plane;
                float ax,ay,bx,by; at(sHi,ax,ay); at(sLo,bx,by);
                const int steps=std::clamp(int(std::ceil(std::hypot(ax-bx,ay-by)))+1,1,160);
                // March from the nearest possible depth towards the farthest: the first surface met is the visible one.
                float sHit=sLo, sMiss=sHi; bool inside=sample(depthMap,src.w,src.h,ax,ay)-plane>=sHi;
                if(inside) sHit=sHi;
                else for(int i=1;i<=steps;++i) {
                    float s=sHi+(sLo-sHi)*i/steps, qx,qy; at(s,qx,qy);
                    if(sample(depthMap,src.w,src.h,qx,qy)-plane>=s) {sHit=s; break;}
                    sMiss=s;
                }
                if(!inside) for(int i=0;i<5;++i) {
                    float s=.5f*(sHit+sMiss), qx,qy; at(s,qx,qy);
                    if(sample(depthMap,src.w,src.h,qx,qy)-plane>=s) sHit=s; else sMiss=s;
                }
                float qx,qy; at(sHit,qx,qy);
                // How hard is the picture being stretched here? On the wall of a depth step, very: that is a gap.
                float mx=moveX+(qx-cx)*zoom, my=moveY+(qy-cy)*zoom; const float length=std::hypot(mx,my);
                float gap=0;
                if(length>.5f) {
                    mx*=.75f/length; my*=.75f/length;
                    float slope=(sample(depthMap,src.w,src.h,qx+mx,qy+my)-sample(depthMap,src.w,src.h,qx-mx,qy-my))/1.5f*length;
                    gap=smooth(.3f,.9f,slope);
                    if(gap>0) {
                        // The surface directly behind this edge: a few pixels back along the way the ray came.
                        // Walk out until the depth has clearly dropped, then a little further to be clear of the edge's own blend.
                        const float ux=mx/.75f, uy=my/.75f, top=sample(depthMap,src.w,src.h,qx+mx,qy+my);
                        float reach=3.5f;
                        for(float d=1.5f;d<16;d+=1) if(sample(depthMap,src.w,src.h,qx-ux*d,qy-uy*d)<top-.04f) {reach=d+3; break;}
                        const float fx=qx-ux*reach, fy=qy-uy*reach;
                        float far4[4]; cubic(src,std::clamp(fx-.5f,0.f,float(src.w-1)),std::clamp(fy-.5f,0.f,float(src.h-1)),far4);
                        PF_Pixel& b=behind[size_t(y)*w+x]; b.alpha=byte(far4[0]); b.red=byte(far4[1]); b.green=byte(far4[2]); b.blue=byte(far4[3]);
                        behindDepth[size_t(y)*w+x]=sample(depthMap,src.w,src.h,fx,fy);
                    }
                }
                float px=qx-.5f, py=qy-.5f;
                const bool outside=px<-.5f || py<-.5f || px>src.w-.5f || py>src.h-.5f;
                float c[4]={0,0,0,0};
                if(!(outside && edges==3)) {
                    if(edges==2) {px=mirror(px,float(src.w-1)); py=mirror(py,float(src.h-1));}
                    cubic(src,px,py,c);
                }
                PF_Pixel& f=front[size_t(y)*w+x]; f.alpha=byte(c[0]); f.red=byte(c[1]); f.green=byte(c[2]); f.blue=byte(c[3]);
                if(gap>0) {gaps[size_t(y)*w+x]=gap; anyGap=true;}
            }
        });
        // Close pin-holes and give the gap a soft rim, so no shards of the real background are left stranded in it.
        if(anyGap) {
            const int close=std::max(1,int(2*down+.5f));
            spread(gaps,w,h,close); spread(gaps,w,h,-close); blur(gaps,w,h,1,2);
            // Gap pixels added just now have no "surface behind" of their own yet: borrow it from their neighbours.
            for(int pass=0;pass<close+2;++pass) {
                std::vector<float> levels=behindDepth; std::vector<PF_Pixel> colours=behind;
                concurrency::parallel_for(1,h-1,[&](int y) {
                    for(int x=1;x<w-1;++x) {
                        const size_t i=size_t(y)*w+x; if(gaps[i]<=0 || levels[i]>=0) continue;
                        float sum[5]={0,0,0,0,0}; int n=0;
                        for(int j=-1;j<=1;++j) for(int k=-1;k<=1;++k) {
                            const size_t q=i+j*w+k; if(levels[q]<0) continue;
                            sum[0]+=colours[q].alpha; sum[1]+=colours[q].red; sum[2]+=colours[q].green; sum[3]+=colours[q].blue; sum[4]+=levels[q]; ++n;
                        }
                        if(n) {behind[i].alpha=byte(sum[0]/n); behind[i].red=byte(sum[1]/n); behind[i].green=byte(sum[2]/n); behind[i].blue=byte(sum[3]/n); behindDepth[i]=sum[4]/n;}
                    }
                });
            }
            // Even the borrowed colours out, so a wide gap reads as a soft surface and not as streaks.
            for(int pass=0;pass<2;++pass) {
                std::vector<float> levels=behindDepth; std::vector<PF_Pixel> colours=behind;
                concurrency::parallel_for(2,h-2,[&](int y) {
                    for(int x=2;x<w-2;++x) {
                        const size_t i=size_t(y)*w+x; if(levels[i]<0) continue;
                        float sum[4]={0,0,0,0}; int n=0;
                        for(int j=-2;j<=2;++j) for(int k=-2;k<=2;++k) {
                            const size_t q=i+j*w+k; if(levels[q]<0 || std::abs(levels[q]-levels[i])>.08f) continue;
                            sum[0]+=colours[q].alpha; sum[1]+=colours[q].red; sum[2]+=colours[q].green; sum[3]+=colours[q].blue; ++n;
                        }
                        behind[i].alpha=byte(sum[0]/n); behind[i].red=byte(sum[1]/n); behind[i].green=byte(sum[2]/n); behind[i].blue=byte(sum[3]/n);
                    }
                });
            }
        }
        // Pass 2: fill the gaps from the background plate.
        concurrency::parallel_for(0,h,[&](int y) {
            PF_Pixel* d=dst.row(y);
            for(int x=0;x<w;++x) {
                const float vx=cx+(x+.5f-cx)/cropIn, vy=cy+(y+.5f-cy)/cropIn;
                auto at=[&](float s,float& qx,float& qy) {float k=1/(1+s*zoom); qx=(vx-s*moveX+s*zoom*cx)*k; qy=(vy-s*moveY+s*zoom*cy)*k;};
                const PF_Pixel& f=front[size_t(y)*w+x];
                float c[4]={float(f.alpha),float(f.red),float(f.green),float(f.blue)};
                const float gap=gaps[size_t(y)*w+x];
                if(gap>0) {
                    // Behind the edge: look the same ray up in the background plate, whose depth is smooth.
                    float ux=vx,uy=vy,plateDepth=0;
                    for(int i=0;i<5;++i) {
                        float u=std::clamp(ux/sc.ps-.5f,0.f,float(sc.pw-1)), v=std::clamp(uy/sc.ps-.5f,0.f,float(sc.ph-1));
                        int x0=int(u),y0=int(v),x1=std::min(x0+1,sc.pw-1),y1=std::min(y0+1,sc.ph-1); float tx=u-x0,ty=v-y0;
                        float depthHere=(sc.plate[(size_t(y0)*sc.pw+x0)*5+4]*(1-tx)+sc.plate[(size_t(y0)*sc.pw+x1)*5+4]*tx)*(1-ty)
                                       +(sc.plate[(size_t(y1)*sc.pw+x0)*5+4]*(1-tx)+sc.plate[(size_t(y1)*sc.pw+x1)*5+4]*tx)*ty;
                        plateDepth=depthHere; at(depthHere-plane,ux,uy);
                    }
                    float back[4]={0,0,0,0};
                    const bool off=ux<0 || uy<0 || ux>src.w || uy>src.h;
                    if(!(off && edges==3)) {
                        if(edges==2) {ux=mirror(ux,float(src.w)); uy=mirror(uy,float(src.h));}
                        float u=std::clamp(ux/sc.ps-.5f,0.f,float(sc.pw-1)), v=std::clamp(uy/sc.ps-.5f,0.f,float(sc.ph-1));
                        int x0=int(u),y0=int(v),x1=std::min(x0+1,sc.pw-1),y1=std::min(y0+1,sc.ph-1); float tx=u-x0,ty=v-y0;
                        for(int n=0;n<4;++n)
                            back[n]=(sc.plate[(size_t(y0)*sc.pw+x0)*5+n]*(1-tx)+sc.plate[(size_t(y0)*sc.pw+x1)*5+n]*tx)*(1-ty)
                                   +(sc.plate[(size_t(y1)*sc.pw+x0)*5+n]*(1-tx)+sc.plate[(size_t(y1)*sc.pw+x1)*5+n]*tx)*ty;
                    }
                    // The plate holds the farthest layer. If something nearer sits right behind this edge (hair behind
                    // a cheek), carry that surface across the gap instead of letting the far background show through.
                    const float level=behindDepth[size_t(y)*w+x];
                    if(level>=0) {
                        const PF_Pixel& b=behind[size_t(y)*w+x]; const float nearer=smooth(.0f,.03f,level-plateDepth);
                        const float local[4]={float(b.alpha),float(b.red),float(b.green),float(b.blue)};
                        for(int n=0;n<4;++n) back[n]+=(local[n]-back[n])*nearer;
                    }
                    if(showFill) {back[0]=255; back[1]=255; back[2]=0; back[3]=200;}
                    for(int n=0;n<4;++n) c[n]+=(back[n]-c[n])*gap;
                }
                const float inv=c[0]>0?255.f/c[0]:0.f;
                d[x].alpha=byte(c[0]); d[x].red=byte(c[1]*inv); d[x].green=byte(c[2]*inv); d[x].blue=byte(c[3]*inv);
            }
        });
        return;
    }
    DepthMap map=*base;
    // Let the foreground win by one map pixel so its outline moves with it, not with what is behind.
    spread(map.v,map.w,map.h,1);
    std::vector<float> nearness=fit(map,src.w,src.h,number(params,DepthSoften)*down);
    if(showDepth) {drawDepth(nearness.data()); return;}
    if(moveX==0 && moveY==0 && zoom==0 && cropIn==1) {copy(src,dst); return;}
    concurrency::parallel_for(0,h,[&](int y) {
        PF_Pixel* d=dst.row(y);
        for(int x=0;x<w;++x) {
            const float vx=cx+(x+.5f-cx)/cropIn, vy=cy+(y+.5f-cy)/cropIn;
            // Find the source point that lands here: its own depth decides how far it travelled.
            float qx=vx,qy=vy;
            for(int i=0;i<8;++i) {
                float k=sample(nearness.data(),src.w,src.h,qx,qy)-plane;
                qx=vx-k*(moveX+(qx-cx)*zoom); qy=vy-k*(moveY+(qy-cy)*zoom);
            }
            float px=qx-.5f, py=qy-.5f;
            bool outside=px<-.5f || py<-.5f || px>src.w-.5f || py>src.h-.5f;
            if(outside && edges==3) {d[x]=PF_Pixel{0,0,0,0}; continue;}
            if(edges==2) {
                auto mirror=[](float v,float n){v=std::fmod(std::abs(v),2*n); return v>n?2*n-v:v;};
                px=mirror(px,float(src.w-1)); py=mirror(py,float(src.h-1));
            }
            float c[4]; ztfx::sampleBilinear(src,px,py,c);
            d[x].alpha=byte(c[0]); d[x].red=byte(c[1]); d[x].green=byte(c[2]); d[x].blue=byte(c[3]);
        }
    });
}
void release() {depth.reset(); character.reset(); scenes.clear();}
const Plugin plugin{"ZT Parallax","Neural 2.5D camera moves from a single frame: sway, orbit, dolly, handheld and more.",
                    BUILD_VERSION,PF_OutFlag_NON_PARAM_VARY,setup,render,release,nullptr,PF_OutFlag2_I_USE_3D_CAMERA};
}
ZT_AI_ENTRY(plugin)
