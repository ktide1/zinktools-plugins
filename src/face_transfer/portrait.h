#pragma once
#include <chrono>
// Neural portrait animation for ZT Face Transfer.
// Pipeline: 66-landmark crop -> appearance volume + implicit keypoints (LivePortrait, MIT)
// -> edited keypoints (sliders, presets and/or performer layer) -> stitching -> generator
// -> optional 2x super-resolution (Real-ESRGAN compact, BSD-3) -> detail-locked paste back.
#include "tracker.h"
#include <cmath>
#include <cstring>
#include <memory>

namespace ztfx::transfer {
// Maps crop coordinates (0..511, pixel centres on integers) to image pixels.
struct Affine {
    float a,b,c,d,e,f;
    Point map(float u,float v) const {return {a*u+b*v+c,d*u+e*v+f};}
};
struct Motion {float pitch,yaw,roll,scale,t[3],exp[21][3],kp[21][3];};
struct Analysis {
    uint64_t key=0;
    int found=0;        // 0 no face, 1 face box, 2 landmarks, 3 placed by hand
    Affine crop{};
    Motion motion{};
    std::vector<float> feature,identity;   // identity: the generator's unedited reconstruction
};
// Expression values are in panel units (-100..100); head angles are degrees.
struct Settings {
    float padding=2.3f,feather=.5f,mix=1,detailLock=1;
    int sharp=0;      // 0 auto, 1 off, 2 always
    int view=0;       // 0 result, 1 split compare, 2 face region
    float eyesWeight=1,mouthWeight=1,faceWeight=1,headWeight=0,intensity=1;
    bool carry=false;
    float browL=0,browR=0,furrow=0,eyeL=0,eyeR=0,pupilLX=0,pupilLY=0,pupilRX=0,pupilRY=0;
    float smile=0,aaa=0,eee=0,woo=0,upperLip=0,lowerLip=0,neck=0;
    float pitch=0,yaw=0,roll=0,shiftX=0,shiftY=0,size=0;
    bool manual=false; float faceX=0,faceY=0,faceSize=0;   // hand-placed face: centre and width in layer pixels
    bool edits() const {
        for(float v:{browL,browR,furrow,eyeL,eyeR,pupilLX,pupilLY,pupilRX,pupilRY,smile,aaa,eee,woo,
                     upperLip,lowerLip,neck,pitch,yaw,roll,shiftX,shiftY,size})
            if(v!=0) return true;
        return false;
    }
};

inline Affine cropFrame(const Face& face,float padding) {
    Point eyes{0,0},mean{0,0};
    for(int i=36;i<48;++i) eyes=eyes+face[i];
    eyes=eyes*(1.f/12);
    for(auto p:face) mean=mean+p;
    mean=mean*(1.f/face.size());
    Point lip=(face[48]+face[54])*.5f, uy=lip-eyes;
    float length=std::max(1e-3f,std::hypot(uy.x,uy.y));
    uy=uy*(1.f/length);
    Point ux{uy.y,-uy.x};
    float lo[2]={1e9f,1e9f},hi[2]={-1e9f,-1e9f};
    for(auto p:face) {
        Point q=p-mean;
        float r[2]={q.x*ux.x+q.y*ux.y,q.x*uy.x+q.y*uy.y};
        for(int k=0;k<2;++k){lo[k]=std::min(lo[k],r[k]);hi[k]=std::max(hi[k],r[k]);}
    }
    float size=std::max(hi[0]-lo[0],hi[1]-lo[1])*padding;
    Point centre=mean+ux*((lo[0]+hi[0])*.5f)+uy*((lo[1]+hi[1])*.5f)+uy*(-.125f*size);
    float k=size/512;
    return {ux.x*k,uy.x*k,centre.x-(ux.x+uy.x)*k*255.5f,
            ux.y*k,uy.y*k,centre.y-(ux.y+uy.y)*k*255.5f};
}

// An upright crop around a face given by its centre and width.
inline Affine cropBox(float cx,float cy,float faceWidth,float padding) {
    float size=faceWidth*padding, k=size/512;
    return {k,0,cx-k*255.5f, 0,k,cy-.125f*size-k*255.5f};
}

class Engine {
    Tracker tracker;
    Ort::Session appearance{nullptr},extractor{nullptr},stitcher{nullptr},generator{nullptr},upscaler{nullptr};
    std::array<std::shared_ptr<Analysis>,24> cache;
    size_t slot=0;
    Ort::MemoryInfo memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);

    static uint64_t hash(const Img& image,float padding) {
        uint64_t h=0x9E3779B97F4A7C15ull^(uint64_t(image.w)<<32)^uint64_t(image.h);
        uint32_t bits; std::memcpy(&bits,&padding,4); h^=bits;
        const size_t words=size_t(image.w)/2;
        for(int y=0;y<image.h;++y) {
            auto* row=reinterpret_cast<const unsigned char*>(image.row(y));
            for(size_t i=0;i<words;++i) {
                uint64_t w; std::memcpy(&w,row+i*8,8);
                h=(h^w)*0xFF51AFD7ED558CCDull; h^=h>>29;
            }
            if(image.w&1) {uint32_t w; std::memcpy(&w,row+words*8,4); h=(h^w)*0xFF51AFD7ED558CCDull; h^=h>>29;}
        }
        return h;
    }
    static void cropTensor(const Img& image,const Affine& A,std::vector<float>& out) {
        constexpr int n=256, plane=n*n;
        out.resize(3*plane);
        int ss=std::clamp(int(std::ceil(2*std::hypot(A.a,A.d))),1,4);
        float norm=1.f/(255.f*ss*ss);
        for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
            float sum[4]={0,0,0,0};
            for(int j=0;j<ss;++j) for(int i=0;i<ss;++i) {
                Point p=A.map(2*(x+(i+.5f)/ss)-.5f,2*(y+(j+.5f)/ss)-.5f);
                float pixel[4]; sampleBilinear(image,p.x,p.y,pixel);
                for(int c=1;c<4;++c) sum[c]+=pixel[c];
            }
            for(int c=0;c<3;++c) out[c*plane+y*n+x]=sum[c+1]*norm;
        }
    }
    static float degrees(const float* bins) {
        float top=*std::max_element(bins,bins+66),total=0,value=0;
        for(int i=0;i<66;++i){float e=std::exp(bins[i]-top);total+=e;value+=e*i;}
        return value/total*3-97.5f;
    }
    std::shared_ptr<Analysis> analyze(const Img& image,float padding,bool wantFeature,const Settings* place=nullptr) {
        uint64_t key=hash(image,padding);
        if(place && place->manual) {
            const float v[3]={place->faceX,place->faceY,place->faceSize};
            for(float f:v) {uint32_t bits; std::memcpy(&bits,&f,4); key=(key^bits)*0xFF51AFD7ED558CCDull; key^=key>>29;}
        }
        std::shared_ptr<Analysis> found;
        for(auto& entry:cache) if(entry && entry->key==key) found=entry;
        std::vector<float> rgb;
        const int64_t dims[]={1,3,256,256};
        const char* in="img";
        if(!found) {
            found=std::make_shared<Analysis>();
            found->key=key;
            cache[slot++%cache.size()]=found;      // a miss is remembered too, so it is not searched for again every frame
            if(place && place->manual) {
                found->found=3; found->crop=cropBox(place->faceX,place->faceY,std::max(8.f,place->faceSize),padding/1.45f);
            } else {
                Face face{}; Tracker::Hit box;
                found->found=tracker.locate(image,face,box);
                if(!found->found) return nullptr;
                found->crop=found->found==2?cropFrame(face,padding):cropBox(box.cx,box.cy,box.size,padding/1.45f);
                if(GetEnvironmentVariableW(L"ZT_FACE_DEBUG",nullptr,0)) {
                    Affine a=cropFrame(face,padding), b=cropBox(box.cx,box.cy,box.size,padding/1.45f);
                    std::fprintf(stderr,"face: mode %d heat %.2f box %.0f,%.0f size %.0f | landmark crop k %.3f c %.0f,%.0f | box crop k %.3f c %.0f,%.0f\n",
                                 found->found,box.heat,box.cx,box.cy,box.size,std::hypot(a.a,a.d),a.map(255.5f,255.5f).x,a.map(255.5f,255.5f).y,b.a,b.map(255.5f,255.5f).x,b.map(255.5f,255.5f).y);
                }
            }
            cropTensor(image,found->crop,rgb);
            auto tensor=Ort::Value::CreateTensor<float>(memory,rgb.data(),rgb.size(),dims,4);
            const char* names[]={"pitch","yaw","roll","t","exp","scale","kp"};
            auto out=extractor.Run(Ort::RunOptions{nullptr},&in,&tensor,1,names,7);
            Motion& m=found->motion;
            m.pitch=degrees(out[0].GetTensorData<float>());
            m.yaw=degrees(out[1].GetTensorData<float>());
            m.roll=degrees(out[2].GetTensorData<float>());
            std::memcpy(m.t,out[3].GetTensorData<float>(),sizeof m.t);
            std::memcpy(m.exp,out[4].GetTensorData<float>(),sizeof m.exp);
            m.scale=*out[5].GetTensorData<float>();
            std::memcpy(m.kp,out[6].GetTensorData<float>(),sizeof m.kp);
        }
        if(!found->found) return nullptr;
        if(wantFeature && found->feature.empty()) {
            if(rgb.empty()) cropTensor(image,found->crop,rgb);
            auto tensor=Ort::Value::CreateTensor<float>(memory,rgb.data(),rgb.size(),dims,4);
            const char* name="output";
            auto out=appearance.Run(Ort::RunOptions{nullptr},&in,&tensor,1,&name,1);
            const float* data=out[0].GetTensorData<float>();
            found->feature.assign(data,data+32*16*64*64);
        }
        return found;
    }
    static void keypoints(const Motion& m,float pitch,float yaw,float roll,const float exp[21][3],
                          float scale,float tx,float ty,float out[63]) {
        constexpr float rad=.01745329252f;
        float cp=std::cos(pitch*rad),sp=std::sin(pitch*rad),cy=std::cos(yaw*rad),sy=std::sin(yaw*rad);
        float cr=std::cos(roll*rad),sr=std::sin(roll*rad);
        // Rz * Ry * Rx
        float R[3][3]={{cr*cy,cr*sy*sp-sr*cp,cr*sy*cp+sr*sp},
                       {sr*cy,sr*sy*sp+cr*cp,sr*sy*cp-cr*sp},
                       {-sy,cy*sp,cy*cp}};
        for(int i=0;i<21;++i) for(int j=0;j<3;++j) {
            float v=R[j][0]*m.kp[i][0]+R[j][1]*m.kp[i][1]+R[j][2]*m.kp[i][2]+exp[i][j];
            out[i*3+j]=scale*v+(j==0?tx:j==1?ty:0);
        }
    }
    // Keypoint offsets per control follow ComfyUI-AdvancedLivePortrait (MIT); scales are ZT's.
    static void applySliders(const Settings& s,float e[21][3],float& pitch) {
        float smile=s.smile*.013f, aaa=s.aaa*1.2f, eee=s.eee*.2f, woo=s.woo*.2f;
        float browL=s.browL*.22f,browR=s.browR*.22f,furrow=s.furrow*.15f;
        auto lid=[](float v){return v<0?-v*.36f:-v*.2f;};   // positive units close the eye
        float eyeL=lid(s.eyeL),eyeR=lid(s.eyeR);
        float pxL=s.pupilLX*.25f,pyL=s.pupilLY*.1f,pxR=s.pupilRX*.25f,pyR=s.pupilRY*.1f;
        e[20][1]+=smile*-.01f; e[14][1]+=smile*-.02f; e[17][1]+=smile*.0065f; e[17][2]+=smile*.003f;
        e[13][1]+=smile*-.00275f; e[16][1]+=smile*-.00275f; e[3][1]+=smile*-.0035f; e[7][1]+=smile*-.0035f;
        e[19][1]+=aaa*.001f; e[19][2]+=aaa*.0001f; e[17][1]+=aaa*-.0001f; pitch-=aaa*.05f;
        e[20][2]+=eee*-.001f; e[20][1]+=eee*-.001f; e[14][1]+=eee*-.001f;
        e[14][1]+=woo*.001f; e[3][1]+=woo*-.0005f; e[7][1]+=woo*-.0005f; e[17][2]+=woo*-.0005f;
        e[11][0]+=pxL*(pxL>0?.0007f:.001f); e[15][0]+=pxR*(pxR>0?.001f:.0007f);
        e[11][1]+=pyL*-.001f; e[15][1]+=pyR*-.001f; eyeL-=pyL*.2f; eyeR-=pyR*.2f;
        // Opening lifts the brow with the lid; closing leaves it mostly alone so a blink is not a scowl.
        float liftL=eyeL>0?.25f:1,liftR=eyeR>0?.25f:1;
        e[11][1]+=eyeL*.0003f; e[13][1]+=eyeL*-.0003f; e[1][1]+=eyeL*-.00025f*liftL;
        e[15][1]+=eyeR*.0003f; e[16][1]+=eyeR*-.0003f; e[2][1]+=eyeR*.00025f*liftR;
        e[1][1]+=browL*.001f; e[2][1]+=browR*-.001f;
        e[1][0]+=furrow*.001f; e[2][0]+=furrow*-.001f; e[1][1]+=furrow*-.0003f; e[2][1]+=furrow*.0003f;
        e[17][1]+=s.upperLip*.0003f;
        e[20][1]+=s.lowerLip*.0003f;
    }
    std::vector<float> generate(const Analysis& subject,const float* driving,const float* source) {
        const int64_t volume[]={1,32,16,64,64}, points[]={1,21,3};
        Ort::Value inputs[]={
            Ort::Value::CreateTensor<float>(memory,const_cast<float*>(subject.feature.data()),subject.feature.size(),volume,5),
            Ort::Value::CreateTensor<float>(memory,const_cast<float*>(driving),63,points,3),
            Ort::Value::CreateTensor<float>(memory,const_cast<float*>(source),63,points,3)};
        const char* names[]={"feature_3d","kp_driving","kp_source"};
        const char* name="out";
        auto out=generator.Run(Ort::RunOptions{nullptr},names,inputs,3,&name,1);
        const float* data=out[0].GetTensorData<float>();
        return std::vector<float>(data,data+3*512*512);
    }
    // Where the edit changed the picture (1) versus where it left it alone (0), at 512 x 512.
    static std::vector<float> changeMask(const std::vector<float>& edited,const std::vector<float>& identity) {
        constexpr int n=512, plane=n*n, radius=7;
        std::vector<float> diff(plane),temp(plane);
        for(int i=0;i<plane;++i) {
            float d=0;
            for(int c=0;c<3;++c) d=std::max(d,std::abs(edited[c*plane+i]-identity[c*plane+i]));
            diff[i]=d;
        }
        auto blur=[&](const std::vector<float>& in,std::vector<float>& out,int stride,int other) {
            for(int line=0;line<n;++line) {
                const float* p=in.data()+line*other; float* q=out.data()+line*other;
                float sum=0;
                for(int i=-radius;i<=radius;++i) sum+=p[std::clamp(i,0,n-1)*stride];
                for(int i=0;i<n;++i) {
                    q[i*stride]=sum/(2*radius+1);
                    sum+=p[std::min(i+radius+1,n-1)*stride]-p[std::max(i-radius,0)*stride];
                }
            }
        };
        blur(diff,temp,1,n); blur(temp,diff,n,1);
        blur(diff,temp,1,n); blur(temp,diff,n,1);
        for(float& v:diff) {float s=std::clamp((v-.012f)/.04f,0.f,1.f); v=s*s*(3-2*s);}
        return diff;
    }
    // 512 -> 2048 super-resolution, box-filtered to 1024.
    bool upscale(const std::vector<float>& rgb,std::vector<float>& out) {
        try {
            if(!upscaler) upscaler=tracker.open(L"zt_upscale_x4.onnx");
            std::vector<float> in(rgb);
            for(float& v:in) v=std::clamp(v,0.f,1.f);
            const int64_t dims[]={1,3,512,512};
            auto tensor=Ort::Value::CreateTensor<float>(memory,in.data(),in.size(),dims,4);
            const char* inName="input"; const char* outName="output";
            auto result=upscaler.Run(Ort::RunOptions{nullptr},&inName,&tensor,1,&outName,1);
            const float* big=result[0].GetTensorData<float>();
            constexpr int n=1024, wide=2048;
            out.resize(size_t(3)*n*n);
            for(int c=0;c<3;++c) for(int y=0;y<n;++y) {
                const float* r0=big+size_t(c)*wide*wide+size_t(2*y)*wide; const float* r1=r0+wide;
                float* q=out.data()+size_t(c)*n*n+size_t(y)*n;
                // Keep a quarter of the plain enlargement so skin texture is not polished away.
                const float* low=in.data()+size_t(c)*512*512+size_t(y/2)*512;
                for(int x=0;x<n;++x) q[x]=(r0[2*x]+r0[2*x+1]+r1[2*x]+r1[2*x+1])*.1875f+low[x/2]*.25f;
            }
            return true;
        } catch(const Ort::Exception&) {return false;}
    }
    static void paste(const Img& src,Img& dst,const Affine& A,const float* rgb,int n,const float* change,const Settings& s) {
        const size_t plane=size_t(n)*n;
        float det=A.a*A.e-A.b*A.d;
        if(std::abs(det)<1e-9f) return;
        float ia=A.e/det,ib=-A.b/det,id=-A.d/det,ie=A.a/det;
        float lox=1e9f,loy=1e9f,hix=-1e9f,hiy=-1e9f;
        for(auto corner:{A.map(0,0),A.map(511,0),A.map(0,511),A.map(511,511)}) {
            lox=std::min(lox,corner.x);loy=std::min(loy,corner.y);hix=std::max(hix,corner.x);hiy=std::max(hiy,corner.y);
        }
        int x0=std::max(0,int(std::floor(lox))),y0=std::max(0,int(std::floor(loy)));
        int x1=std::min(dst.w-1,int(std::ceil(hix))),y1=std::min(dst.h-1,int(std::ceil(hiy)));
        if(s.view==1) x0=std::max(x0,dst.w/2);
        const float width=.04f+.36f*s.feather, k=n/512.f;
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
            float px=x-A.c,py=y-A.f,u=ia*px+ib*py,v=id*px+ie*py;
            if(u<0 || v<0 || u>511 || v>511) continue;
            float edge=std::max(std::abs(u/255.5f-1),std::abs(v/255.5f-1));
            PF_Pixel* out=dst.px(x,y);
            if(s.view==2 && edge>.985f) {out->red=255;out->green=214;out->blue=10;continue;}
            float mask=std::clamp((.92f-edge)/width,0.f,1.f);
            mask=mask*mask*(3-2*mask)*s.mix;
            if(change && s.detailLock>0) {
                int ui=std::min(int(u),510),vi=std::min(int(v),510);
                float fu=u-ui,fv=v-vi;
                const float* p=change+vi*512+ui;
                float c=(p[0]*(1-fu)+p[1]*fu)*(1-fv)+(p[512]*(1-fu)+p[513]*fu)*fv;
                mask*=1-s.detailLock*(1-c);
            }
            if(mask<=0) continue;
            float un=std::clamp((u+.5f)*k-.5f,0.f,float(n-1)),vn=std::clamp((v+.5f)*k-.5f,0.f,float(n-1));
            int ui=std::min(int(un),n-2),vi=std::min(int(vn),n-2);
            float fu=un-ui,fv=vn-vi;
            const PF_Pixel* in=src.px(x,y);
            const unsigned char source[3]={in->red,in->green,in->blue};
            unsigned char result[3];
            for(int c=0;c<3;++c) {
                const float* p=rgb+c*plane+size_t(vi)*n+ui;
                float value=(p[0]*(1-fu)+p[1]*fu)*(1-fv)+(p[n]*(1-fu)+p[n+1]*fu)*fv;
                value=std::clamp(value,0.f,1.f)*255;
                result[c]=static_cast<unsigned char>(source[c]+(value-source[c])*mask+.5f);
            }
            out->red=result[0];out->green=result[1];out->blue=result[2];
        }
        if(s.view==1) for(int y=0;y<dst.h;++y) {PF_Pixel* p=dst.px(dst.w/2,y);p->red=p->green=p->blue=255;}
    }
public:
    Engine() {
        appearance=tracker.open(L"appearance_feature_extractor.onnx");
        extractor=tracker.open(L"motion_extractor.onnx");
        stitcher=tracker.open(L"stitching.onnx");
        generator=tracker.open(L"warping_spade_zt.onnx");
    }
    // Face motion of a performer frame. False when no face is found.
    bool motion(const Img& image,Motion& out) {
        auto found=analyze(image,2.3f,false);
        if(found) out=found->motion;
        return found!=nullptr;
    }
    // dst must already hold a copy of src. now/base: performer motion at this frame and at rest.
    // Returns false when no face was found in the subject.
    int status=0;   // how the subject's face was found on the last animate(): see Analysis::found
    bool animate(const Img& src,Img& dst,const Motion* now,const Motion* base,const Settings& s) {
        auto subject=analyze(src,s.padding,true,&s);
        status=subject?subject->found:0;
        if(!subject) return false;
        const Motion& m=subject->motion;
        float exp[21][3];
        std::memcpy(exp,m.exp,sizeof exp);
        float pitch=m.pitch,yaw=m.yaw,roll=m.roll,scale=m.scale,tx=m.t[0],ty=m.t[1];
        bool changed=s.edits();
        if(now && base) {
            const Motion& d=*now; const Motion& d0=*base;
            for(int i=0;i<21;++i) {
                bool lip=i==6||i==12||i==14||i==17||i==19||i==20;
                bool eye=i==11||i==13||i==15||i==16||i==18;
                float weight=(lip?s.mouthWeight:eye?s.eyesWeight:s.faceWeight)*s.intensity;
                for(int j=0;j<3;++j) exp[i][j]+=(d.exp[i][j]-d0.exp[i][j])*weight;
            }
            pitch+=(d.pitch-d0.pitch)*s.headWeight;
            yaw+=(d.yaw-d0.yaw)*s.headWeight;
            roll+=(d.roll-d0.roll)*s.headWeight;
            if(s.carry) {
                scale*=std::pow(d.scale/std::max(1e-4f,d0.scale),s.headWeight);
                tx+=(d.t[0]-d0.t[0])*s.headWeight;
                ty+=(d.t[1]-d0.t[1])*s.headWeight;
            }
            changed=true;
        }
        if(!changed || s.mix<=0) {
            if(s.view==2) {std::vector<float> blank(3*512*512,0.f); Settings outline=s; outline.mix=0; paste(src,dst,subject->crop,blank.data(),512,nullptr,outline);}
            return true;
        }
        applySliders(s,exp,pitch);
        pitch-=s.pitch; yaw-=s.yaw; roll+=s.roll;
        scale*=1+s.size*.003f;
        float kp[126];
        keypoints(m,m.pitch,m.yaw,m.roll,m.exp,m.scale,m.t[0],m.t[1],kp);
        keypoints(m,pitch,yaw,roll,exp,scale,tx,ty,kp+63);
        {
            const int64_t dims[]={1,126};
            auto tensor=Ort::Value::CreateTensor<float>(memory,kp,126,dims,2);
            const char* in="input"; const char* name="output";
            auto out=stitcher.Run(Ort::RunOptions{nullptr},&in,&tensor,1,&name,1);
            const float* delta=out[0].GetTensorData<float>();
            for(int i=0;i<63;++i) kp[63+i]+=delta[i];
            // Whole-head offsets go in after stitching, which would otherwise cancel them.
            float dx=delta[63]+s.shiftX*.0005f, dy=delta[64]-s.neck*.0004f-s.shiftY*.0005f;
            for(int i=0;i<21;++i){kp[63+i*3]+=dx;kp[63+i*3+1]+=dy;}
        }
        const bool debugTime=GetEnvironmentVariableW(L"ZT_FACE_DEBUG",nullptr,0)!=0; const auto t0=std::chrono::steady_clock::now();
        auto lap=[&](const char* what) {if(debugTime) std::fprintf(stderr,"%s %.0f ms\n",what,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count());};
        std::vector<float> edited=generate(*subject,kp+63,kp),change,sharp; lap("generate");
        if(s.detailLock>0) {
            if(subject->identity.empty()) subject->identity=generate(*subject,kp,kp);
            change=changeMask(edited,subject->identity);
        }
        float pixelsPerTexel=std::hypot(subject->crop.a,subject->crop.d);
        bool wantSharp=s.sharp==2 || (s.sharp==0 && pixelsPerTexel>1.15f);
        lap("mask");
        if(wantSharp && upscale(edited,sharp)) {lap("upscale"); paste(src,dst,subject->crop,sharp.data(),1024,change.empty()?nullptr:change.data(),s);}
        else paste(src,dst,subject->crop,edited.data(),512,change.empty()?nullptr:change.data(),s);
        lap("paste");
        return true;
    }
};
}
