#pragma once
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <vector>

namespace drawingdesk {
inline float sat(float v){return std::clamp(v,0.f,1.f);}
struct V { double x,y; V operator+(V b)const{return {x+b.x,y+b.y};}
    V operator-(V b)const{return {x-b.x,y-b.y};} V operator*(double s)const{return {x*s,y*s};} };
inline double dot(V a,V b){return a.x*b.x+a.y*b.y;}
inline double length(V a){return std::hypot(a.x,a.y);}
struct RGBA {float r=0,g=0,b=0,a=0;
    RGBA operator*(float s)const{return {r*s,g*s,b*s,a*s};}
    RGBA operator+(RGBA p)const{return {r+p.r,g+p.g,b+p.b,a+p.a};}
};
inline RGBA mix(RGBA a,RGBA b,float t){return a*(1-t)+b*t;}
inline RGBA straight(RGBA c){return c.a>1.e-6f?RGBA{c.r/c.a,c.g/c.a,c.b/c.a,1}:RGBA{};}
inline float luma(RGBA c){return .2126f*c.r+.7152f*c.g+.0722f*c.b;}
inline RGBA gray(float v){return {v,v,v,1};}

class World {
    PF_LayerDef* world;
    template<class T> T* row(int y)const{return reinterpret_cast<T*>(reinterpret_cast<char*>(world->data)+ptrdiff_t(y)*world->rowbytes);}
public:
    int w,h;bool deep;
    explicit World(PF_LayerDef* v=nullptr):world(v),w(v&&v->data?v->width:0),h(v&&v->data?v->height:0),deep(v&&PF_WORLD_IS_DEEP(v)){}
    bool sameSize(const World& v)const{return w==v.w&&h==v.h&&w>0&&h>0;}
    RGBA read(int x,int y)const{
        if(x<0||y<0||x>=w||y>=h)return {};
        if(deep){auto p=row<PF_Pixel16>(y)[x];return RGBA{float(p.red),float(p.green),float(p.blue),float(p.alpha)}*(1.f/32768);}
        auto p=row<PF_Pixel>(y)[x];return RGBA{float(p.red),float(p.green),float(p.blue),float(p.alpha)}*(1.f/255);
    }
    RGBA sample(double x,double y)const{
        if(!(x>-1 && x<w && y>-1 && y<h))return {};
        int l=int(std::floor(x)),t=int(std::floor(y));float fx=float(x-l),fy=float(y-t);
        return mix(mix(read(l,t),read(l+1,t),fx),mix(read(l,t+1),read(l+1,t+1),fx),fy);
    }
    void write(int x,int y,RGBA p)const{
        if(deep){auto q=[](float z){return A_u_short(sat(z)*32768+.5f);};row<PF_Pixel16>(y)[x]={q(p.a),q(p.r),q(p.g),q(p.b)};}
        else {auto q=[](float z){return A_u_char(sat(z)*255+.5f);};row<PF_Pixel>(y)[x]={q(p.a),q(p.r),q(p.g),q(p.b)};}
    }
};
struct Context {
    PF_InData* in;PF_ParamDef** p;World src,dst;
    int choice(int id)const{return p[id]->u.pd.value;}
    int integer(int id)const{return p[id]->u.sd.value;}
    float number(int id)const{return float(p[id]->u.fs_d.value);}
    V point(int id)const{return {FIX_2_FLOAT(p[id]->u.td.x_value),FIX_2_FLOAT(p[id]->u.td.y_value)};}
    RGBA colour(int id)const{auto c=p[id]->u.cd.value;return {c.red/255.f,c.green/255.f,c.blue/255.f,1};}
    double dsx()const{return double(in->downsample_x.num)/std::max<A_u_long>(1,in->downsample_x.den);}
    double dsy()const{return double(in->downsample_y.num)/std::max<A_u_long>(1,in->downsample_y.den);}
    A_long step()const{return std::max<A_long>(1,std::abs(in->time_step));}
    int frame()const{return std::max<A_long>(0,in->current_time/step());}
    int last()const{return in->total_time>0?(in->total_time-1)/step():std::numeric_limits<A_long>::max()/step();}
    template<class F> PF_Err pixels(F shade)const{
        for(int y=0;y<dst.h;++y){
            if(!(y%32) && in->inter.abort){auto err=in->inter.abort(in->effect_ref);if(err)return err;}
            for(int x=0;x<dst.w;++x)dst.write(x,y,shade(x,y));
        }
        return PF_Err_NONE;
    }
    PF_Err copy()const{return pixels([&](int x,int y){return src.read(x,y);});}
};
class Lease {
    PF_InData* in_data; PF_ParamDef def{};bool acquired=false;
public:
    World view;PF_Err error=PF_Err_NONE;
    Lease(const Context& c,int id,int frame):in_data(c.in){
        A_long ticks=std::clamp(frame,0,c.last())*c.step();
        if(id==0 && ticks==in_data->current_time){view=c.src;return;}
        if(id!=0 && c.p[id]->u.ld.data){view=World(&c.p[id]->u.ld);return;}
        error=PF_CHECKOUT_PARAM(in_data,id,id==0?ticks:in_data->current_time,c.step(),in_data->time_scale,&def);
        if(!error){acquired=true;view=World(&def.u.ld);}
    }
    Lease(const Lease&)=delete;
    ~Lease(){if(acquired)PF_CHECKIN_PARAM(in_data,&def);}
};
}
#define DD_FLOAT(label,id,lo,hi,start) do{AEFX_CLR_STRUCT(def);PF_ADD_FLOAT_SLIDERX(label,lo,hi,lo,hi,start,PF_Precision_TENTHS,0,0,id);}while(0)
#define DD_INT(label,id,lo,hi,start) do{AEFX_CLR_STRUCT(def);PF_ADD_SLIDER(label,lo,hi,lo,hi,start,id);}while(0)
#define DD_POP(label,id,n,start,items) do{AEFX_CLR_STRUCT(def);PF_ADD_POPUP(label,n,start,items,id);}while(0)
#define DD_PT(label,id,x,y) do{AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,x,y,FALSE,id);}while(0)
#define DD_COL(label,id,r,g,b) do{AEFX_CLR_STRUCT(def);PF_ADD_COLOR(label,r,g,b,id);}while(0)
#define DD_LAYER(label,id) do{AEFX_CLR_STRUCT(def);PF_ADD_LAYER(label,PF_LayerDefault_NONE,id);}while(0)
// Studio panels connect these analysis passes. Keep them available in the timeline and via scripting.
#define DD_GENERATED_LAYER(label,id) do{AEFX_CLR_STRUCT(def);def.ui_flags=PF_PUI_NO_ECW_UI;PF_ADD_LAYER(label,PF_LayerDefault_NONE,id);}while(0)
#define DD_SETUP static PF_Err setup(PF_InData* in_data,PF_OutData* out_data)
#define DD_RENDER static PF_Err render(const drawingdesk::Context& c)
#define DD_PLUGIN(ns,title,flags) \
    DD_PLUGIN_VERSIONED(ns,title,flags,0,0,3)
#define DD_PLUGIN_VERSIONED(ns,title,flags,flags2,minor,build) \
extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data,PF_ParamDef* params[],PF_LayerDef* output,void*){ \
    ZTFX_LICENSE_GATE();try{switch(cmd){ \
    case PF_Cmd_ABOUT:PF_SPRINTF(out_data->return_msg,"%s v1.%d",title,minor);break; \
    case PF_Cmd_GLOBAL_SETUP:out_data->my_version=PF_VERSION(1,minor,0,PF_Stage_DEVELOP,build);out_data->out_flags=PF_OutFlag_DEEP_COLOR_AWARE|(flags);out_data->out_flags2=PF_OutFlag2_SUPPORTS_THREADED_RENDERING|(flags2);break; \
    case PF_Cmd_PARAMS_SETUP:return ns::setup(in_data,out_data); \
    case PF_Cmd_RENDER:if(output&&output->data)return ns::render({in_data,params,drawingdesk::World(&params[0]->u.ld),drawingdesk::World(output)});break; \
    default:break;}return PF_Err_NONE;}catch(const std::bad_alloc&){return PF_Err_OUT_OF_MEMORY;}catch(...){return PF_Err_INTERNAL_STRUCT_DAMAGED;} }
