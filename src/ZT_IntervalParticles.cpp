#include "ZTFX_IntervalParticles.h"
#include "interval_particles/scene.h"
#include "interval_particles/art_render.h"
#include "ZTFX_License.h"
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include "interval_particles/gallery.h"
#endif
namespace ip=ztinterval;
namespace interval_effect {
enum {INPUT,PRESET,TIME_GROUP,SPACING,COUNT,WIDTH,LIFE,PRE_ROLL,SEED,TIME_END,MOTION,CENTER,SPREAD,SPEED,GRAVITY,DRAG,CURL,MOTION_END,LOOK,SIZE,STREAK,GLOW,EXPOSURE,TINT,SOLO,LOOK_END,BACKEND,GALLERY,
      FIELD_GROUP,RHYTHM,BPM,DEPTH,YAW,FOCUS,APERTURE,EDGEFADE,GOLDEN,FIELD_END,
      MAP_GROUP,EMITTER_MODE,SOURCE_MASK,FLOW_MAP,FLOW_SPEED,TARGET_MASK,MORPH,MAP_END,DESIGN_GROUP,MOVE_STYLE,SPRITE_STYLE,SPRITE_LAYER,ART_SIZE,HEADING,ANGLE,SPIN,ORIENT,PALETTE_MODE,INK_A,INK_B,OPACITY,BLEND,DESIGN_END,PARAMS};
static PF_Err controls(PF_InData* in_data,PF_OutData* out_data){
    PF_ParamDef def;
#define IP_NUM(label,lo,hi,sl,sh,v,id) AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX(label,lo,hi,sl,sh,v,PF_Precision_TENTHS,0,0,id)
#define IP_GROUP(label,id) AEFX_CLR_STRUCT(def);PF_ADD_TOPICX(label,0,id)
#define IP_END(id) AEFX_CLR_STRUCT(def);PF_END_TOPIC(id)
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Preset",iplib::count,1,iplib::menu(),PRESET);
    IP_GROUP("Burst timing",TIME_GROUP);
    AEFX_CLR_STRUCT(def);PF_ADD_SLIDER("Frames between bursts",1,600,1,60,6,SPACING);
    AEFX_CLR_STRUCT(def);PF_ADD_SLIDER("Particles per burst",1,24576,1,6000,900,COUNT);
    IP_NUM("Birth window (%)",0,100,0,100,76,WIDTH);
    IP_NUM("Lifetime (seconds)",.05,6,.1,5,1.65,LIFE);
    AEFX_CLR_STRUCT(def);PF_ADD_CHECKBOXX("Pre-roll",1,0,PRE_ROLL);
    AEFX_CLR_STRUCT(def);PF_ADD_SLIDER("Seed",0,65535,0,1000,41,SEED);
    IP_END(TIME_END);IP_GROUP("Emitter and forces",MOTION);
    AEFX_CLR_STRUCT(def);PF_ADD_POINT("Emitter position",50,50,0,CENTER);
    IP_NUM("Emitter spread (%)",0,400,0,200,100,SPREAD);
    IP_NUM("Launch speed (%)",0,400,0,220,100,SPEED);
    IP_NUM("Additional gravity",-1000,1000,-400,400,0,GRAVITY);
    IP_NUM("Drag (%)",0,400,0,220,100,DRAG);
    IP_NUM("Curl (%)",0,400,0,200,100,CURL);
    IP_END(MOTION_END);IP_GROUP("Particle finish",LOOK);
    IP_NUM("Size (%)",1,500,10,240,100,SIZE);
    IP_NUM("Velocity streak (%)",0,400,0,200,100,STREAK);
    IP_NUM("Halo (%)",0,400,0,200,100,GLOW);
    IP_NUM("Exposure (%)",0,800,0,300,125,EXPOSURE);
    AEFX_CLR_STRUCT(def);PF_ADD_COLOR("Tint",255,255,255,TINT);
    AEFX_CLR_STRUCT(def);PF_ADD_CHECKBOXX("Particles only",0,0,SOLO);
    IP_END(LOOK_END);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Renderer",3,1,"Automatic (GPU preferred)|CPU|GPU required",BACKEND);
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
    AEFX_CLR_STRUCT(def);def.flags=PF_ParamFlag_CANNOT_TIME_VARY;
    def.ui_flags=PF_PUI_CONTROL|PF_PUI_DONT_ERASE_CONTROL;
    def.ui_width=interval_gallery::width;def.ui_height=interval_gallery::height;
    PF_ADD_COLOR("Visual presets",0,0,0,GALLERY);
#else
    AEFX_CLR_STRUCT(def);def.ui_flags=PF_PUI_INVISIBLE;PF_ADD_COLOR("Visual presets",0,0,0,GALLERY);
#endif
    IP_GROUP("Emission and depth",FIELD_GROUP);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Burst pattern",6,1,"Fixed|Humanized|Accelerating groups|Decelerating groups|Triplet bursts|Tempo (BPM)",RHYTHM);
    IP_NUM("Tempo (BPM)",10,400,40,220,120,BPM);
    IP_NUM("Volume depth (%)",0,200,0,140,0,DEPTH);
    IP_NUM("Orbit yaw (degrees)",-180,180,-90,90,0,YAW);
    IP_NUM("Focus depth",-1500,1500,-600,600,0,FOCUS);
    IP_NUM("Aperture",0,12,0,8,0,APERTURE);
    IP_NUM("Cinder edge feather (%)",0,100,0,100,0,EDGEFADE);
    AEFX_CLR_STRUCT(def);PF_ADD_CHECKBOXX("Golden-angle shells",0,0,GOLDEN);
    IP_END(FIELD_END);
    IP_GROUP("Layer inputs",MAP_GROUP);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Emit from",2,1,"Preset origin|Layer alpha",EMITTER_MODE);
    AEFX_CLR_STRUCT(def);PF_ADD_LAYER("Emitter alpha layer",PF_LayerDefault_NONE,SOURCE_MASK);
    AEFX_CLR_STRUCT(def);PF_ADD_LAYER("Flow map (RG)",PF_LayerDefault_NONE,FLOW_MAP);
    IP_NUM("Map speed (px/sec)",-2000,2000,-600,600,0,FLOW_SPEED);
    AEFX_CLR_STRUCT(def);PF_ADD_LAYER("Morph target alpha",PF_LayerDefault_NONE,TARGET_MASK);
    IP_NUM("Morph (%)",0,100,0,100,0,MORPH);
    IP_END(MAP_END);
    IP_GROUP("Particle designer",DESIGN_GROUP);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Motion path",int(iplib::Motion::Swarm)+1,1,iplib::motionMenu,MOVE_STYLE);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Particle shape",int(iplib::Stamp::Artwork)+1,1,iplib::stampMenu,SPRITE_STYLE);
    AEFX_CLR_STRUCT(def);PF_ADD_LAYER("Particle artwork",PF_LayerDefault_NONE,SPRITE_LAYER);
    IP_NUM("Stamp size (%)",1,800,10,350,100,ART_SIZE);
    IP_NUM("Direction offset (deg)",-360,360,-180,180,0,HEADING);
    IP_NUM("Stamp rotation (deg)",-1080,1080,-180,180,0,ANGLE);
    IP_NUM("Spin (deg/sec)",-2000,2000,-360,360,0,SPIN);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Orientation",3,1,"Preset|Upright|Face velocity",ORIENT);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Palette",2,1,"Preset or artwork colors|Custom gradient",PALETTE_MODE);
    AEFX_CLR_STRUCT(def);PF_ADD_COLOR("Color A",41,115,255,INK_A);
    AEFX_CLR_STRUCT(def);PF_ADD_COLOR("Color B",253,178,63,INK_B);
    IP_NUM("Stamp opacity (%)",0,100,0,100,100,OPACITY);
    AEFX_CLR_STRUCT(def);PF_ADD_POPUP("Stamp blend",3,1,"Preset|Normal|Additive",BLEND);
    IP_END(DESIGN_END);
    out_data->num_params=PARAMS;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
    if(in_data->inter.register_ui){PF_CustomUIInfo ui{};ui.events=PF_CustomEFlag_EFFECT;return PF_REGISTER_UI(in_data,&ui);}
#endif
    return PF_Err_NONE;
}
static PF_Err render(PF_InData* in_data,PF_OutData* out_data,PF_ParamDef* params[],PF_LayerDef* output){
    ztfx::Img src,dst;src.init(&params[INPUT]->u.ld);dst.init(output);
    if(dst.w<=0||dst.h<=0)return PF_Err_NONE;
    auto number=[&](int i){return float(params[i]->u.fs_d.value);};
    ip::Config p{};p.width=dst.w;p.height=dst.h;p.preset=params[PRESET]->u.pd.value;
    auto base=ip::look(p.preset);
    using iplib::Stamp;
    const auto* recipe=iplib::recipe(p.preset);
    const auto motion=iplib::Motion(params[MOVE_STYLE]->u.pd.value-1);
    p.motion=unsigned(motion==iplib::Motion::Original && recipe?recipe->motion:motion);
    auto shape=Stamp(params[SPRITE_STYLE]->u.pd.value-1);
    if(shape==Stamp::Original && recipe)shape=recipe->stamp;
    if(shape==Stamp::Original && (p.motion || params[PALETTE_MODE]->u.pd.value==2))shape=Stamp::Ember;
    constexpr float deg=.01745329252f;
    p.heading=((recipe?recipe->direction:0)+number(HEADING))*deg;
    p.style=ip::noise01(p.preset,19);
    p.stampSize=(recipe?recipe->radius:32)*number(ART_SIZE)*.01f;
    if(recipe){base.spread=recipe->spread;base.gravity=0;base.curl=1;}
    const float fps=in_data->time_step?float(in_data->time_scale)/std::abs(in_data->time_step):24.f;
    p.seed=params[SEED]->u.sd.value;p.preRoll=params[PRE_ROLL]->u.bd.value!=0;
    p.interval=std::max(1, int(params[SPACING]->u.sd.value))/std::max(1.f,fps);
    p.rhythm=params[RHYTHM]->u.pd.value;
    if(p.rhythm==6)p.interval=60.f/std::max(10.f,number(BPM));
    p.volumeDepth=number(DEPTH)*.01f;p.yaw=number(YAW)*.01745329252f;
    p.focus=number(FOCUS);p.aperture=number(APERTURE);p.edgeFade=number(EDGEFADE)*.01f;
    p.golden=params[GOLDEN]->u.bd.value!=0;
    p.window=number(WIDTH)*.01f;p.life=std::max(.05f,number(LIFE));
    p.originX=float(FIX_2_FLOAT(params[CENTER]->u.td.x_value));p.originY=float(FIX_2_FLOAT(params[CENTER]->u.td.y_value));
    p.scaleY=dst.h/1080.f;p.scaleX=p.scaleY*ztfx::dsx(in_data)/std::max(.001f,ztfx::dsy(in_data));
    p.spread=base.spread*number(SPREAD)*.01f;p.speed=number(SPEED)*.01f;p.gravity=base.gravity+number(GRAVITY);
    p.drag=base.drag*number(DRAG)*.01f;p.curl=base.curl*number(CURL)*.01f;
    p.size=number(SIZE)*.01f;p.streak=base.streak*number(STREAK)*.01f;p.glow=number(GLOW)*.01f;
    if(recipe)p.speed*=recipe->speed;
    const unsigned births=std::max(1,int(std::round(params[COUNT]->u.sd.value*(recipe?recipe->births/900.f:1.f))));
    ip::schedule(p,double(in_data->current_time)/std::max(1u,(unsigned)in_data->time_scale),births,shape==Stamp::Original?98304u:8192u);
    const auto backend=params[BACKEND]->u.pd.value;
    std::vector<ip::SceneCell> scene;
    auto loadLayer=[&](int index,int channel,unsigned flag){
        struct Lease {
            PF_InData* in;ztfx::DepthLease layer;
            ~Lease(){ztfx::releaseDepthLayer(in,layer);}
        } lease{in_data,{}};
        if(params[index]->u.ld.data || in_data->inter.checkout_param)
            ztfx::acquireDepthLayer(in_data,params,index,lease.layer);
        if(!lease.layer.layer && channel!=1)return;
        if(scene.empty())scene.resize(4096);
        if(ip::readGrid(lease.layer.layer,scene,channel))p.sceneFlags|=flag;
        else if(channel==1)p.sceneFlags|=8u;
    };
    if(params[EMITTER_MODE]->u.pd.value==2)loadLayer(SOURCE_MASK,1,1);
    p.flow=number(FLOW_SPEED);if(p.flow!=0)loadLayer(FLOW_MAP,0,2);
    p.morph=number(MORPH)*.01f;if(p.morph>0)loadLayer(TARGET_MASK,2,4);
    if(shape!=Stamp::Original){
        ipart::Texture artwork;
        if(shape==Stamp::Artwork){
            struct ArtworkLease {PF_InData* in;ztfx::DepthLease data{};~ArtworkLease(){ztfx::releaseDepthLayer(in,data);}} layer{in_data};
            if(params[SPRITE_LAYER]->u.ld.data || in_data->inter.checkout_param)
                ztfx::acquireDepthLayer(in_data,params,SPRITE_LAYER,layer.data);
            artwork=ipart::fromLayer(layer.data.layer);
        }
        const bool custom=params[PALETTE_MODE]->u.pd.value==2;
        auto rgb=[&](int i){const auto c=params[i]->u.cd.value;return unsigned(c.red)<<16|unsigned(c.green)<<8|c.blue;};
        const bool directional=shape==Stamp::Needle || shape==Stamp::Drop || shape==Stamp::Shard || shape==Stamp::Flame;
        const int orient=params[ORIENT]->u.pd.value, blend=params[BLEND]->u.pd.value;
        const bool align=orient==3 || (orient==1 && directional);
        const bool emissive=shape==Stamp::Orb || shape==Stamp::Needle || shape==Stamp::Flame || shape==Stamp::Ember ||
            shape==Stamp::Rune || shape==Stamp::Star || shape==Stamp::Zap || shape==Stamp::Ripple;
        float angle=number(ANGLE)*deg;
        if(align && (shape==Stamp::Drop || shape==Stamp::Shard || shape==Stamp::Flame))angle-=1.57079633f;
        ipart::Design design{shape==Stamp::Artwork?artwork:ipart::builtin(shape),
            custom?rgb(INK_A):(recipe?recipe->dark:0x64a9ffu),custom?rgb(INK_B):(recipe?recipe->light:0xf4e2ffu),
            p.stampSize,angle,number(SPIN)*deg,number(OPACITY)*.01f,align,shape==Stamp::Artwork && !custom,
            blend==3 || (blend==1 && emissive)};
        if(ipart::render(p,scene,design,backend,src,dst,number(EXPOSURE)*.01f,params[TINT]->u.cd.value,params[SOLO]->u.bd.value!=0))return PF_Err_NONE;
        PF_SPRINTF(out_data->return_msg,"Particle artwork GPU rendering failed. Select Automatic or CPU.");
        out_data->out_flags|=PF_OutFlag_DISPLAY_ERROR_MESSAGE;return PF_Err_BAD_CALLBACK_PARAM;
    }
    std::vector<ip::Light> light;
    if(backend==2 || !ip::renderGPU(p,light,scene)){
        if(backend==3){PF_SPRINTF(out_data->return_msg,"ZT Interval Particles requires a working Direct3D 11 GPU in this mode. Select Automatic or CPU.");out_data->out_flags|=PF_OutFlag_DISPLAY_ERROR_MESSAGE;return PF_Err_BAD_CALLBACK_PARAM;}
        ip::renderCPU(p,light,scene);
    }
    const auto tint=params[TINT]->u.cd.value;
    ip::composite(src,dst,light,number(EXPOSURE)*.01f,{tint.red/255.f,tint.green/255.f,tint.blue/255.f},params[SOLO]->u.bd.value!=0,p.glow);
    return PF_Err_NONE;
}
extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data,PF_ParamDef* params[],PF_LayerDef* output,void* extra){
    ZTFX_LICENSE_GATE();
    try{switch(cmd){
        case PF_Cmd_ABOUT:PF_SPRINTF(out_data->return_msg,"ZT Interval Particles\rTimed particle bursts with Direct3D 11 simulation and splatting.");break;
        case PF_Cmd_GLOBAL_SETUP:
            out_data->my_version=PF_VERSION(1,0,0,PF_Stage_DEVELOP,3);out_data->out_flags=PF_OutFlag_NON_PARAM_VARY;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
            out_data->out_flags|=PF_OutFlag_CUSTOM_UI;
#endif
            out_data->out_flags2=PF_OutFlag2_SUPPORTS_THREADED_RENDERING;break;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
        case PF_Cmd_GLOBAL_SETDOWN:ipart::gpu().reset();ip::proceduralPipeline().reset();break;
        case PF_Cmd_EVENT:{
            auto* ev=static_cast<PF_EventExtra*>(extra);
            if(ev && (ev->e_type==PF_Event_DRAW || ev->e_type==PF_Event_DO_CLICK) &&
               params && params[PRESET] && (!ev->contextH ||
                    (*ev->contextH && (*ev->contextH)->w_type==PF_Window_EFFECT)))
                interval_gallery::event(in_data,params[PRESET],ev,GALLERY);
            break;
        }
#endif
        case PF_Cmd_PARAMS_SETUP:return controls(in_data,out_data);
        case PF_Cmd_RENDER:return render(in_data,out_data,params,output);
        default:break;
    }}catch(const std::bad_alloc&){return PF_Err_OUT_OF_MEMORY;}catch(...){return PF_Err_INTERNAL_STRUCT_DAMAGED;}
    return PF_Err_NONE;
}
} // namespace interval_effect

