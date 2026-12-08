// ZT AI Line Art - redraws a frame as clean line art with the Informative Drawings networks
// (Chan, Durand, Isola 2022, MIT). Ink on paper, ink over the footage, or ink alone with alpha.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/plugin.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 2

namespace {
using namespace ztai;
enum {Input, Style, View, Detail, InkTopic, Weight, CleanUp, Opacity, InkColor, InkEnd,
      PaperTopic, PaperColor, FootageFade, PaperEnd,
      AnimTopic, AnimMode, DrawProgress, AutoDraw, DrawTime, DrawStart, DrawSoft, Boil, BoilRate, AnimEnd, Count};
enum {AnimOff=1, DrawStrokes, DrawRandom, WipeAcross, WipeDown, CentreOut, DarkFirst};
enum {OnPaper=1, OverFootage, InkOnly};
struct Lines {int w=0,h=0; std::vector<float> ink;};     // 0 = paper, 1 = full ink
Model models[2];
Cache<Lines> cache(12);
struct Order {std::vector<float> t;};                    // when each pixel of the line map gets drawn, 0..1
Cache<Order> orders(6);

// Draw order for the etch modes. The stroke modes follow each line from one end to the other.
std::shared_ptr<Order> drawOrder(const Lines& lines,uint64_t key,int mode) {
    key=key*1099511628211ull+uint64_t(mode)+77;
    if(auto hit=orders.find(key)) return hit;
    const int w=lines.w, h=lines.h; const size_t count=size_t(w)*h;
    Order order; order.t.assign(count,2.f);
    if(mode==WipeAcross || mode==WipeDown || mode==CentreOut || mode==DarkFirst) {
        const float reach=.5f*std::hypot(float(w),float(h));
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
            float& t=order.t[size_t(y)*w+x];
            if(mode==WipeAcross) t=(x+.5f)/w; else if(mode==WipeDown) t=(y+.5f)/h;
            else if(mode==CentreOut) t=std::hypot(x-.5f*w,y-.5f*h)/reach;
            else t=1-lines.ink[size_t(y)*w+x];
        }
        return orders.put(key,std::move(order));
    }
    constexpr float inked=.2f;
    std::vector<int> distance(count,-1), queue; queue.reserve(count/8);
    std::vector<unsigned char> seen(count,0);
    struct Stroke {size_t first; int length; float start;};
    std::vector<Stroke> strokes; std::vector<int> owner(count,-1);
    // Breadth-first walk over one connected line; returns the pixel reached last.
    auto walk=[&](size_t from,bool record,int id)->size_t {
        queue.clear(); queue.push_back(int(from)); distance[from]=0; size_t last=from;
        for(size_t head=0;head<queue.size();++head) {
            const size_t i=size_t(queue[head]); last=i; const int x=int(i%w), y=int(i/w);
            if(record) owner[i]=id;
            for(int j=-1;j<=1;++j) for(int k=-1;k<=1;++k) {
                const int nx=x+k, ny=y+j; if(nx<0 || ny<0 || nx>=w || ny>=h) continue;
                const size_t q=size_t(ny)*w+nx;
                if(lines.ink[q]<inked || distance[q]>=0) continue;
                distance[q]=distance[i]+1; queue.push_back(int(q));
            }
        }
        return last;
    };
    for(size_t i=0;i<count;++i) {
        if(lines.ink[i]<inked || seen[i]) continue;
        const size_t end=walk(i,false,0);                       // find one end of the line...
        for(int q:queue) {distance[q]=-1; seen[q]=1;}
        const int id=int(strokes.size());
        const size_t other=walk(end,true,id);                   // ...and measure from it
        strokes.push_back({end,distance[other]+1,0.f});
    }
    std::vector<int> sequence(strokes.size());
    for(size_t i=0;i<sequence.size();++i) sequence[i]=int(i);
    if(mode==DrawRandom) {
        auto mix=[](uint64_t v){v^=v>>33; v*=0xff51afd7ed558ccdull; v^=v>>33; return v;};
        std::sort(sequence.begin(),sequence.end(),[&](int a,int b){return mix(strokes[a].first+key)<mix(strokes[b].first+key);});
    }
    // Several strokes are on the go at once, like a hand that never quite finishes one before the next.
    float clock=0, total=1;
    for(int id:sequence) {
        Stroke& s=strokes[id]; const float length=float(s.length)+10;
        s.start=clock; total=std::max(total,clock+length); clock+=length*.3f;
    }
    for(size_t i=0;i<count;++i) if(owner[i]>=0) order.t[i]=(strokes[owner[i]].start+distance[i])/total;
    // The soft rim of each line appears with the line.
    for(int pass=0;pass<3;++pass) {
        std::vector<float> before=order.t;
        concurrency::parallel_for(1,h-1,[&](int y) {
            for(int x=1;x<w-1;++x) {
                const size_t i=size_t(y)*w+x; if(before[i]<=1) continue;
                float best=2;
                for(int j=-1;j<=1;++j) for(int k=-1;k<=1;++k) best=std::min(best,before[i+j*w+k]);
                order.t[i]=best;
            }
        });
    }
    for(float& t:order.t) if(t>1) t=1;
    return orders.put(key,std::move(order));
}
// Smooth noise in -1..1 that changes completely with `frame`: the wobble of a redrawn line.
inline float wobble(float x,float y,uint32_t frame,uint32_t channel) {
    const int xi=int(std::floor(x)), yi=int(std::floor(y)); const float fx=x-xi, fy=y-yi;
    auto lattice=[&](int a,int b) {
        uint32_t v=uint32_t(a)*374761393u+uint32_t(b)*668265263u+frame*2246822519u+channel*3266489917u;
        v=(v^(v>>13))*1274126177u; v^=v>>16;
        return float(v&0xffff)/32767.5f-1;
    };
    const float sx=fx*fx*(3-2*fx), sy=fy*fy*(3-2*fy);
    return (lattice(xi,yi)*(1-sx)+lattice(xi+1,yi)*sx)*(1-sy)+(lattice(xi,yi+1)*(1-sx)+lattice(xi+1,yi+1)*sx)*sy;
}

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("Style",2,"Fine Line|Bold Sketch",1,Style);
    p.menu("View",3,"Ink on Paper|Ink over Footage|Ink Only (Alpha)",1,View);
    p.menu("Detail",4,"Draft|Standard|Fine|Full Size",2,Detail);
    p.topic("Ink",InkTopic,true);
    p.slider("Line Weight",-100,100,30,Weight);
    p.slider("Clean Up",0,100,10,CleanUp);
    p.slider("Ink Opacity",0,100,100,Opacity,PF_Precision_INTEGER);
    p.color("Ink Colour",12,12,16,InkColor);
    p.end(InkEnd);
    p.topic("Paper",PaperTopic);
    p.color("Paper Colour",255,255,255,PaperColor);
    p.slider("Footage Fade",0,100,0,FootageFade,PF_Precision_INTEGER);
    p.end(PaperEnd);
    p.topic("Animate Lines",AnimTopic);
    p.menu("Draw-On Mode",7,"Off|Follow Strokes|Random Strokes|Wipe Across|Wipe Down|Centre Out|Dark Lines First",1,AnimMode);
    p.slider("Draw Progress %",0,100,100,DrawProgress);
    p.box("Auto Draw",true,AutoDraw);
    p.slider("Draw Time (s)",0,60,0,DrawTime,PF_Precision_HUNDREDTHS);
    p.slider("Draw Start (s)",-60,60,0,DrawStart,PF_Precision_HUNDREDTHS);
    p.slider("Draw Softness",0,100,8,DrawSoft);
    p.slider("Line Boil (px)",0,20,0,Boil);
    p.slider("Boil Rate (fps)",1,30,8,BoilRate,PF_Precision_INTEGER);
    p.end(AnimEnd);
    out_data->num_params=Count;
    return p.err;
}

std::shared_ptr<Lines> analyse(const Img& src,int style,int side,uint64_t& key) {
    key=fingerprint(src,uint64_t(style)*100000+side);
    if(auto hit=cache.find(key)) return hit;
    if(!models[style]) models[style].load(runtime(),style?L"zt_lineart_b.onnx":L"zt_lineart_a.onnx");
    const double scale=std::min(1.0,double(side)/std::max(src.w,src.h));
    auto fours=[&](int n){return std::max(32,int(std::lround(n*scale/4.0))*4);};
    Planes out=models[style].run(toPlanes(src,fours(src.w),fours(src.h)));
    Lines lines; lines.w=out.w; lines.h=out.h; lines.ink.resize(size_t(out.w)*out.h);
    for(size_t i=0;i<lines.ink.size();++i) lines.ink[i]=1-std::clamp(out.v[i],0.f,1.f);
    return cache.put(key,std::move(lines));
}

void render(PF_InData* in,PF_ParamDef* params[],const Img& src,const Img& dst) {
    static const int sides[]={640,1024,1536,2048};
    uint64_t key=0;
    auto lines=analyse(src,choice(params,Style)==2?1:0,sides[std::clamp(choice(params,Detail),1,4)-1],key);
    // Draw-on: how far the drawing has got at this frame.
    const int mode=choice(params,AnimMode);
    std::shared_ptr<Order> order=mode>AnimOff?drawOrder(*lines,key,mode):nullptr;
    float drawn=number(params,DrawProgress)*.01f;
    if(order && ticked(params,AutoDraw)) {
        const float length=number(params,DrawTime);
        const float along=length>0?float((seconds(in)-number(params,DrawStart))/length):progress(in);
        drawn*=std::clamp(along,0.f,1.f);
    }
    const float soft=.004f+number(params,DrawSoft)*.003f, reach=drawn*(1+soft);
    const float down=float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    const float boil=number(params,Boil)*down;
    const uint32_t boilFrame=uint32_t(std::max(0.0,std::floor(seconds(in)*number(params,BoilRate)+1e-4))+1);
    const float cell=1.f/std::max(8.f,.03f*src.w);
    const float gamma=std::pow(2.f,-number(params,Weight)*.02f);
    const float clean=number(params,CleanUp)*.006f, opacity=number(params,Opacity)*.01f, fade=number(params,FootageFade)*.01f;
    const PF_Pixel ink=params[InkColor]->u.cd.value, paper=params[PaperColor]->u.cd.value;
    const int view=choice(params,View);
    const float sx=float(lines->w)/src.w, sy=float(lines->h)/src.h;
    concurrency::parallel_for(0,std::min(src.h,dst.h),[&](int y) {
        const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
        for(int x=0;x<std::min(src.w,dst.w);++x) {
            float px=x+.5f, py=y+.5f;
            if(boil>0) {px+=boil*wobble(x*cell,y*cell,boilFrame,1); py+=boil*wobble(x*cell,y*cell,boilFrame,2);}
            float k=sample(lines->ink.data(),lines->w,lines->h,px*sx,py*sy);
            if(order) k*=std::clamp((reach-sample(order->t.data(),lines->w,lines->h,px*sx,py*sy))/soft,0.f,1.f);
            k=std::pow(std::clamp((k-clean)/(1-clean),0.f,1.f),gamma)*opacity;
            PF_Pixel o=s[x];
            if(view==InkOnly) {o.red=ink.red; o.green=ink.green; o.blue=ink.blue; o.alpha=byte(s[x].alpha*k);}
            else {
                float r=paper.red,g=paper.green,b=paper.blue;
                if(view==OverFootage) {r=s[x].red+(r-s[x].red)*fade; g=s[x].green+(g-s[x].green)*fade; b=s[x].blue+(b-s[x].blue)*fade;}
                o.red=byte(r+(ink.red-r)*k); o.green=byte(g+(ink.green-g)*k); o.blue=byte(b+(ink.blue-b)*k);
            }
            d[x]=o;
        }
    });
}
void release() {cache.clear(); orders.clear(); for(auto& m:models) m=Model();}
const Plugin plugin{"ZT Line Art","Neural line art from any frame: clean outline or pencil sketch, on paper, over footage or as alpha.",
                    BUILD_VERSION,PF_OutFlag_NON_PARAM_VARY,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
