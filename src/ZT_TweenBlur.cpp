// ZT Tween Blur - motion blur made from real in-between frames. A neural network (RIFE, the one inside
// ZT Motion Retime) draws the frames between this drawing and its neighbours, and those are averaged like an
// open camera shutter. Things that move smear along their true path, things that hold still stay sharp, and
// anime drawn on twos and threes blurs between drawings instead of between repeated frames.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/detect.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 1

namespace {
using namespace ztai;
enum {Input, Shutter, Samples, Direction, SkipHeld, ProtectCuts, Amount, Count};
enum {BothWays=1, Behind, Ahead};
Model network;

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.slider("Shutter Angle",0,720,180,Shutter,PF_Precision_INTEGER);
    p.menu("Quality",3,"Draft (4 in-betweens)|Good (8 in-betweens)|Best (16 in-betweens)",2,Samples);
    p.menu("Blur Direction",3,"Both Ways|Behind Only|Ahead Only",BothWays,Direction);
    p.box("Skip Held Frames",true,SkipHeld);
    p.box("Protect Cuts",true,ProtectCuts);
    p.slider("Blur Amount",0,100,100,Amount,PF_Precision_INTEGER);
    out_data->num_params=Count;
    return p.err;
}

// Two frames are the same drawing when no part of the picture changed (a 16x12 grid, each cell on its own).
bool same(const Img& a,const Img& b) {
    constexpr int cols=16, rows=12;
    const int stride=std::max(1,std::min(a.w,a.h)/270);
    for(int cy=0;cy<rows;++cy) for(int cx=0;cx<cols;++cx) {
        const int x0=a.w*cx/cols, x1=a.w*(cx+1)/cols, y0=a.h*cy/rows, y1=a.h*(cy+1)/rows;
        long sum=0, count=0;
        for(int y=y0;y<y1;y+=stride) {
            const PF_Pixel* ra=a.row(y); const PF_Pixel* rb=b.row(y);
            for(int x=x0;x<x1;x+=stride,++count)
                sum+=std::abs(ra[x].red-rb[x].red)+std::abs(ra[x].green-rb[x].green)+std::abs(ra[x].blue-rb[x].blue)+std::abs(ra[x].alpha-rb[x].alpha);
        }
        if(count && sum>count*8) return false;
    }
    return true;
}
bool differentShot(const Img& a,const Img& b) {
    std::array<int,48> ha{},hb{}; int count=0;
    const int stride=std::max(2,std::max(a.w,a.h)/128);
    for(int y=0;y<a.h;y+=stride) for(int x=0;x<a.w;x+=stride,++count) {
        const PF_Pixel pa=*a.px(x,y), pb=*b.px(x,y);
        ++ha[pa.red/16]; ++ha[16+pa.green/16]; ++ha[32+pa.blue/16];
        ++hb[pb.red/16]; ++hb[16+pb.green/16]; ++hb[32+pb.blue/16];
    }
    int hist=0; for(size_t i=0;i<ha.size();++i) hist+=std::abs(ha[i]-hb[i]);
    return count && hist/(6.f*count)>.42f;
}
// A frame as the network wants it: premultiplied colour, padded to a multiple of 64.
struct Fed {std::vector<float> rgb; int pw=0,ph=0;};
Fed feed(const Img& a,int w,int h) {
    Fed f; f.pw=(w+63)/64*64; f.ph=(h+63)/64*64;
    const size_t plane=size_t(f.pw)*f.ph; f.rgb.resize(plane*3);
    concurrency::parallel_for(0,f.ph,[&](int y) {
        const PF_Pixel* r=a.row(std::min(y,h-1));
        float* o=f.rgb.data()+size_t(y)*f.pw;
        for(int x=0;x<f.pw;++x) {
            const PF_Pixel p=r[std::min(x,w-1)]; const float k=p.alpha/65025.f;
            o[x]=p.red*k; o[x+plane]=p.green*k; o[x+2*plane]=p.blue*k;
        }
    });
    return f;
}
// The picture at time t between two frames (0 = a, 1 = b), added into `sum`.
void addBetween(const Fed& a,const Fed& b,float t,std::vector<float>& sum,int w,int h) {
    const size_t plane=size_t(a.pw)*a.ph;
    Planes in(7,a.ph,a.pw);
    std::memcpy(in.v.data(),a.rgb.data(),plane*3*sizeof(float));
    std::memcpy(in.v.data()+plane*3,b.rgb.data(),plane*3*sizeof(float));
    std::fill(in.v.begin()+plane*6,in.v.end(),t);
    const Planes out=network.run(in);
    if(out.c!=3 || out.w<w || out.h<h) throw std::runtime_error("Unexpected in-between output.");
    const size_t op=size_t(out.w)*out.h;
    concurrency::parallel_for(0,h,[&](int y) {
        const float* c=out.v.data()+size_t(y)*out.w; float* s=sum.data()+size_t(y)*w*3;
        for(int x=0;x<w;++x) {s[x*3]+=c[x]; s[x*3+1]+=c[x+op]; s[x*3+2]+=c[x+2*op];}
    });
}

void render(PF_InData* in_data,PF_ParamDef* params[],const Img& src,const Img& dst) {
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h);
    copy(src,dst);
    const float span=number(params,Shutter)/360.f, amount=number(params,Amount)/100.f;
    if(span<=0 || amount<=0) return;
    const int count=choice(params,Samples)==1?4:choice(params,Samples)==3?16:8;
    const int direction=choice(params,Direction);
    const bool skipHeld=ticked(params,SkipHeld), guard=ticked(params,ProtectCuts);
    // The next and the previous drawing: with Skip Held Frames, the nearest frame that is not a repeat of this one.
    auto neighbour=[&](int dir)->std::unique_ptr<Neighbour> {
        for(int k=1;k<=(skipHeld?4:1);++k) {
            const A_long when=frameAway(in_data,dir*k);
            if(when<0) return nullptr;
            auto other=std::make_unique<Neighbour>(in_data,when);
            if(!other->fits(src)) return nullptr;
            const Img image=other->image();
            if(same(src,image)) continue;
            if(guard && differentShot(src,image)) return nullptr;
            return other;
        }
        return nullptr;
    };
    const bool wantBefore=direction!=Ahead, wantAfter=direction!=Behind;
    const auto before=wantBefore?neighbour(-1):nullptr, after=wantAfter?neighbour(1):nullptr;
    if(!before && !after) return;
    // Shutter positions, in drawings: negative towards the previous drawing, positive towards the next.
    std::vector<float> times;
    for(int i=0;i<count;++i) {
        const float u=(i+.5f)/count;
        times.push_back(direction==BothWays?(u-.5f)*span:direction==Behind?-u*span:u*span);
    }
    if(!network) network.load(runtime(),L"zt_retime.onnx");
    const Fed here=feed(src,w,h);
    Fed prev,next;
    if(before) prev=feed(before->image(),w,h);
    if(after) next=feed(after->image(),w,h);
    std::vector<float> sum(size_t(w)*h*3,0.f);
    const size_t plane=size_t(here.pw)*here.ph;
    int used=0, plain=0;
    for(float t:times) {
        t=std::clamp(t,-1.f,1.f);
        if(t<-.02f && before) {addBetween(prev,here,1+t,sum,w,h); ++used;}
        else if(t>.02f && after) {addBetween(here,next,t,sum,w,h); ++used;}
        else ++plain;                                   // on the drawing itself, or towards a side with no drawing
    }
    if(!used) return;
    concurrency::parallel_for(0,h,[&](int y) {
        PF_Pixel* d=dst.row(y);
        const float* s=sum.data()+size_t(y)*w*3;
        const float* o=here.rgb.data()+size_t(y)*here.pw;
        for(int x=0;x<w;++x) {
            const float al=d[x].alpha/255.f;
            if(al<=0) continue;
            const float k=255.f/(al*float(used+plain));
            const float mixed[3]={(s[x*3]+o[x]*plain)*k,(s[x*3+1]+o[x+plane]*plain)*k,(s[x*3+2]+o[x+2*plane]*plain)*k};
            d[x].red=byte(d[x].red+(mixed[0]-d[x].red)*amount);
            d[x].green=byte(d[x].green+(mixed[1]-d[x].green)*amount);
            d[x].blue=byte(d[x].blue+(mixed[2]-d[x].blue)*amount);
        }
    });
}
void release() {network=Model();}
const Plugin plugin{"ZT Tween Blur","Motion blur made from AI in-between frames: true motion paths, sharp where nothing moves, and it works on anime drawn on twos.",
                    BUILD_VERSION,PF_OutFlag_WIDE_TIME_INPUT,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
