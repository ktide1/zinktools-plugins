#pragma once
// Entry-point plumbing shared by the ZT AI plug-ins. Include after ZTFX_Common.h.
#include "runtime.h"

namespace ztai {
inline std::mutex& lock() {static std::mutex m; return m;}
inline std::unique_ptr<Runtime>& runtimeSlot() {static std::unique_ptr<Runtime> r; return r;}
// Call with lock() held.
inline Runtime& runtime() {auto& r=runtimeSlot(); if(!r) r=std::make_unique<Runtime>(); return *r;}

inline float number(PF_ParamDef* params[],int id) {return float(params[id]->u.fs_d.value);}
inline int choice(PF_ParamDef* params[],int id) {return int(params[id]->u.pd.value);}
inline bool ticked(PF_ParamDef* params[],int id) {return params[id]->u.bd.value!=0;}
inline double seconds(const PF_InData* in) {return in->time_scale?double(in->current_time)/double(in->time_scale):0.0;}
// 0 at the first frame of the layer, 1 at the last.
inline float progress(const PF_InData* in) {
    double span=double(in->total_time)-double(in->time_step);
    return span>0?float(std::clamp(double(in->current_time)/span,0.0,1.0)):0.f;
}
inline void copy(const Img& src,const Img& dst) {
    for(int y=0;y<std::min(src.h,dst.h);++y) std::memcpy(dst.row(y),src.row(y),size_t(std::min(src.w,dst.w))*sizeof(PF_Pixel));
}

struct Plugin {
    const char* title; const char* about; int build; A_long flags;
    PF_Err (*setup)(PF_InData*,PF_OutData*);
    void (*render)(PF_InData*,PF_ParamDef*[],const Img& src,const Img& dst);
    void (*release)();
    PF_Err (*frameSetup)(PF_InData*,PF_OutData*,PF_ParamDef*[]);
    A_long flags2=0;
};
inline PF_Err dispatch(const Plugin& plugin,PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data,PF_ParamDef* params[],PF_LayerDef* output) {
    try {
        switch(cmd) {
        case PF_Cmd_ABOUT: PF_SPRINTF(out_data->return_msg,"%s\r%s",plugin.title,plugin.about); break;
        case PF_Cmd_GLOBAL_SETUP:
            out_data->my_version=PF_VERSION(1,0,0,PF_Stage_DEVELOP,plugin.build);
            out_data->out_flags=plugin.flags;
            out_data->out_flags2=plugin.flags2;
            break;
        case PF_Cmd_PARAMS_SETUP: return plugin.setup(in_data,out_data);
        case PF_Cmd_FRAME_SETUP: if(plugin.frameSetup) return plugin.frameSetup(in_data,out_data,params); break;
        case PF_Cmd_RENDER: {
            Img src,dst; src.init(&params[0]->u.ld); dst.init(output);
            if(!src.base || !dst.base || src.w<1 || src.h<1 || dst.w<1 || dst.h<1) break;
            std::lock_guard<std::mutex> guard(lock());
            plugin.render(in_data,params,src,dst);
            break;
        }
        case PF_Cmd_GLOBAL_SETDOWN: {
            std::lock_guard<std::mutex> guard(lock());
            if(plugin.release) plugin.release();
            runtimeSlot().reset();
            break;
        }
        default: break;
        }
    } catch(const std::bad_alloc&) {return PF_Err_OUT_OF_MEMORY;}
      catch(const std::exception& e) {
        PF_SPRINTF(out_data->return_msg,"%s: %.180s",plugin.title,e.what());
        out_data->out_flags|=PF_OutFlag_DISPLAY_ERROR_MESSAGE;
        return PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return PF_Err_NONE;
}
}
#define ZT_AI_ENTRY(plugin) \
    extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data, \
                                              PF_ParamDef* params[],PF_LayerDef* output,void*) { \
        ZTFX_LICENSE_GATE(); \
        return ztai::dispatch(plugin,cmd,in_data,out_data,params,output); \
    }
