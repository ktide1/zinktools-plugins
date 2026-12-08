#include "ZTFX_ParticleBreakup.h"

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION 0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum { Input, Progress, Mode, Grain, Travel, Direction, Turbulence, Gravity, Drag, Spread, Origin, Seed, Output, Count };

static PF_Err controls(PF_InData* in_data, PF_OutData* out_data) {
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress",0,100,0,100,0,PF_Precision_TENTHS,0,0,Progress);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Release Pattern",3,1,"Wind Sweep|Radial Burst|Patch Erosion",Mode);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Grain Size",1.8,32,1.8,14,3.8,PF_Precision_TENTHS,0,0,Grain);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Travel",0,400,0,250,175,PF_Precision_TENTHS,0,0,Travel);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wind Direction",-360,360,-180,180,138,PF_Precision_TENTHS,0,0,Direction);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Turbulence",0,300,0,150,70,PF_Precision_TENTHS,0,0,Turbulence);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Gravity",-300,300,-100,100,8,PF_Precision_TENTHS,0,0,Gravity);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Air Drag",0,250,0,150,55,PF_Precision_TENTHS,0,0,Drag);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spread",0,250,0,125,45,PF_Precision_TENTHS,0,0,Spread);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Burst Origin",50,50,FALSE,Origin);
    AEFX_CLR_STRUCT(def);
    PF_ADD_SLIDER("Random Seed",0,65535,0,999,17,Seed);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output",4,1,"Composite|Remaining Source|Particles|Release Edge",Output);
    out_data->num_params=Count;
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data,
                                            PF_ParamDef* params[],PF_LayerDef* output,void*) {
    ZTFX_LICENSE_GATE();
    try {
        switch(cmd) {
        case PF_Cmd_ABOUT:
            PF_SPRINTF(out_data->return_msg,"ZT Particle Breakup 1.0\rAnimate Progress to lift source-colored dust off a layer.");
            break;
        case PF_Cmd_GLOBAL_SETUP:
            out_data->my_version=PF_VERSION(MAJOR_VERSION,MINOR_VERSION,BUG_VERSION,STAGE_VERSION,BUILD_VERSION);
            out_data->out_flags=0;
            out_data->out_flags2=PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
            break;
        case PF_Cmd_PARAMS_SETUP: return controls(in_data,out_data);
        case PF_Cmd_RENDER: {
            ztfx::Img src,dst; src.init(&params[Input]->u.ld); dst.init(output);
            if(!src.base || !dst.base || !src.w || !src.h) return PF_Err_BAD_CALLBACK_PARAM;
            auto number=[&](int index){return static_cast<float>(params[index]->u.fs_d.value);};
            ztfx::breakup::Params p;
            p.progress=number(Progress)*.01f; p.mode=params[Mode]->u.pd.value;
            p.grain=number(Grain); p.travel=number(Travel)*.01f; p.direction=number(Direction);
            p.turbulence=number(Turbulence)*.01f; p.gravity=number(Gravity)*.01f;
            p.drag=number(Drag)*.01f; p.spread=number(Spread)*.01f;
            // AE supplies point parameters in the current render resolution.
            p.originX=params[Origin]->u.td.x_value/(65536.f*src.w);
            p.originY=params[Origin]->u.td.y_value/(65536.f*src.h);
            p.seed=params[Seed]->u.sd.value; p.view=params[Output]->u.pd.value;
            ztfx::breakup::render(src,dst,p);
            break;
        }
        }
    } catch(const std::bad_alloc&) {return PF_Err_OUT_OF_MEMORY;}
      catch(...) {return PF_Err_INTERNAL_STRUCT_DAMAGED;}
    return PF_Err_NONE;
}
