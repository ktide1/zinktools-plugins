#include "ZTFX_GlassDrift.h"

namespace ztGlassDrift {
using namespace ztfx::glassdrift;
enum { Input, Look, Output, Amount, Anchor, HeroSize, Angle, Tilt, Bank, Count, Size, Seed,
       TimeOffset, Drift, Tumble, Thickness, Refraction, Magnify, Reflection, Rim, Light, Tint, Prism,
       Shutter, Samples, Glints, CameraMode, HeroDepth, ParamsEnd };
DD_SETUP {
    PF_ParamDef def;
    DD_POP("Look",Look,3,1,"Crossing Pane|Deep Field|Needle Splinters");
    DD_POP("Output",Output,4,1,"Composite|Isolated Glass|Coverage Matte|Edge and Specular");
    DD_FLOAT("Amount (%)",Amount,0,100,100);
    DD_PT("Hero Centre",Anchor,50,50);
    DD_FLOAT("Hero Size (% height)",HeroSize,0,180,58);
    DD_FLOAT("Hero Orientation (deg)",Angle,-180,180,34);
    DD_FLOAT("Hero Tilt (deg)",Tilt,-180,180,-18);
    DD_FLOAT("Hero Roll (deg)",Bank,-180,180,-38);
    DD_INT("Field Shards",Count,0,300,38);
    DD_FLOAT("Field Size (% height)",Size,1,70,16);
    DD_INT("Seed",Seed,0,99999,7);
    DD_FLOAT("Time Offset (s)",TimeOffset,-120,120,0);
    DD_FLOAT("Drift (%)",Drift,-400,400,100);
    DD_FLOAT("Tumble (%)",Tumble,-400,400,100);
    DD_FLOAT("Glass Thickness (%)",Thickness,0,50,11);
    DD_FLOAT("Refraction (%)",Refraction,0,300,100);
    DD_FLOAT("Magnification (%)",Magnify,50,250,115);
    DD_FLOAT("Reflection (%)",Reflection,0,100,36);
    DD_FLOAT("Rim Light (%)",Rim,0,200,100);
    DD_FLOAT("Light Angle (deg)",Light,-180,180,-47);
    DD_COL("Glass Colour",Tint,238,246,255);
    DD_FLOAT("Dispersion (%)",Prism,0,100,0);
    DD_FLOAT("Shutter Angle (deg)",Shutter,0,360,0);
    DD_POP("Shutter Samples",Samples,3,2,"3|5|9");
    DD_FLOAT("Corner Glints (%)",Glints,0,200,52);
    DD_POP("Camera",CameraMode,2,1,"Active Comp Camera|Layer Space");
    DD_FLOAT("Hero Depth (AE Z px)",HeroDepth,-30000,30000,0);
    out_data->num_params=ParamsEnd;return PF_Err_NONE;
}
DD_RENDER {
    Params p;
    p.look=c.choice(Look);p.output=c.choice(Output);p.strength=c.number(Amount)*.01f;
    if(p.strength==0&&p.output==1)return c.copy();
    if(!c.src.w||!c.src.h)return c.pixels([](int,int){return RGBA{};});
    p.anchor=c.point(Anchor);
    p.hero=c.number(HeroSize)*.01*(p.look==2?.40:p.look==3?.20:1.);
    p.yaw=c.number(Angle)*pi/180;p.pitch=c.number(Tilt)*pi/180;p.roll=c.number(Bank)*pi/180;
    p.count=c.integer(Count);p.size=c.number(Size)*.01;p.seed=c.integer(Seed);
    p.seconds=double(c.in->current_time)/std::max<A_u_long>(1,c.in->time_scale)+c.number(TimeOffset);
    p.drift=c.number(Drift)*.01;p.tumble=c.number(Tumble)*.01;p.thickness=c.number(Thickness)*.01;
    p.refraction=c.number(Refraction)*.01f;p.magnify=c.number(Magnify)*.01f;
    p.reflection=c.number(Reflection)*.01f;p.rim=c.number(Rim)*.01f;p.light=c.number(Light)*pi/180;
    p.tint=c.colour(Tint);p.prism=c.number(Prism)*.01f;
    p.glints=c.number(Glints)*.01f;
    double duration=c.number(Shutter)/360.*c.step()/std::max<A_u_long>(1,c.in->time_scale);
    int samples=duration>0?(c.choice(Samples)==1?3:c.choice(Samples)==2?5:9):1;
    double middle=p.seconds;
    std::vector<Scene> scenes;
    for(int i=0;i<samples;++i){
        const double offset=duration*((i+.5)/samples-.5);
        p.seconds=middle+offset;
        PF_InData exposure=*c.in;
        exposure.current_time+=static_cast<A_long>(std::lround(offset*c.in->time_scale));
        p.camera=ztfx::readCamAE(&exposure,float(c.dst.w),float(c.dst.h),float(2.85*c.dst.h),c.choice(CameraMode)!=2);
        p.heroDepth=c.number(HeroDepth)*c.dsx();
        scenes.push_back(project(c.dst.w,c.dst.h,p));
    }
    return c.pixels([&](int x,int y){
        RGBA total{};
        for(const auto& scene:scenes)total=total+shade(scene,c.src,p,x,y);
        return total*(1.f/samples);
    });
}
}
#define MAJOR_VERSION 1
#define MINOR_VERSION 1
#define BUG_VERSION 0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3
DD_PLUGIN_VERSIONED(ztGlassDrift,"ZT Glass Drift",PF_OutFlag_NON_PARAM_VARY,PF_OutFlag2_I_USE_3D_CAMERA,MINOR_VERSION,BUILD_VERSION)
