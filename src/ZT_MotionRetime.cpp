#include "ZTFX_MotionRetime.h"
#include "zt_ai/plugin.h"
#include <limits>
#include <new>

namespace {
using namespace ztfx::motionretime;
enum { Input, Timing, Speed, SourceFrame, SourceFps, CutGuard, Quality, Held, Count };
PF_Err setup(PF_InData* in_data, PF_OutData* out_data) {
    PF_ParamDef def{};
    PF_ADD_POPUP("Timing",2,1,"Playback Speed|Keyframed Source Frame",Timing);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Playback Speed (%)",0,800,0,200,50,PF_Precision_TENTHS,0,0,Speed);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Source Frame",0,1000000,0,1000,0,PF_Precision_HUNDREDTHS,0,0,SourceFrame);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Source FPS (0 = comp)",0,240,0,120,0,PF_Precision_HUNDREDTHS,0,0,SourceFps);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOX("Protect Scene Cuts","",TRUE,0,CutGuard);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Motion Detail",3,3,"Standard|Fine|AI Model (Best)",Quality);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOX("Skip Held Frames","",TRUE,0,Held);
    out_data->num_params=Count; return PF_Err_NONE;
}
class Frame {
public:
    explicit Frame(PF_InData* host):in(host){}
    PF_Err get(A_long time) {
        auto err=PF_CHECKOUT_PARAM(in,Input,time,in->time_step,in->time_scale,&data);
        checked=err==PF_Err_NONE; return err;
    }
    PF_Err release() {
        if(!checked) return PF_Err_NONE;
        checked=false; return PF_CHECKIN_PARAM(in,&data);
    }
    ~Frame(){release();}
    PF_ParamDef data{};
private:
    PF_InData* in;
    bool checked=false;
};
// Anime holds one drawing for two or three frames. Two frames count as the same drawing when no part of
// the picture changed: a 16x12 grid of cells, each compared on its own, so a small mouth flap still counts.
bool same(const Picture& a, const Picture& b) {
    if(a.data==b.data) return true;
    constexpr int cols=16, rows=12;
    const int stride=std::max(1,std::min(a.width,a.height)/270);
    for(int cy=0;cy<rows;++cy) for(int cx=0;cx<cols;++cx) {
        const int x0=a.width*cx/cols, x1=a.width*(cx+1)/cols, y0=a.height*cy/rows, y1=a.height*(cy+1)/rows;
        long sum=0, count=0;
        for(int y=y0;y<y1;y+=stride) {
            const PF_Pixel* ra=a.row(y); const PF_Pixel* rb=b.row(y);
            for(int x=x0;x<x1;x+=stride,++count)
                sum+=std::abs(ra[x].red-rb[x].red)+std::abs(ra[x].green-rb[x].green)+std::abs(ra[x].blue-rb[x].blue)+std::abs(ra[x].alpha-rb[x].alpha);
        }
        if(count && sum>count*8) return false;          // mean difference above 2 levels per channel
    }
    return true;
}
// A hard cut: the colour make-up of the two pictures has little in common.
bool differentShot(const Picture& a, const Picture& b) {
    std::array<int,48> ha{},hb{}; int count=0;
    const int stride=std::max(2,std::max(a.width,a.height)/128);
    for(int y=0;y<a.height;y+=stride) for(int x=0;x<a.width;x+=stride,++count) {
        const auto pa=a.pixel(x,y),pb=b.pixel(x,y);
        ++ha[pa.red/16]; ++ha[16+pa.green/16]; ++ha[32+pa.blue/16];
        ++hb[pb.red/16]; ++hb[16+pb.green/16]; ++hb[32+pb.blue/16];
    }
    int hist=0; for(size_t i=0;i<ha.size();++i) hist+=std::abs(ha[i]-hb[i]);
    return count && hist/(6.f*count)>.42f;
}
// In-between frame from RIFE 4.26 (Practical-RIFE, MIT): input is frame A, frame B and the time between them.
ztai::Model network;
bool networkPresent() {
    try {return std::filesystem::exists(ztai::assets()/L"zt_retime.onnx");} catch(...) {return false;}
}
void renderAI(const Picture& a, const Picture& b, const Picture& dst, float t) {
    std::lock_guard<std::mutex> guard(ztai::lock());
    if(!network) network.load(ztai::runtime(),L"zt_retime.onnx");
    const int w=dst.width, h=dst.height, pw=(w+63)/64*64, ph=(h+63)/64*64;
    const size_t plane=size_t(pw)*ph;
    bool opaque=true;
    for(int y=0;y<h && opaque;++y) {
        const PF_Pixel* ra=a.row(y); const PF_Pixel* rb=b.row(y);
        for(int x=0;x<w;++x) if(ra[x].alpha!=255 || rb[x].alpha!=255) {opaque=false; break;}
    }
    // Colour goes in premultiplied, so whatever sits under transparent pixels cannot bleed into the result.
    auto pass=[&](bool alphaOnly) {
        ztai::Planes in(7,ph,pw);
        concurrency::parallel_for(0,ph,[&](int y) {
            const PF_Pixel* ra=a.row(std::min(y,h-1)); const PF_Pixel* rb=b.row(std::min(y,h-1));
            float* o=in.v.data()+size_t(y)*pw;
            for(int x=0;x<pw;++x) {
                const PF_Pixel pa=ra[std::min(x,w-1)], pb=rb[std::min(x,w-1)];
                if(alphaOnly) {
                    o[x]=o[x+plane]=o[x+2*plane]=pa.alpha/255.f;
                    o[x+3*plane]=o[x+4*plane]=o[x+5*plane]=pb.alpha/255.f;
                } else {
                    const float ka=pa.alpha/65025.f, kb=pb.alpha/65025.f;
                    o[x]=pa.red*ka; o[x+plane]=pa.green*ka; o[x+2*plane]=pa.blue*ka;
                    o[x+3*plane]=pb.red*kb; o[x+4*plane]=pb.green*kb; o[x+5*plane]=pb.blue*kb;
                }
                o[x+6*plane]=t;
            }
        });
        ztai::Planes out=network.run(in);
        if(out.c!=3 || out.w<w || out.h<h) throw std::runtime_error("Unexpected retime output.");
        return out;
    };
    const ztai::Planes colour=pass(false);
    ztai::Planes alpha; if(!opaque) alpha=pass(true);
    const size_t cp=size_t(colour.w)*colour.h, ap=size_t(alpha.w)*alpha.h;
    concurrency::parallel_for(0,h,[&](int y) {
        PF_Pixel* d=dst.row(y);
        const float* c=colour.v.data()+size_t(y)*colour.w;
        const float* m=opaque?nullptr:alpha.v.data()+size_t(y)*alpha.w;
        for(int x=0;x<w;++x) {
            const float al=m?std::clamp((m[x]+m[x+ap]+m[x+2*ap])/3.f,0.f,1.f):1.f;
            const float k=al>1.f/255?255.f/al:0.f;
            auto to=[&](float v){return A_u_char(std::clamp(v*k+.5f,0.f,255.f));};
            d[x].alpha=A_u_char(al*255.f+.5f); d[x].red=to(c[x]); d[x].green=to(c[x+cp]); d[x].blue=to(c[x+2*cp]);
        }
    });
}
PF_Err renderAt(PF_InData* in, PF_ParamDef* p[], PF_LayerDef* output) {

    if(!output || !output->data || !output->width || !output->height) return PF_Err_NONE;
    if(!in->time_scale) return PF_Err_BAD_CALLBACK_PARAM;
    const double fps=p[SourceFps]->u.fs_d.value;
    const double step=fps>0 ? in->time_scale/fps : std::max(1.,std::abs(double(in->local_time_step?in->local_time_step:in->time_step)));
    double pos=p[Timing]->u.pd.value==2?p[SourceFrame]->u.fs_d.value:in->current_time*p[Speed]->u.fs_d.value/(100.*step);
    // total_time is the layer duration. Clamp to the last available sample, including mixed frame rates.
    const double limit=in->total_time>0?std::ceil(in->total_time/step-1.e-9)-1:std::numeric_limits<A_long>::max()/step;
    pos=std::clamp(pos,0.,std::max(0.,limit));
    const double lo=std::floor(pos);
    const auto tick=[&](double f){return A_long(std::clamp(std::round(f*step),0.,double(std::numeric_limits<A_long>::max())));};
    // Every other frame this render looks at is checked out here and handed back when `taken` goes away.
    std::vector<std::unique_ptr<Frame>> taken;
    PF_Err err=PF_Err_NONE;
    const Picture dst=view(*output);
    auto fits=[&](PF_LayerDef* w){return w && w->data && w->width==dst.width && w->height==dst.height;};
    auto fetch=[&](double index)->PF_LayerDef* {
        const A_long when=tick(index);
        if(when==in->current_time && p[Input]->u.ld.data) return &p[Input]->u.ld;
        auto frame=std::make_unique<Frame>(in);
        if(PF_Err e=frame->get(when)) {if(!err) err=e; return nullptr;}
        taken.push_back(std::move(frame));
        return &taken.back()->data.u.ld;
    };
    float fraction=float(pos-lo);
    PF_LayerDef* a=fetch(lo); if(err) return err;
    PF_LayerDef* b=a;
    if(p[Held]->u.bd.value && fits(a)) {
        // Find where this drawing first appeared and where the next drawing starts, then spread the
        // motion evenly across the whole hold. A hold longer than five frames is a real pause and stays.
        double first=lo, next=-1;
        for(int k=1;k<=3 && lo-k>=0;++k) {
            PF_LayerDef* w=fetch(lo-k); if(err) return err;
            if(!fits(w) || !same(view(*w),view(*a))) break;
            first=lo-k;
        }
        for(int k=1;k<=4 && lo+k<=limit;++k) {
            PF_LayerDef* w=fetch(lo+k); if(err) return err;
            if(!fits(w)) break;
            if(!same(view(*w),view(*a))) {next=lo+k; b=w; break;}
        }
        if(next>0 && next-first<=5) fraction=float((pos-first)/(next-first));
        else {b=a; fraction=0;}
    } else if(fraction>0 && tick(lo)!=tick(lo+1)) {b=fetch(lo+1); if(err) return err;}
    const bool guard=p[CutGuard]->u.bd.value!=0;
    if(!fits(a) || !fits(b)){
        // Empty layer checkouts are legitimate outside a source's in/out range.
        if(fits(a)) copy(view(*a),dst);
        else if(fits(b)) copy(view(*b),dst);
        else for(int y=0;y<dst.height;++y) std::memset(dst.row(y),0,size_t(dst.width)*sizeof(PF_Pixel));
    } else if(a==b || a->data==b->data || fraction<.004f) copy(view(*a),dst);
    else if(fraction>.996f) copy(view(*b),dst);
    else {
        bool done=false;
        if(p[Quality]->u.pd.value==3 && networkPresent()) {
            if(guard && differentShot(view(*a),view(*b))) {copy(view(fraction<.5f?*a:*b),dst); done=true;}
            else try {renderAI(view(*a),view(*b),dst,fraction); done=true;} catch(const std::bad_alloc&) {throw;} catch(...) {}
        }
        // Without the model file (or if it fails) the classic motion search does the frame.
        if(!done) render(view(*a),view(*b),dst,fraction,guard,p[Quality]->u.pd.value>=2);
    }
    return err;
}

}
extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
    PF_ParamDef* p[], PF_LayerDef* output, void*) {
    ZTFX_LICENSE_GATE();
    try {
        switch(cmd){
        case PF_Cmd_ABOUT: PF_SPRINTF(out_data->return_msg,"ZT Motion Retime 1.1\rSkips held anime frames and paints the in-betweens with a neural model."); break;
        case PF_Cmd_GLOBAL_SETUP:
            out_data->my_version=PF_VERSION(1,0,0,PF_Stage_DEVELOP,4);
            out_data->out_flags=PF_OutFlag_WIDE_TIME_INPUT|PF_OutFlag_NON_PARAM_VARY; out_data->out_flags2=0; break;
        case PF_Cmd_PARAMS_SETUP:return setup(in_data,out_data);
        case PF_Cmd_RENDER:return renderAt(in_data,p,output);
        case PF_Cmd_GLOBAL_SETDOWN: {
            // The network must go before the runtime that owns it.
            std::lock_guard<std::mutex> guard(ztai::lock());
            network=ztai::Model(); ztai::runtimeSlot().reset(); break;
        }
        default:break;
        }
    } catch(const std::bad_alloc&) {return PF_Err_OUT_OF_MEMORY;}
      catch(...) {return PF_Err_INTERNAL_STRUCT_DAMAGED;}
    return PF_Err_NONE;
}
