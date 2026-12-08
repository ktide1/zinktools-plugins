#pragma once
// Shared runtime for the ZT AI plug-ins: loads the bundled ONNX Runtime (DirectML build) from
// ZTAIAssets beside the .aex, opens models on the GPU with a CPU fallback, and converts between
// After Effects 8-bit ARGB frames and network tensors.
// Environment: ZT_AI_CPU=1 forces the CPU, ZT_AI_DEBUG=1 prints which device each model uses.
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#include <ppl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <list>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace ztai {
using ztfx::Img;

inline std::filesystem::path assets() {
    HMODULE module{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&assets),&module))
        throw std::runtime_error("Cannot locate the effect module.");
    std::wstring path(32768,L'\0');
    auto size=GetModuleFileNameW(module,path.data(),DWORD(path.size()));
    if(!size || size>=path.size()) throw std::runtime_error("Cannot resolve the ZTAIAssets folder.");
    path.resize(size);
    const auto here=std::filesystem::path(path).parent_path();
    // Effects installed one folder up from the ZT AI family (ZT Rain Impact) borrow its models.
    std::error_code ec;
    if(!std::filesystem::exists(here/L"ZTAIAssets",ec) && std::filesystem::exists(here/L"ZT AI"/L"ZTAIAssets",ec))
        return here/L"ZT AI"/L"ZTAIAssets";
    return here/L"ZTAIAssets";
}
inline bool flag(const wchar_t* name) {return GetEnvironmentVariableW(name,nullptr,0)!=0;}

class Runtime {
    Ort::Env env{nullptr};
    HMODULE lib=nullptr;
public:
    Runtime() {
        const auto dir=assets();
        // Our own copy, by full path, so another plug-in's ONNX Runtime version cannot be picked up instead.
        lib=LoadLibraryExW((dir/L"zt_ai_runtime.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!lib) throw std::runtime_error("ZTAIAssets is missing. Run \"Get Models.bat\" from the download, then copy the ZT AI folder again.");
        auto getApi=reinterpret_cast<decltype(&OrtGetApiBase)>(GetProcAddress(lib,"OrtGetApiBase"));
        const OrtApi* api=getApi?getApi()->GetApi(ORT_API_VERSION):nullptr;
        if(!api) throw std::runtime_error("ZTAIAssets holds an incompatible runtime.");
        Ort::InitApi(api);
        env=Ort::Env(ORT_LOGGING_LEVEL_ERROR,"ZT AI");
        env.DisableTelemetryEvents();
    }
    // useGpu=false keeps a model on the CPU (for networks DirectML cannot run).
    Ort::Session open(const wchar_t* file,bool* onGpu=nullptr,bool useGpu=true) {
        const auto path=assets()/file;
        if(!std::filesystem::exists(path)) throw std::runtime_error("A model file is missing from ZTAIAssets. Run \"Get Models.bat\" from this effect's download.");
        using Append=OrtStatus*(ORT_API_CALL*)(OrtSessionOptions*,int);
        auto append=reinterpret_cast<Append>(GetProcAddress(lib,"OrtSessionOptionsAppendExecutionProvider_DML"));
        if(onGpu) *onGpu=false;
        if(useGpu && append && !flag(L"ZT_AI_CPU")) {
            try {
                Ort::SessionOptions options;
                options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
                options.DisableMemPattern();
                options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
                if(OrtStatus* status=append(options,0)) Ort::GetApi().ReleaseStatus(status);
                else {
                    Ort::Session session(env,path.c_str(),options);
                    if(onGpu) *onGpu=true;
                    if(flag(L"ZT_AI_DEBUG")) std::fprintf(stderr,"ZT AI: %ls on GPU\n",file);
                    return session;
                }
            } catch(const Ort::Exception& e) {
                if(flag(L"ZT_AI_DEBUG")) std::fprintf(stderr,"ZT AI: GPU refused %ls: %s\n",file,e.what());
            }
        }
        Ort::SessionOptions options;
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        if(flag(L"ZT_AI_DEBUG")) std::fprintf(stderr,"ZT AI: %ls on CPU\n",file);
        return Ort::Session(env,path.c_str(),options);
    }
};

// Planar float image: c channels of h*w, channel after channel.
struct Planes {
    int c=0,h=0,w=0;
    std::vector<float> v;
    Planes()=default;
    Planes(int c_,int h_,int w_,float fill=0):c(c_),h(h_),w(w_),v(size_t(c_)*h_*w_,fill) {}
    float* plane(int i) {return v.data()+size_t(i)*h*w;}
    const float* plane(int i) const {return v.data()+size_t(i)*h*w;}
};

// One model: single image tensor in, single tensor out.
// The session lives on the heap: an Ort object must never be destroyed (not even an empty one, at
// DLL unload) before Runtime has initialised the API, which only happens on the first render.
class Model {
    std::unique_ptr<Ort::Session> session;
    std::string in,out;
public:
    bool gpu=false;
    explicit operator bool() const {return bool(session);}
    void load(Runtime& runtime,const wchar_t* file) {
        session=std::make_unique<Ort::Session>(runtime.open(file,&gpu));
        Ort::AllocatorWithDefaultOptions allocator;
        in=session->GetInputNameAllocated(0,allocator).get();
        out=session->GetOutputNameAllocated(0,allocator).get();
    }
    Planes run(const Planes& input) {
        auto memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        const int64_t dims[]={1,input.c,input.h,input.w};
        auto tensor=Ort::Value::CreateTensor<float>(memory,const_cast<float*>(input.v.data()),input.v.size(),dims,4);
        const char* inName=in.c_str(); const char* outName=out.c_str();
        auto result=session->Run(Ort::RunOptions{nullptr},&inName,&tensor,1,&outName,1);
        auto shape=result[0].GetTensorTypeAndShapeInfo().GetShape();
        if(shape.size()<2 || shape.size()>4) throw std::runtime_error("Unexpected model output.");
        while(shape.size()<4) shape.insert(shape.begin(),1);          // HxW, NxHxW -> 1xCxHxW
        const int channels=static_cast<int>(shape[1]), rows=static_cast<int>(shape[2]), columns=static_cast<int>(shape[3]);
        Planes output(channels,rows,columns);
        std::memcpy(output.v.data(),result[0].GetTensorData<float>(),output.v.size()*sizeof(float));
        return output;
    }
};

// Frame fingerprint, so a frame that was already analysed is not analysed again.
inline uint64_t fingerprint(const Img& image,uint64_t seed=0) {
    uint64_t h=0x9E3779B97F4A7C15ull^seed^(uint64_t(image.w)<<32)^uint64_t(image.h);
    for(int y=0;y<image.h;++y) {
        const uint32_t* row=reinterpret_cast<const uint32_t*>(image.row(y));
        uint64_t r=0xCBF29CE484222325ull+y;
        for(int x=0;x<image.w;++x) {r^=row[x]; r*=0x100000001B3ull;}
        h^=r+0x9E3779B97F4A7C15ull+(h<<6)+(h>>2);
    }
    return h;
}

template<class T> class Cache {
    std::list<std::pair<uint64_t,std::shared_ptr<T>>> items;
    size_t capacity;
public:
    explicit Cache(size_t n):capacity(n) {}
    std::shared_ptr<T> find(uint64_t key) {
        for(auto it=items.begin();it!=items.end();++it) if(it->first==key) {
            items.splice(items.begin(),items,it);
            return items.front().second;
        }
        return nullptr;
    }
    std::shared_ptr<T> put(uint64_t key,T&& value) {
        items.emplace_front(key,std::make_shared<T>(std::move(value)));
        while(items.size()>capacity) items.pop_back();
        return items.front().second;
    }
    void clear() {items.clear();}
};

// RGB of the frame resized to w x h as 0..1 floats (area average when shrinking, bilinear when growing),
// then (value-mean)/sd per channel.
inline Planes toPlanes(const Img& image,int w,int h,const float mean[3]=nullptr,const float sd[3]=nullptr) {
    Planes out(3,h,w);
    const double sx=double(image.w)/w, sy=double(image.h)/h;
    const size_t plane=size_t(w)*h;
    concurrency::parallel_for(0,h,[&](int y) {
        float* r=out.v.data()+size_t(y)*w; float* g=r+plane; float* b=g+plane;
        if(sx<=1.0 && sy<=1.0) {
            float fy=float(std::clamp((y+.5)*sy-.5,0.0,double(image.h-1)));
            int y0=int(fy),y1=std::min(y0+1,image.h-1); float ty=fy-y0;
            const PF_Pixel* a=image.row(y0); const PF_Pixel* c=image.row(y1);
            for(int x=0;x<w;++x) {
                float fx=float(std::clamp((x+.5)*sx-.5,0.0,double(image.w-1)));
                int x0=int(fx),x1=std::min(x0+1,image.w-1); float tx=fx-x0;
                auto mix=[&](int p00,int p10,int p01,int p11){return ((p00*(1-tx)+p10*tx)*(1-ty)+(p01*(1-tx)+p11*tx)*ty)/255.f;};
                r[x]=mix(a[x0].red,a[x1].red,c[x0].red,c[x1].red);
                g[x]=mix(a[x0].green,a[x1].green,c[x0].green,c[x1].green);
                b[x]=mix(a[x0].blue,a[x1].blue,c[x0].blue,c[x1].blue);
            }
        } else {
            int ya=std::clamp(int(y*sy),0,image.h-1), yb=std::clamp(int(std::ceil((y+1)*sy)),ya+1,image.h);
            for(int x=0;x<w;++x) {
                int xa=std::clamp(int(x*sx),0,image.w-1), xb=std::clamp(int(std::ceil((x+1)*sx)),xa+1,image.w);
                uint32_t sr=0,sg=0,sb=0;
                for(int yy=ya;yy<yb;++yy) {
                    const PF_Pixel* p=image.row(yy);
                    for(int xx=xa;xx<xb;++xx) {sr+=p[xx].red; sg+=p[xx].green; sb+=p[xx].blue;}
                }
                float k=1.f/(255.f*float((yb-ya)*(xb-xa)));
                r[x]=sr*k; g[x]=sg*k; b[x]=sb*k;
            }
        }
        if(mean && sd) for(int x=0;x<w;++x) {
            r[x]=(r[x]-mean[0])/sd[0]; g[x]=(g[x]-mean[1])/sd[1]; b[x]=(b[x]-mean[2])/sd[2];
        }
    });
    return out;
}

// Bilinear lookup in a single-channel map with u,v in map pixels (pixel centres at +0.5).
inline float sample(const float* map,int w,int h,float u,float v) {
    u=std::clamp(u-.5f,0.f,float(w-1)); v=std::clamp(v-.5f,0.f,float(h-1));
    int x0=int(u),y0=int(v),x1=std::min(x0+1,w-1),y1=std::min(y0+1,h-1);
    float tx=u-x0,ty=v-y0;
    const float* a=map+size_t(y0)*w; const float* b=map+size_t(y1)*w;
    return (a[x0]*(1-tx)+a[x1]*tx)*(1-ty)+(b[x0]*(1-tx)+b[x1]*tx)*ty;
}

// Box blur of a single-channel map, radius in pixels, repeated `passes` times (3 is close to Gaussian).
inline void blur(std::vector<float>& map,int w,int h,int radius,int passes=2) {
    if(radius<1 || w<2 || h<2) return;
    std::vector<float> other(map.size());
    for(int pass=0;pass<passes;++pass) {
        concurrency::parallel_for(0,h,[&](int y) {
            const float* s=map.data()+size_t(y)*w; float* d=other.data()+size_t(y)*w;
            double sum=0; int count=0;
            for(int x=0;x<=std::min(radius,w-1);++x) {sum+=s[x];++count;}
            for(int x=0;x<w;++x) {
                d[x]=float(sum/count);
                int add=x+radius+1, drop=x-radius;
                if(add<w) {sum+=s[add];++count;}
                if(drop>=0) {sum-=s[drop];--count;}
            }
        });
        concurrency::parallel_for(0,w,[&](int x) {
            double sum=0; int count=0;
            for(int y=0;y<=std::min(radius,h-1);++y) {sum+=other[size_t(y)*w+x];++count;}
            for(int y=0;y<h;++y) {
                map[size_t(y)*w+x]=float(sum/count);
                int add=y+radius+1, drop=y-radius;
                if(add<h) {sum+=other[size_t(add)*w+x];++count;}
                if(drop>=0) {sum-=other[size_t(drop)*w+x];--count;}
            }
        });
    }
}

// Grow (radius>0) or shrink (radius<0) the bright areas of a map.
inline void spread(std::vector<float>& map,int w,int h,int radius) {
    if(!radius) return;
    const bool grow=radius>0; radius=std::abs(radius);
    std::vector<float> other(map.size());
    auto pick=[grow](float a,float b){return grow?std::max(a,b):std::min(a,b);};
    concurrency::parallel_for(0,h,[&](int y) {
        const float* s=map.data()+size_t(y)*w; float* d=other.data()+size_t(y)*w;
        for(int x=0;x<w;++x) {
            float v=s[x];
            for(int k=std::max(0,x-radius);k<=std::min(w-1,x+radius);++k) v=pick(v,s[k]);
            d[x]=v;
        }
    });
    concurrency::parallel_for(0,w,[&](int x) {
        for(int y=0;y<h;++y) {
            float v=other[size_t(y)*w+x];
            for(int k=std::max(0,y-radius);k<=std::min(h-1,y+radius);++k) v=pick(v,other[size_t(k)*w+x]);
            map[size_t(y)*w+x]=v;
        }
    });
}

inline float smooth(float a,float b,float x) {
    if(b<=a) return x>=b?1.f:0.f;
    float t=std::clamp((x-a)/(b-a),0.f,1.f); return t*t*(3-2*t);
}
inline A_u_char byte(float v) {return A_u_char(std::clamp(v,0.f,255.f)+.5f);}

// Parameter-panel helpers shared by the plug-ins.
struct Panel {
    PF_InData* in_data; PF_Err err=PF_Err_NONE; PF_ParamDef def{};
    explicit Panel(PF_InData* in):in_data(in) {}
    void begin(PF_ParamType type,const char* name,int id) {
        AEFX_CLR_STRUCT(def); def.param_type=type; def.uu.id=id;
        std::strncpy(def.PF_DEF_NAME,name,sizeof(def.PF_DEF_NAME)-1);
    }
    void add() {if(!err) err=PF_ADD_PARAM(in_data,-1,&def);}
    void slider(const char* name,double lo,double hi,double value,int id,PF_Precision precision=PF_Precision_TENTHS) {
        begin(PF_Param_FLOAT_SLIDER,name,id);
        def.u.fs_d.valid_min=def.u.fs_d.slider_min=PF_FpShort(lo);
        def.u.fs_d.valid_max=def.u.fs_d.slider_max=PF_FpShort(hi);
        def.u.fs_d.value=value; def.u.fs_d.dephault=PF_FpShort(value); def.u.fs_d.precision=precision;
        add();
    }
    void box(const char* name,bool value,int id) {
        begin(PF_Param_CHECKBOX,name,id);
        def.u.bd.value=def.u.bd.dephault=PF_Boolean(value); def.u.bd.u.nameptr="";
        add();
    }
    void menu(const char* name,int choices,const char* items,int value,int id) {
        begin(PF_Param_POPUP,name,id);
        def.u.pd.num_choices=A_short(choices); def.u.pd.value=def.u.pd.dephault=A_short(value); def.u.pd.u.namesptr=items;
        add();
    }
    void color(const char* name,int r,int g,int b,int id) {
        begin(PF_Param_COLOR,name,id);
        def.u.cd.value.alpha=255; def.u.cd.value.red=A_u_char(r); def.u.cd.value.green=A_u_char(g); def.u.cd.value.blue=A_u_char(b);
        def.u.cd.dephault=def.u.cd.value;
        add();
    }
    void topic(const char* name,int id,bool open=false) {
        begin(PF_Param_GROUP_START,name,id); if(!open) def.flags=PF_ParamFlag_START_COLLAPSED; add();
    }
    void end(int id) {begin(PF_Param_GROUP_END,"",id); add();}
};
}
