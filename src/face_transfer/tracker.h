#pragma once
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#include <array>
#include <filesystem>
#include <memory>
#include <vector>

#include "gridsample3d.h"

namespace ztfx::transfer {
struct Point {
    float x, y;
    Point operator+(Point b) const { return {x+b.x,y+b.y}; }
    Point operator-(Point b) const { return {x-b.x,y-b.y}; }
    Point operator*(float k) const { return {x*k,y*k}; }
};
using Face = std::array<Point,66>;
struct Crop {float left, top, width, height;};
inline std::filesystem::path assets() {
    HMODULE module{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&assets), &module))
        throw std::runtime_error("Cannot locate the effect module.");
    std::wstring path(32768, L'\0');
    auto size=GetModuleFileNameW(module,path.data(),DWORD(path.size()));
    if (!size || size>=path.size()) throw std::runtime_error("Cannot resolve model folder.");
    path.resize(size);
    return std::filesystem::path(path).parent_path() / L"FaceTransferAssets";
}
class Tracker {
    Ort::Env env{nullptr};
    HMODULE runtime=nullptr;
    GridSample3DOp gridOp;
    Ort::CustomOpDomain gridDomain{nullptr};
    Ort::Session detector{nullptr}, landmark{nullptr};
    std::vector<PF_Pixel> referencePixels;
    int referenceWidth=0,referenceHeight=0;
    Face cachedReference{};
    static std::vector<Ort::Value> infer(Ort::Session& session,const Img& image,Crop area,
                                         const char* const* outputs,size_t count) {
        constexpr int side=224, plane=side*side;
        std::vector<float> rgb(3*plane);
        constexpr float mean[]={.485f,.456f,.406f}, sd[]={.229f,.224f,.225f};
        // Area-averaged so a large layer does not alias; anything outside the layer reads as mid grey.
        const int ss=std::clamp(int(std::ceil(std::max(area.width,area.height)/side)),1,6);
        const float norm=1.f/(ss*ss);
        for (int y=0;y<side;++y) for(int x=0;x<side;++x) {
            float sum[3]={0,0,0};
            for(int j=0;j<ss;++j) for(int i=0;i<ss;++i) {
                float fx=area.left+(x+(i+.5f)/ss)*area.width/side-.5f, fy=area.top+(y+(j+.5f)/ss)*area.height/side-.5f;
                if(fx<-.5f || fy<-.5f || fx>image.w-.5f || fy>image.h-.5f) {for(int c=0;c<3;++c) sum[c]+=mean[c]*255; continue;}
                float pixel[4]; sampleBilinear(image,fx,fy,pixel);
                // Transparent pixels count as mid grey too, so a cut-out reads the same on any backdrop.
                float alpha=pixel[0]/255.f;
                for(int c=0;c<3;++c) sum[c]+=pixel[c+1]*alpha+mean[c]*255*(1-alpha);
            }
            for(int c=0;c<3;++c) rgb[c*plane+y*side+x]=(sum[c]*norm/255.f-mean[c])/sd[c];
        }
        auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        const int64_t dims[]={1,3,side,side};
        auto tensor=Ort::Value::CreateTensor<float>(mem,rgb.data(),rgb.size(),dims,4);
        const char* input="input";
        return session.Run(Ort::RunOptions{nullptr},&input,&tensor,1,outputs,count);
    }
public:
    bool gpu=false;
    // Large networks run on the GPU through DirectML when available; otherwise on the CPU.
    Ort::Session open(const wchar_t* file,bool preferGpu=true) {
        const auto path=assets()/file;
        using Append=OrtStatus*(ORT_API_CALL*)(OrtSessionOptions*,int);
        auto append=runtime?reinterpret_cast<Append>(GetProcAddress(runtime,"OrtSessionOptionsAppendExecutionProvider_DML")):nullptr;
        if(preferGpu && append && !GetEnvironmentVariableW(L"ZT_FACE_CPU",nullptr,0)) {
            try {
                Ort::SessionOptions options;
                options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
                options.Add(gridDomain);
                options.DisableMemPattern();
                options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
                {wchar_t where[512]; if(GetEnvironmentVariableW(L"ZT_FACE_PROFILE",where,512)) options.EnableProfiling((std::wstring(where)+file).c_str());}
                if(OrtStatus* status=append(options,0)) {
                    if(GetEnvironmentVariableW(L"ZT_FACE_DEBUG",nullptr,0)) std::fprintf(stderr,"DML append: %s\n",Ort::GetApi().GetErrorMessage(status));
                    Ort::GetApi().ReleaseStatus(status);
                }
                else {
                    Ort::Session session(env,path.c_str(),options);
                    gpu=true;
                    if(GetEnvironmentVariableW(L"ZT_FACE_DEBUG",nullptr,0)) std::fprintf(stderr,"GPU session: %ls\n",file);
                    return session;
                }
            } catch(const Ort::Exception& e) {
                if(GetEnvironmentVariableW(L"ZT_FACE_DEBUG",nullptr,0)) std::fprintf(stderr,"GPU session failed for %ls: %s\n",file,e.what());
            }
        }
        Ort::SessionOptions options;
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        options.Add(gridDomain);
        return Ort::Session(env,path.c_str(),options);
    }
    Tracker() {
        const auto dir=assets();
        // Use our bundled CPU runtime even if another AE plug-in has loaded a different version.
        static HMODULE lib=LoadLibraryExW((dir/L"zt_face_runtime.dll").c_str(),nullptr,
                                          LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        runtime=lib;
        if (!lib) throw std::runtime_error("Missing FaceTransferAssets CPU runtime.");
        auto getApi=reinterpret_cast<decltype(&OrtGetApiBase)>(GetProcAddress(lib,"OrtGetApiBase"));
        const OrtApi* api=getApi ? getApi()->GetApi(ORT_API_VERSION) : nullptr;
        if (!api) throw std::runtime_error("Incompatible FaceTransferAssets CPU runtime.");
        Ort::InitApi(api);
        env=Ort::Env(ORT_LOGGING_LEVEL_ERROR,"ZT Face Transfer");
        env.DisableTelemetryEvents();
        gridDomain=Ort::CustomOpDomain("zt.face");
        gridDomain.Add(&gridOp);
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        detector=Ort::Session(env,(dir/L"mnv3_detection_opt.onnx").c_str(),options);
        landmark=Ort::Session(env,(dir/L"lm_model3_opt.onnx").c_str(),options);
    }
    bool findReference(const Img& image,Face& face) {
        const size_t count=size_t(image.w)*image.h;
        if(count>2*1024*1024) return find(image,face);
        const size_t stride=size_t(image.w)*sizeof(PF_Pixel);
        bool same=referenceWidth==image.w && referenceHeight==image.h && count>0;
        for(int y=0;same && y<image.h;++y)
            same=std::memcmp(referencePixels.data()+size_t(y)*image.w,image.row(y),stride)==0;
        if(same) { face=cachedReference;return true; }
        if(!find(image,face)) return false;
        referencePixels.resize(count);
        for(int y=0;y<image.h;++y)
            std::memcpy(referencePixels.data()+size_t(y)*image.w,image.row(y),stride);
        cachedReference=face;referenceWidth=image.w;referenceHeight=image.h;
        return true;
    }
    struct Hit {float heat=0,cx=0,cy=0,size=0;};   // layer pixels; size = face width
    Hit scan(const Img& image,Crop window) {
        const char* names[]={"output","maxpool"};
        auto detection=infer(detector,image,window,names,2);
        const float* heat=detection[0].GetTensorData<float>();
        const float* peaks=detection[1].GetTensorData<float>();
        constexpr int cells=56*56;
        int best=-1; float largest=0, weak=0; bool strong=false;
        for (int i=0;i<cells;++i) {
            if(heat[i]!=peaks[i]) continue;
            if(heat[i]>=.6f) {if(!strong || heat[cells+i]>largest) {best=i; largest=heat[cells+i]; strong=true;}}
            else if(!strong && heat[i]>=.3f && heat[i]>weak) {best=i; weak=heat[i]; largest=heat[cells+i];}
        }
        if(best<0) return {};
        return {heat[best],window.left+float(best%56)/56*window.width,window.top+float(best/56)/56*window.height,largest*window.width};
    }
    // Landmarks around a detection. Returns their mean confidence.
    float landmarks(const Img& image,const Hit& hit,Face& face) {
        const char* names[]={"output"};
        Crop area{hit.cx-.6f*hit.size,hit.cy-.625f*hit.size,1.2f*hit.size,1.25f*hit.size};
        if(area.width<8) return 0;
        auto maps=infer(landmark,image,area,names,1);
        const float* m=maps[0].GetTensorData<float>();
        constexpr int grid=28*28;
        float confidence=0;
        for(int i=0;i<66;++i) {
            auto channel=m+i*grid;
            int j=int(std::max_element(channel,channel+grid)-channel);
            auto offset=[](float p){p=std::clamp(p,1e-6f,1.f-1e-6f);return std::log(p/(1-p))/16;};
            face[i]={area.left+area.width*(223.f/224)*(float(j%28)/27+offset(channel[132*grid+j])),
                     area.top+area.height*(223.f/224)*(float(j/28)/27+offset(channel[66*grid+j]))};
            confidence+=channel[j];
        }
        return confidence/66;
    }
    // Looks for the face: the whole layer first, then overlapping windows at three sizes, so a small
    // face in a big precomp and a stylised face the detector is unsure about are both found.
    // 0 = nothing, 1 = face box only (landmarks too uncertain to trust), 2 = landmarks.
    int locate(const Img& image,Face& face,Hit& box) {
        if (!image.base || image.w<16 || image.h<16) return 0;
        const float W=float(image.w),H=float(image.h),longSide=std::max(W,H),shortSide=std::min(W,H);
        std::vector<Hit> hits;
        Hit whole=scan(image,{(W-longSide)/2,(H-longSide)/2,longSide,longSide});
        if(whole.heat>=.6f && landmarks(image,whole,face)>.55f) {box=whole; return 2;}
        if(whole.heat>0) hits.push_back(whole);
        for(float scale:{1.f,.6f,.36f}) {
            const float side=shortSide*scale;
            if(side<96 || (scale==1 && W==H)) continue;
            const int nx=W>side?int(std::ceil((W-side)/(side*.5f)))+1:1, ny=H>side?int(std::ceil((H-side)/(side*.5f)))+1:1;
            if(nx*ny>48) continue;
            for(int j=0;j<ny;++j) for(int i=0;i<nx;++i) {
                Hit hit=scan(image,{nx>1?(W-side)*i/(nx-1):(W-side)/2,ny>1?(H-side)*j/(ny-1):(H-side)/2,side,side});
                if(hit.heat>0) hits.push_back(hit);
            }
        }
        std::sort(hits.begin(),hits.end(),[](const Hit& a,const Hit& b){return a.heat>b.heat;});
        float bestScore=0; Face candidate{};
        for(size_t i=0;i<hits.size() && i<5;++i) {
            float confidence=landmarks(image,hits[i],candidate);
            if(confidence>.5f && hits[i].heat+confidence>bestScore) {bestScore=hits[i].heat+confidence; face=candidate; box=hits[i];}
        }
        if(bestScore>0) return 2;
        if(!hits.empty() && hits[0].heat>=.4f) {box=hits[0]; return 1;}
        return 0;
    }
    bool find(const Img& image, Face& face) {Hit box; return locate(image,face,box)==2;}
};
}

