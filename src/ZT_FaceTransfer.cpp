#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "face_transfer/portrait.h"
#include "face_transfer/presets.h"
#include "face_transfer/banner.h"
#include <mutex>
#include <string>
// Keep in step with Ver in gen_pipl.ps1: PF_VERSION(1,0,0,DEVELOP,BUILD_VERSION) = 524288 + BUILD_VERSION.
#define BUILD_VERSION 7

namespace {
using namespace ztfx;
using namespace ztfx::transfer;
enum {Input,
      OutputTopic, View, Mix, Sharp, DetailLock, Region, EdgeSoftness, OutputEnd,
      EyesTopic, Lids, LidL, LidR, GazeX, GazeY, CrossEyes, AutoBlink, BlinkRate, BlinkLength, BlinkSeed, EyesEnd,
      BrowsTopic, Brows, BrowL, BrowR, Furrow, BrowsEnd,
      MouthTopic, Smile, Open, Wide, Pucker, UpperLip, LowerLip, MouthEnd,
      HeadTopic, Turn, Nod, Tilt, Neck, ShiftX, ShiftY, HeadSize, HeadEnd,
      PresetTopic, PresetChoice, PresetAmount, PresetSpeed, PresetOffset, PresetPlay, PresetEnd,
      CaptureTopic, Performer, RestFrame, CaptureEyes, CaptureMouth, CaptureFace, CaptureHead, Carry, Intensity, Smoothing, CaptureEnd,
      FinderTopic, FindMode, FacePoint, FaceWidth, Warn, FinderEnd,
      Count};
std::mutex sessionMutex;
std::unique_ptr<Engine> engine;

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    PF_ParamDef def{};
    PF_Err err=PF_Err_NONE;
    auto slider=[&](const char* name,double lo,double hi,double value,PF_Precision precision,int id) {
        if(err) return;
        AEFX_CLR_STRUCT(def);
        def.param_type=PF_Param_FLOAT_SLIDER;
        std::strncpy(def.PF_DEF_NAME,name,sizeof(def.PF_DEF_NAME)-1);
        def.uu.id=id;
        def.u.fs_d.valid_min=PF_FpShort(lo); def.u.fs_d.slider_min=PF_FpShort(lo);
        def.u.fs_d.valid_max=PF_FpShort(hi); def.u.fs_d.slider_max=PF_FpShort(hi);
        def.u.fs_d.value=value; def.u.fs_d.dephault=PF_FpShort(value);
        def.u.fs_d.precision=precision;
        err=PF_ADD_PARAM(in_data,-1,&def);
    };
    auto box=[&](const char* name,int value,int id) {
        if(err) return;
        AEFX_CLR_STRUCT(def);
        def.param_type=PF_Param_CHECKBOX;
        std::strncpy(def.PF_DEF_NAME,name,sizeof(def.PF_DEF_NAME)-1);
        def.uu.id=id;
        def.u.bd.value=def.u.bd.dephault=PF_Boolean(value);
        def.u.bd.u.nameptr="";
        err=PF_ADD_PARAM(in_data,-1,&def);
    };
    auto menu=[&](const char* name,int choices,const char* items,int id) {
        if(err) return;
        AEFX_CLR_STRUCT(def);
        def.param_type=PF_Param_POPUP;
        std::strncpy(def.PF_DEF_NAME,name,sizeof(def.PF_DEF_NAME)-1);
        def.uu.id=id;
        def.u.pd.num_choices=A_short(choices);
        def.u.pd.value=def.u.pd.dephault=1;
        def.u.pd.u.namesptr=items;
        err=PF_ADD_PARAM(in_data,-1,&def);
    };
    auto topic=[&](const char* name,int id,bool open=false) {
        if(err) return;
        AEFX_CLR_STRUCT(def);
        def.param_type=PF_Param_GROUP_START;
        std::strncpy(def.PF_DEF_NAME,name,sizeof(def.PF_DEF_NAME)-1);
        def.uu.id=id;
        if(!open) def.flags=PF_ParamFlag_START_COLLAPSED;
        err=PF_ADD_PARAM(in_data,-1,&def);
    };
    auto end=[&](int id) {
        if(err) return;
        AEFX_CLR_STRUCT(def);
        def.param_type=PF_Param_GROUP_END;
        def.uu.id=id;
        err=PF_ADD_PARAM(in_data,-1,&def);
    };
    auto unit=[&](const char* name,int id){slider(name,-100,100,0,PF_Precision_TENTHS,id);};
    auto percent=[&](const char* name,double value,int id){slider(name,0,100,value,PF_Precision_INTEGER,id);};

    topic("Output",OutputTopic,true);
    menu("View",3,"Result|Split Compare|Face Region",View);
    percent("Mix",100,Mix);
    menu("Sharp Faces",3,"Auto|Off|Always",Sharp);
    percent("Detail Lock",100,DetailLock);
    slider("Face Region %",60,140,100,PF_Precision_INTEGER,Region);
    percent("Edge Softness",50,EdgeSoftness);
    end(OutputEnd);

    topic("Eyes",EyesTopic);
    unit("Lids",Lids); unit("Left Lid",LidL); unit("Right Lid",LidR);
    unit("Gaze X",GazeX); unit("Gaze Y",GazeY); unit("Cross Eyes",CrossEyes);
    box("Auto Blink",0,AutoBlink);
    slider("Blinks per Minute",1,60,15,PF_Precision_INTEGER,BlinkRate);
    slider("Blink Length (s)",.05,1,.22,PF_Precision_HUNDREDTHS,BlinkLength);
    slider("Blink Seed",0,1000,0,PF_Precision_INTEGER,BlinkSeed);
    end(EyesEnd);

    topic("Brows",BrowsTopic);
    unit("Both Brows",Brows); unit("Left Brow",BrowL); unit("Right Brow",BrowR);
    percent("Furrow",0,Furrow);
    end(BrowsEnd);

    topic("Mouth",MouthTopic);
    unit("Smile",Smile); unit("Open",Open); unit("Wide",Wide); unit("Pucker",Pucker);
    unit("Upper Lip",UpperLip); unit("Lower Lip",LowerLip);
    end(MouthEnd);

    topic("Head",HeadTopic);
    slider("Turn (deg)",-45,45,0,PF_Precision_TENTHS,Turn);
    slider("Nod (deg)",-45,45,0,PF_Precision_TENTHS,Nod);
    slider("Tilt (deg)",-45,45,0,PF_Precision_TENTHS,Tilt);
    unit("Neck",Neck); unit("Shift X",ShiftX); unit("Shift Y",ShiftY); unit("Size",HeadSize);
    end(HeadEnd);

    topic("Motion Presets",PresetTopic);
    {
        // The menu string must outlive setup; AE reads it during PF_ADD_PARAM.
        static std::string items;
        int count=0; const Preset* list=presets(count);
        items="None|(-";
        for(int i=0;i<count;++i) {items+="|"; items+=list[i].name;}
        menu("Preset",count+2,items.c_str(),PresetChoice);
    }
    slider("Amount %",0,200,100,PF_Precision_INTEGER,PresetAmount);
    slider("Speed %",10,500,100,PF_Precision_INTEGER,PresetSpeed);
    slider("Start (s)",-600,600,0,PF_Precision_HUNDREDTHS,PresetOffset);
    menu("Play",3,"Loop|Once|Ping Pong",PresetPlay);
    end(PresetEnd);

    topic("Performance Capture",CaptureTopic);
    if(!err) {AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Performer Layer",PF_LayerDefault_NONE,Performer);}
    slider("Rest Frame",0,100000,0,PF_Precision_INTEGER,RestFrame);
    percent("Follow Eyes",100,CaptureEyes); percent("Follow Mouth",100,CaptureMouth); percent("Follow Face",100,CaptureFace);
    percent("Follow Head",0,CaptureHead);
    box("Carry Position and Size",0,Carry);
    slider("Intensity %",0,200,100,PF_Precision_INTEGER,Intensity);
    slider("Smoothing (frames)",0,3,0,PF_Precision_INTEGER,Smoothing);
    end(CaptureEnd);

    topic("Face Finder",FinderTopic);
    menu("Find Face",2,"Automatic|By Hand (Face Point)",FindMode);
    if(!err) {AEFX_CLR_STRUCT(def); PF_ADD_POINT("Face Point",50,40,0,FacePoint);}
    slider("Face Width %",3,100,30,PF_Precision_TENTHS,FaceWidth);
    box("Warn When No Face",1,Warn);
    end(FinderEnd);

    out_data->num_params=Count;
    return err;
}
struct Checkout {
    PF_InData* host;
    PF_ParamDef frame{};
    bool active=false;
    PF_Err get(A_long time) {
        PF_Err err=PF_CHECKOUT_PARAM(host,Performer,time,host->time_step,host->time_scale,&frame);
        active=(err==PF_Err_NONE);
        return err;
    }
    ~Checkout(){if(active) PF_CHECKIN_PARAM(host,&frame);}
};
// Deterministic 0..1 noise for blink timing.
float noise(uint32_t n,uint32_t seed) {
    n=(n+seed*7919u)*2654435761u; n^=n>>15; n*=2246822519u; n^=n>>13;
    return float(n&0xFFFFFF)/float(0x1000000);
}
float autoBlink(double seconds,float perMinute,float length,int seed) {
    double interval=60.0/std::max(1.f,perMinute);
    long long index=(long long)std::floor(seconds/interval);
    float closed=0;
    for(long long k=index-1;k<=index+1;++k) {
        if(k<0) continue;
        double start=(k+.1+.75*noise(uint32_t(k),uint32_t(seed)))*interval;
        closed=std::max(closed,motion::bump(float(seconds-start),0,length));
    }
    return closed;
}
PF_Err render(PF_InData* in,PF_ParamDef* p[],PF_LayerDef* output) {
    Img src,dst;
    src.init(&p[Input]->u.ld); dst.init(output);
    if(!src.base || !dst.base || src.w!=dst.w || src.h!=dst.h) return PF_Err_BAD_CALLBACK_PARAM;
    for(int y=0;y<src.h;++y) std::memcpy(dst.row(y),src.row(y),size_t(src.w)*sizeof(PF_Pixel));
    auto value=[&](int id){return float(p[id]->u.fs_d.value);};
    const double seconds=in->time_scale?double(in->current_time)/double(in->time_scale):0;

    // Motion preset, evaluated at this frame.
    Pose pose;
    float amount=value(PresetAmount)*.01f;
    int choice=int(p[PresetChoice]->u.pd.value)-3, presetCount=0;   // 1 = None, 2 = separator
    const Preset* list=presets(presetCount);
    if(choice>=0 && choice<presetCount && amount>0) {
        const Preset& preset=list[choice];
        double t=(seconds-value(PresetOffset))*value(PresetSpeed)*.01;
        const double length=preset.length;
        switch(p[PresetPlay]->u.pd.value) {
        case 2: t=std::clamp(t,0.0,length); break;
        case 3: {double cycle=std::fmod(t,2*length); if(cycle<0) cycle+=2*length; t=cycle>length?2*length-cycle:cycle; break;}
        default: t=std::fmod(t,length); if(t<0) t+=length; break;
        }
        preset.apply(float(t),pose);
    } else amount=0;
    auto limit=[](float v){return std::clamp(v,-150.f,150.f);};

    Settings s;
    s.view=int(p[View]->u.pd.value)-1;
    s.mix=value(Mix)*.01f;
    s.sharp=int(p[Sharp]->u.pd.value)-1;
    s.detailLock=value(DetailLock)*.01f;
    s.padding=2.3f*value(Region)*.01f;
    s.feather=value(EdgeSoftness)*.01f;

    float blink=p[AutoBlink]->u.bd.value?autoBlink(seconds,value(BlinkRate),value(BlinkLength),int(value(BlinkSeed))):0;
    float lids=value(Lids)+amount*pose.lids;
    s.eyeL=limit(lids+value(LidL)+amount*pose.lidL); s.eyeR=limit(lids+value(LidR)+amount*pose.lidR);
    // A blink closes the lids from wherever they are.
    s.eyeL+=(-100-s.eyeL)*blink; s.eyeR+=(-100-s.eyeR)*blink;
    float gazeX=value(GazeX)+amount*pose.gazeX, gazeY=value(GazeY)+amount*pose.gazeY, cross=value(CrossEyes);
    s.pupilLX=limit(gazeX+cross); s.pupilRX=limit(gazeX-cross);
    s.pupilLY=s.pupilRY=limit(gazeY);
    float brows=value(Brows)+amount*pose.brows;
    s.browL=limit(brows+value(BrowL)+amount*pose.browL); s.browR=limit(brows+value(BrowR)+amount*pose.browR);
    s.furrow=limit(value(Furrow)+amount*pose.furrow);
    s.smile=limit(value(Smile)+amount*pose.smile);
    s.aaa=limit(value(Open)+amount*pose.open);
    s.eee=limit(value(Wide)+amount*pose.wide);
    s.woo=limit(value(Pucker)+amount*pose.pucker);
    s.upperLip=limit(value(UpperLip)+amount*pose.upper);
    s.lowerLip=limit(value(LowerLip)+amount*pose.lower);
    s.yaw=std::clamp(value(Turn)+amount*pose.turn,-60.f,60.f);
    s.pitch=std::clamp(value(Nod)+amount*pose.nod,-60.f,60.f);
    s.roll=std::clamp(value(Tilt)+amount*pose.tilt,-60.f,60.f);
    s.neck=limit(value(Neck)+amount*pose.neck);
    s.shiftX=value(ShiftX); s.shiftY=value(ShiftY); s.size=value(HeadSize);
    s.manual=p[FindMode]->u.pd.value==2;
    s.faceX=float(p[FacePoint]->u.td.x_value)/65536.f; s.faceY=float(p[FacePoint]->u.td.y_value)/65536.f;
    s.faceSize=value(FaceWidth)*.01f*src.w;

    s.eyesWeight=value(CaptureEyes)*.01f; s.mouthWeight=value(CaptureMouth)*.01f;
    s.faceWeight=value(CaptureFace)*.01f; s.headWeight=value(CaptureHead)*.01f;
    s.carry=p[Carry]->u.bd.value!=0;
    s.intensity=value(Intensity)*.01f;
    const A_long step=std::max<A_long>(1,std::abs(in->time_step));
    const int radius=std::clamp(int(value(Smoothing)+.5f),0,3);
    double rawTime=double(p[RestFrame]->u.fs_d.value)*step;
    A_long restTime=A_long(std::min(rawTime,double(std::numeric_limits<A_long>::max())));
    bool weights=(s.eyesWeight>0 || s.mouthWeight>0 || s.faceWeight>0 || s.headWeight>0) && s.intensity>0;
    bool driven=weights && (restTime!=in->current_time || radius>0);
    if(!driven && !s.edits() && s.view!=2) return PF_Err_NONE;

    std::lock_guard<std::mutex> lock(sessionMutex);
    if(!engine) engine=std::make_unique<Engine>();
    Motion now{},rest{};
    if(driven) {
        // Performer motion at this frame, averaged over the smoothing window, and at the rest frame.
        int found=0;
        for(int offset=-radius;offset<=radius;++offset) {
            A_long time=in->current_time+offset*step;
            if(time<0) continue;
            Checkout frame{in};
            if(PF_Err err=frame.get(time)) return err;
            Img image; image.init(&frame.frame.u.ld);
            Motion m{};
            if(!image.base || !engine->motion(image,m)) {if(offset==0){found=0;break;} continue;}
            if(!found) now=m;
            else {
                now.pitch+=m.pitch; now.yaw+=m.yaw; now.roll+=m.roll; now.scale+=m.scale;
                for(int i=0;i<3;++i) now.t[i]+=m.t[i];
                for(int i=0;i<21;++i) for(int j=0;j<3;++j) now.exp[i][j]+=m.exp[i][j];
            }
            ++found;
        }
        if(found>1) {
            float k=1.f/found;
            now.pitch*=k; now.yaw*=k; now.roll*=k; now.scale*=k;
            for(int i=0;i<3;++i) now.t[i]*=k;
            for(int i=0;i<21;++i) for(int j=0;j<3;++j) now.exp[i][j]*=k;
        }
        driven=found>0;
        if(driven) {
            Checkout frame{in};
            if(PF_Err err=frame.get(restTime)) return err;
            Img image; image.init(&frame.frame.u.ld);
            driven=image.base && engine->motion(image,rest);
        }
    }
    if(!driven && !s.edits() && s.view!=2) return PF_Err_NONE;
    const bool done=engine->animate(src,dst,driven?&now:nullptr,driven?&rest:nullptr,s);
    // Say what happened instead of silently passing the layer through.
    if(!done) {
        if(s.view==2 || p[Warn]->u.bd.value)
            banner(dst,"No face found. Face Finder > Find Face: By Hand, then put Face Point on the nose.",0);
    } else if(s.view==2) {
        static const char* found[]={"","Face found (approximate box). If the yellow frame is off, use Face Finder > By Hand.",
                                    "Face found.","Face placed by hand. Move Face Point / Face Width until the yellow frame holds the whole head."};
        banner(dst,found[std::clamp(engine->status,1,3)],engine->status==1?2:1);
    }
    return PF_Err_NONE;
}
}
extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data,
                                          PF_ParamDef* params[],PF_LayerDef* output,void*) {
    ZTFX_LICENSE_GATE();
    try {
        switch(cmd) {
        case PF_Cmd_ABOUT: PF_SPRINTF(out_data->return_msg,"ZT Face Transfer 3\rNeural face animation: expression, gaze and head control, 40 motion presets, auto blink and performance capture."); break;
        case PF_Cmd_GLOBAL_SETUP:
            out_data->my_version=PF_VERSION(1,0,0,PF_Stage_DEVELOP,BUILD_VERSION);
            out_data->out_flags=PF_OutFlag_WIDE_TIME_INPUT|PF_OutFlag_NON_PARAM_VARY;
            out_data->out_flags2=0;
            break;
        case PF_Cmd_PARAMS_SETUP: return setup(in_data,out_data);
        case PF_Cmd_RENDER: return render(in_data,params,output);
        case PF_Cmd_GLOBAL_SETDOWN: {std::lock_guard<std::mutex> lock(sessionMutex);engine.reset();break;}
        default: break;
        }
    } catch(const std::bad_alloc&) {return PF_Err_OUT_OF_MEMORY;}
      catch(const std::exception& e) {
        PF_SPRINTF(out_data->return_msg,"ZT Face Transfer: %.180s",e.what());
        out_data->out_flags|=PF_OutFlag_DISPLAY_ERROR_MESSAGE;
        return PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return PF_Err_NONE;
}
