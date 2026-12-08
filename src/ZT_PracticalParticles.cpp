#include "practical_particles/render.h"
#include "practical_particles/browser/gallery.h"
#include "ZTFX_License.h"
static_assert(ZTFX_LICENSE_UNGATED==1,"Offline rendering requires an ungated build");
namespace pp=ztfx::practical;
#define MAJOR_VERSION 2
#define MINOR_VERSION 4
#define BUG_VERSION 0
#define BUILD_VERSION 8
namespace {
enum Parameter { Input, Look, Position, Density, Speed, Size, Shutter, Light, Seed, Only, Wind, Breakup, Quality, Shimmer, UseCamera, DepthSpread, EmitterZ, Browser, Count };
PF_Err setup(PF_InData* in_data,PF_OutData* out_data){
    PF_ParamDef def{};
    PF_ADD_POPUP("Shot preset",pp::lookCount,1,pp::menu(),Look);
    AEFX_CLR_STRUCT(def);PF_ADD_POINT("Position",50,50,0,Position);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Particle density (%)",0,300,0,200,100,PF_Precision_TENTHS,0,0,Density);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Playback speed (%)",0,400,0,200,100,PF_Precision_TENTHS,0,0,Speed);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Particle size (%)",0,400,0,200,100,PF_Precision_TENTHS,0,0,Size);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Shutter angle",0,360,0,360,180,PF_Precision_TENTHS,0,0,Shutter);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Incident light (%)",0,300,0,200,100,PF_Precision_TENTHS,0,0,Light);
    AEFX_CLR_STRUCT(def);PF_ADD_SLIDER("Random seed",0,65535,0,1000,1,Seed);
    AEFX_CLR_STRUCT(def);PF_ADD_CHECKBOX("Particles only","",FALSE,0,Only);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Crosswind (%)",-100,100,-100,100,0,PF_Precision_TENTHS,0,0,Wind);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Flow breakup (%)",0,200,0,200,100,PF_Precision_TENTHS,0,0,Breakup);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Fluid detail",3,2,"Preview|Standard|Fine",Quality);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Heat shimmer (%)",0,200,0,100,35,PF_Precision_TENTHS,0,0,Shimmer);
    AEFX_CLR_STRUCT(def);PF_ADD_CHECKBOX("Use comp camera","",TRUE,0,UseCamera);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Depth spread (%)",0,400,0,200,100,PF_Precision_TENTHS,0,0,DepthSpread);
    AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX("Emitter Z (comp pixels)",-100000,100000,-3000,3000,0,PF_Precision_TENTHS,0,0,EmitterZ);
    AEFX_CLR_STRUCT(def);PF_ADD_BUTTON("Preset library","Browse presets...",0,PF_ParamFlag_SUPERVISE,Browser);
    out_data->num_params=Count;return PF_Err_NONE;
}
PF_Err drawFrame(PF_InData* in,PF_ParamDef** p,PF_LayerDef* out){
    ztfx::Img src,dst;src.init(&p[Input]->u.ld);dst.init(out);
    pp::Options o;o.look=std::clamp(int(p[Look]->u.pd.value)-1,0,pp::lookCount-1);
    o.seed=p[Seed]->u.sd.value;o.only=p[Only]->u.bd.value!=0;
    o.x=float(FIX_2_FLOAT(p[Position]->u.td.x_value))-dst.w*.5f;
    o.y=float(FIX_2_FLOAT(p[Position]->u.td.y_value))-dst.h*.5f;
    if(in->time_scale){o.t=float(double(in->current_time)/in->time_scale);o.frame=std::abs(float(double(in->time_step)/in->time_scale));}
    o.amount=float(p[Density]->u.fs_d.value*.01);o.speed=float(p[Speed]->u.fs_d.value*.01);
    o.size=float(p[Size]->u.fs_d.value*.01);o.shutter=float(p[Shutter]->u.fs_d.value/360.);
    o.light=float(p[Light]->u.fs_d.value*.01);o.windBias=float(p[Wind]->u.fs_d.value*.01);
    o.breakup=float(p[Breakup]->u.fs_d.value*.01);o.quality=std::clamp(int(p[Quality]->u.pd.value)-1,0,2);
    o.shimmer=float(p[Shimmer]->u.fs_d.value*.01);
    o.camera=ztfx::readCamAE(in,float(dst.w),float(dst.h),float(in->width),p[UseCamera]->u.bd.value!=0);
    o.depthSpread=float(p[DepthSpread]->u.fs_d.value*.01);
    o.emitterZ=float(p[EmitterZ]->u.fs_d.value)*ztfx::dsx(in);
    pp::render(src,dst,o);return PF_Err_NONE;
}
}
extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data,PF_ParamDef* params[],PF_LayerDef* output,void* extra){
    ZTFX_LICENSE_GATE();
    try{
        switch(cmd){
        case PF_Cmd_ABOUT:PF_SPRINTF(out_data->return_msg,"ZT RiSirius 2.4\r216 local shots with active comp camera support.");break;
        case PF_Cmd_GLOBAL_SETUP:out_data->my_version=PF_VERSION(MAJOR_VERSION,MINOR_VERSION,BUG_VERSION,PF_Stage_DEVELOP,BUILD_VERSION);out_data->out_flags=PF_OutFlag_NON_PARAM_VARY;out_data->out_flags2=PF_OutFlag2_SUPPORTS_THREADED_RENDERING|PF_OutFlag2_I_USE_3D_CAMERA;break;
        case PF_Cmd_PARAMS_SETUP:return setup(in_data,out_data);
#ifdef _WIN32
        case PF_Cmd_USER_CHANGED_PARAM:
            if(extra&&params&&params[Look]&&static_cast<PF_UserChangedParamExtra*>(extra)->param_index==Browser){
                int prior=int(params[Look]->u.pd.value)-1;
                int selected=pp::browsePresets(prior);
                if(selected>=0&&selected!=prior){
                    params[Look]->u.pd.value=selected+1;
                    params[Look]->uu.change_flags|=PF_ChangeFlag_CHANGED_VALUE;
                }
            }
            break;
#endif
        case PF_Cmd_RENDER:return drawFrame(in_data,params,output);
        }
        return PF_Err_NONE;
    }catch(const std::bad_alloc&){return PF_Err_OUT_OF_MEMORY;}catch(...){return PF_Err_INTERNAL_STRUCT_DAMAGED;}
}
