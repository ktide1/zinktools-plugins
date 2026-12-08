#pragma once
// Fills holes in a picture with LaMa (big-lama, Apache-2.0; ONNX export by Carve). The network sees
// 512 x 512, so only the area round the hole is sent: the smaller the hole, the sharper the fill.
// Used by ZT Erase and ZT Extend.
#include "plugin.h"

namespace ztai {
class Filler {
    // LaMa's Fourier layers, as exported, use operations DirectML rejects; zt_fill_gpu.onnx is rewritten to avoid them.
    std::unique_ptr<Ort::Session> session;
    bool gpuSession=false;
    // Resamples one plane (sw x sh, a window x0,y0,cw,ch of it) to dw x dh: area average down, bilinear up.
    static void resample(const float* src,int sw,int sh,int x0,int y0,int cw,int ch,float* dst,int dw,int dh) {
        const double sx=double(cw)/dw, sy=double(ch)/dh;
        concurrency::parallel_for(0,dh,[&](int y) {
            for(int x=0;x<dw;++x) {
                if(sx>1.0 || sy>1.0) {
                    const int xa=x0+std::clamp(int(x*sx),0,cw-1), xb=x0+std::clamp(int(std::ceil((x+1)*sx)),int(x*sx)+1,cw);
                    const int ya=y0+std::clamp(int(y*sy),0,ch-1), yb=y0+std::clamp(int(std::ceil((y+1)*sy)),int(y*sy)+1,ch);
                    double sum=0; for(int yy=ya;yy<yb;++yy) for(int xx=xa;xx<xb;++xx) sum+=src[size_t(yy)*sw+xx];
                    dst[size_t(y)*dw+x]=float(sum/double((yb-ya)*(xb-xa)));
                } else {
                    const float fx=float(std::clamp((x+.5)*sx-.5,0.0,double(cw-1))), fy=float(std::clamp((y+.5)*sy-.5,0.0,double(ch-1)));
                    const int xa=int(fx), ya=int(fy), xb=std::min(xa+1,cw-1), yb=std::min(ya+1,ch-1); const float tx=fx-xa, ty=fy-ya;
                    auto at=[&](int xx,int yy){return src[size_t(y0+yy)*sw+x0+xx];};
                    dst[size_t(y)*dw+x]=(at(xa,ya)*(1-tx)+at(xb,ya)*tx)*(1-ty)+(at(xa,yb)*(1-tx)+at(xb,yb)*tx)*ty;
                }
            }
        });
    }
    // One network pass over the window x0,y0,cw,ch of the picture.
    void pass(Planes& rgb,const std::vector<float>& hole,int x0,int y0,int cw,int ch,float feather) {
        constexpr int side=512; const int w=rgb.w,h=rgb.h;
        std::vector<float> image(size_t(3)*side*side), mask(size_t(side)*side);
        for(int c=0;c<3;++c) resample(rgb.plane(c),w,h,x0,y0,cw,ch,image.data()+size_t(c)*side*side,side,side);
        resample(hole.data(),w,h,x0,y0,cw,ch,mask.data(),side,side);
        bool any=false;
        for(float& m:mask) {m=m>.02f?1.f:0.f; any|=m>0;}
        if(!any) return;
        auto memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        const int64_t dImage[]={1,3,side,side}, dMask[]={1,1,side,side};
        std::array<Ort::Value,2> inputs{Ort::Value::CreateTensor<float>(memory,image.data(),image.size(),dImage,4),
                                        Ort::Value::CreateTensor<float>(memory,mask.data(),mask.size(),dMask,4)};
        const char* names[]={"image","mask"}; const char* outName="output";
        const auto t0=std::chrono::steady_clock::now();
        std::vector<Ort::Value> result;
        try {result=session->Run(Ort::RunOptions{nullptr},names,inputs.data(),2,&outName,1);}
        catch(const Ort::Exception&) {
            if(!gpuSession) throw;
            gpuSession=false;                               // the GPU took the model but cannot run it: CPU from now on
            session=std::make_unique<Ort::Session>(runtime().open(L"zt_fill.onnx",nullptr,false));
            result=session->Run(Ort::RunOptions{nullptr},names,inputs.data(),2,&outName,1);
        }
        if(flag(L"ZT_AI_DEBUG")) std::fprintf(stderr,"ZT AI: fill pass %lld ms\n",(long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-t0).count());
        const float* out=result[0].GetTensorData<float>();
        float top=0; for(size_t i=0;i<size_t(3)*side*side;i+=97) top=std::max(top,out[i]);
        const float gain=top>2.f?1.f/255.f:1.f;            // some exports answer 0..255
        // Soft edge for pasting back, in window pixels.
        std::vector<float> soft(size_t(cw)*ch);
        for(int y=0;y<ch;++y) for(int x=0;x<cw;++x) soft[size_t(y)*cw+x]=hole[size_t(y0+y)*w+x0+x]>.02f?1.f:0.f;
        const int radius=std::max(1,int(std::lround(feather)));
        spread(soft,cw,ch,radius); blur(soft,cw,ch,radius,2);
        std::vector<float> big(size_t(cw)*ch);
        for(int c=0;c<3;++c) {
            resample(out+size_t(c)*side*side,side,side,0,0,side,side,big.data(),cw,ch);
            float* plane=rgb.plane(c);
            concurrency::parallel_for(0,ch,[&](int y) {
                for(int x=0;x<cw;++x) {
                    const float k=std::clamp(soft[size_t(y)*cw+x]*2.f,0.f,1.f);
                    float& p=plane[size_t(y0+y)*w+x0+x];
                    p+=(std::clamp(big[size_t(y)*cw+x]*gain,0.f,1.f)-p)*k;
                }
            });
        }
    }
public:
    void reset() {session.reset(); gpuSession=false;}
    // rgb: the picture, 0..1. hole: same size, above 0 where new picture is wanted. feather: paste edge in pixels.
    void fill(Planes& rgb,const std::vector<float>& hole,float feather=4) {
        const int w=rgb.w,h=rgb.h;
        int x0=w,y0=h,x1=-1,y1=-1;
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) if(hole[size_t(y)*w+x]>.02f) {x0=std::min(x0,x); x1=std::max(x1,x); y0=std::min(y0,y); y1=std::max(y1,y);}
        if(x1<x0) return;
        if(!session) {
            // zt_fill_gpu.onnx is the same network rewritten for a fixed 512 input so DirectML can run it
            // (about 0.1 s a pass instead of 1-2 s). Without it, or on a GPU that refuses it, the CPU copy is used.
            if(std::filesystem::exists(assets()/L"zt_fill_gpu.onnx")) {
                bool gpu=false;
                try {session=std::make_unique<Ort::Session>(runtime().open(L"zt_fill_gpu.onnx",&gpu,true));} catch(const Ort::Exception&) {}
                if(session && !gpu) session.reset();
                gpuSession=bool(session);
            }
            if(!session) session=std::make_unique<Ort::Session>(runtime().open(L"zt_fill.onnx",nullptr,false));
        }
        // Window: the hole plus surroundings to copy from, square where the picture allows it.
        const int bw=x1-x0+1, bh=y1-y0+1, margin=std::max(48,std::max(bw,bh)*3/5);
        int side=std::max(bw,bh)+2*margin;
        int cw=std::min(w,side), ch=std::min(h,side);
        int cx=std::clamp((x0+x1+1)/2-cw/2,0,w-cw), cy=std::clamp((y0+y1+1)/2-ch/2,0,h-ch);
        pass(rgb,hole,cx,cy,cw,ch,feather);
    }
};
}
