// ZT Panel Cleaner - takes a cut-out character or a manga / anime panel and cleans it up for anime-style
// work: tidy matte edge, colour fringe removed, paint smoothed flat, screentone lifted, lines re-inked.
// Uses the ISNet anime matte (Apache-2.0) and the Informative Drawings line network (MIT) when asked to.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/plugin.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 1

namespace {
using namespace ztai;
enum {Input, View, Subject,
      EdgeTopic, Halo, HaloColor, HaloReach, Choke, Defringe, EdgeSmooth, Specks, Holes, EdgeEnd,
      PaintTopic, Denoise, Flatten, Descreen, PaintEnd,
      LineTopic, ReInk, LineWeight, OwnColour, InkColor, LineEnd,
      FinishTopic, Sharpen, WhiteClean, BlackClean, Pop, SplitAt, FinishEnd, Count};
enum {Cleaned=1, Split, ShowMatte, ShowLines};
enum {LayerAlpha=1, AIMatte, LeaveAlpha};
enum {HaloAuto=1, HaloPick, HaloOff};

struct Map {int w=0,h=0; std::vector<float> v;};
Model matteModel, lineModel;
Cache<Map> mattes(8), inks(8);

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",4,"Cleaned|Split Compare|Show Matte|Show Lines",1,View);
    p.menu("Cut-Out From",3,"Layer Alpha|AI Character Matte|Leave Alpha Alone",1,Subject);
    p.topic("Clean Edge",EdgeTopic,true);
    p.menu("Remove Halo",3,"Auto Detect Colour|Use Halo Colour Below|Off",1,Halo);
    p.color("Halo Colour",60,220,40,HaloColor);
    p.slider("Halo Reach (px)",0,16,5,HaloReach,PF_Precision_INTEGER);
    p.slider("Edge Choke (px)",0,10,1,Choke);
    p.slider("Remove Colour Fringe",0,100,80,Defringe,PF_Precision_INTEGER);
    p.slider("Edge Smooth (px)",0,10,1,EdgeSmooth);
    p.slider("Remove Specks (px)",0,60,8,Specks,PF_Precision_INTEGER);
    p.slider("Fill Pinholes (px)",0,60,3,Holes,PF_Precision_INTEGER);
    p.end(EdgeEnd);
    p.topic("Clean Paint",PaintTopic,true);
    p.slider("Remove Noise",0,100,40,Denoise,PF_Precision_INTEGER);
    p.slider("Flatten Colour",0,100,25,Flatten,PF_Precision_INTEGER);
    p.slider("Remove Screentone",0,100,0,Descreen,PF_Precision_INTEGER);
    p.end(PaintEnd);
    p.topic("Lines",LineTopic,true);
    p.slider("Re-Ink Lines",0,100,30,ReInk,PF_Precision_INTEGER);
    p.slider("Line Weight (px)",-3,3,0,LineWeight);
    p.box("Keep Each Line's Own Colour",true,OwnColour);
    p.color("Ink Colour",12,10,16,InkColor);
    p.end(LineEnd);
    p.topic("Finish",FinishTopic);
    p.slider("Sharpen",0,100,20,Sharpen,PF_Precision_INTEGER);
    p.slider("Clean Whites",0,100,0,WhiteClean,PF_Precision_INTEGER);
    p.slider("Clean Blacks",0,100,0,BlackClean,PF_Precision_INTEGER);
    p.slider("Colour Pop",0,100,0,Pop,PF_Precision_INTEGER);
    p.slider("Split Position %",0,100,50,SplitAt,PF_Precision_INTEGER);
    p.end(FinishEnd);
    out_data->num_params=Count;
    return p.err;
}

std::shared_ptr<Map> characterMatte(const Img& src) {
    const uint64_t key=fingerprint(src,0x4D415454u);
    if(auto hit=mattes.find(key)) return hit;
    if(!matteModel) matteModel.load(runtime(),L"isnetis.onnx");
    constexpr int side=1024;
    const double scale=double(side)/std::max(src.w,src.h);
    const int w=std::clamp(int(std::lround(src.w*scale)),1,side), h=std::clamp(int(std::lround(src.h*scale)),1,side);
    const int left=(side-w)/2, top=(side-h)/2;
    Planes fitted=toPlanes(src,w,h), input(3,side,side);
    for(int c=0;c<3;++c) for(int y=0;y<h;++y)
        std::memcpy(input.plane(c)+size_t(y+top)*side+left,fitted.plane(c)+size_t(y)*w,size_t(w)*sizeof(float));
    Planes out=matteModel.run(input);
    if(out.w!=side || out.h!=side) throw std::runtime_error("Unexpected matte size.");
    Map matte; matte.w=w; matte.h=h; matte.v.resize(size_t(w)*h);
    for(int y=0;y<h;++y) for(int x=0;x<w;++x)
        matte.v[size_t(y)*w+x]=std::clamp(out.plane(0)[size_t(y+top)*side+x+left],0.f,1.f);
    return mattes.put(key,std::move(matte));
}

std::shared_ptr<Map> lineMap(const Img& src) {
    const uint64_t key=fingerprint(src,0x494E4Bu);
    if(auto hit=inks.find(key)) return hit;
    if(!lineModel) lineModel.load(runtime(),L"zt_lineart_a.onnx");
    const double scale=std::min(1.0,1536.0/std::max(src.w,src.h));
    auto fours=[&](int n){return std::max(32,int(std::lround(n*scale/4.0))*4);};
    Planes out=lineModel.run(toPlanes(src,fours(src.w),fours(src.h)));
    Map lines; lines.w=out.w; lines.h=out.h; lines.v.resize(size_t(out.w)*out.h);
    for(size_t i=0;i<lines.v.size();++i) lines.v[i]=1-std::clamp(out.v[i],0.f,1.f);
    return inks.put(key,std::move(lines));
}

// Finds every island of `on` pixels. Islands smaller than `area` (and, for holes, not touching the frame
// edge) are flipped to `value`.
void islands(std::vector<float>& a,int w,int h,bool foreground,int area,float value) {
    if(area<=0) return;
    std::vector<uint8_t> seen(a.size(),0); std::vector<int> stack,members;
    auto on=[&](size_t i){return (a[i]>.5f)==foreground;};
    for(size_t start=0;start<a.size();++start) {
        if(seen[start] || !on(start)) continue;
        stack.assign(1,int(start)); members.clear(); seen[start]=1; bool border=false;
        while(!stack.empty()) {
            const int i=stack.back(); stack.pop_back();
            if(int(members.size())<=area) members.push_back(i);
            const int x=i%w, y=i/w;
            if(x==0 || y==0 || x==w-1 || y==h-1) border=true;
            const int next[4]={x>0?i-1:-1, x<w-1?i+1:-1, y>0?i-w:-1, y<h-1?i+w:-1};
            for(int n:next) if(n>=0 && !seen[n] && on(size_t(n))) {seen[n]=1; stack.push_back(n);}
        }
        if(int(members.size())<=area && (foreground || !border)) for(int i:members) a[i]=value;
    }
}

struct Paint {
    int w=0,h=0; std::vector<float> c[3];
    void size(int w_,int h_) {w=w_; h=h_; for(auto& p:c) p.resize(size_t(w)*h);}
};

// Edge-avoiding a-trous pass: a 5 x 5 spline kernel with holes, each tap weighed by how alike its colour is.
// Paint evens out, drawn edges stay put. `keep` (0..1) holds pixels back from the smoothing (ink lines).
void evenOut(Paint& p,const std::vector<float>& alpha,const std::vector<float>* keep,int step,float sigma) {
    static const float kernel[5]={1/16.f,4/16.f,6/16.f,4/16.f,1/16.f};
    float table[256]; const float span=9*sigma*sigma;       // squared colour distance covered by the table
    for(int i=0;i<256;++i) table[i]=std::exp(-(i/255.f)*span/(sigma*sigma));
    Paint out; out.size(p.w,p.h);
    const int w=p.w,h=p.h;
    concurrency::parallel_for(0,h,[&](int y) {
        for(int x=0;x<w;++x) {
            const size_t i=size_t(y)*w+x;
            const float r=p.c[0][i], g=p.c[1][i], b=p.c[2][i];
            float sr=0,sg=0,sb=0,sw=0;
            for(int ky=-2;ky<=2;++ky) {
                const int yy=std::clamp(y+ky*step,0,h-1);
                for(int kx=-2;kx<=2;++kx) {
                    const int xx=std::clamp(x+kx*step,0,w-1); const size_t j=size_t(yy)*w+xx;
                    const float dr=p.c[0][j]-r, dg=p.c[1][j]-g, db=p.c[2][j]-b;
                    const float d=(dr*dr+dg*dg+db*db)*(1/3.f);
                    if(d>=span) continue;
                    const float weight=kernel[ky+2]*kernel[kx+2]*table[int(d/span*255)]*(alpha[j]+.002f);
                    sr+=p.c[0][j]*weight; sg+=p.c[1][j]*weight; sb+=p.c[2][j]*weight; sw+=weight;
                }
            }
            const float hold=keep?(*keep)[i]:0.f, inv=sw>1e-6f?1/sw:0.f;
            out.c[0][i]=sw>1e-6f?r+(sr*inv-r)*(1-hold):r;
            out.c[1][i]=sw>1e-6f?g+(sg*inv-g)*(1-hold):g;
            out.c[2][i]=sw>1e-6f?b+(sb*inv-b)*(1-hold):b;
        }
    });
    p=std::move(out);
}

// Screentone: dots are small dark islands, lines are long ones. Blur the dotted areas, leave the lines.
std::vector<float> descreen(Paint& p,float amount) {
    const int w=p.w,h=p.h; const size_t count=size_t(w)*h;
    std::vector<float> light(count),around;
    for(size_t i=0;i<count;++i) light[i]=.299f*p.c[0][i]+.587f*p.c[1][i]+.114f*p.c[2][i];
    around=light; const int reach=std::max(3,w/220); blur(around,w,h,reach,2);
    std::vector<float> dark(count),lines(count,0.f),dots(count,0.f);
    for(size_t i=0;i<count;++i) dark[i]=light[i]<around[i]-14?1.f:0.f;
    // Walk each dark island: anything longer than a few dot widths is a drawn line.
    const int longEnough=std::max(10,w/90);
    std::vector<uint8_t> seen(count,0); std::vector<int> stack,members;
    for(size_t start=0;start<count;++start) {
        if(seen[start] || dark[start]<.5f) continue;
        stack.assign(1,int(start)); members.clear(); seen[start]=1;
        int x0=w,x1=0,y0=h,y1=0;
        while(!stack.empty()) {
            const int i=stack.back(); stack.pop_back(); members.push_back(i);
            const int x=i%w, y=i/w; x0=std::min(x0,x); x1=std::max(x1,x); y0=std::min(y0,y); y1=std::max(y1,y);
            for(int ny=std::max(0,y-1);ny<=std::min(h-1,y+1);++ny) for(int nx=std::max(0,x-1);nx<=std::min(w-1,x+1);++nx) {
                const int n=ny*w+nx; if(!seen[n] && dark[n]>.5f) {seen[n]=1; stack.push_back(n);}
            }
        }
        const bool line=std::max(x1-x0,y1-y0)>=longEnough;
        for(int i:members) (line?lines:dots)[i]=1;
    }
    // Where dots crowd together there is tone; one stray dot is not tone.
    blur(dots,w,h,reach*2,2); spread(lines,w,h,1); blur(lines,w,h,1,1);
    const int radius=std::max(1,int(std::lround(reach*(.5f+amount*1.5f))));
    std::vector<float> tone(count);
    for(size_t i=0;i<count;++i) tone[i]=smooth(.04f,.14f,dots[i])*(1-std::min(1.f,lines[i]))*std::min(1.f,amount*2.5f);
    for(auto& plane:p.c) {
        std::vector<float> soft=plane; blur(soft,w,h,radius,3);
        for(size_t i=0;i<count;++i) plane[i]+=(soft[i]-plane[i])*tone[i];
    }
    return tone;
}

// A halo is a rim of leftover background (green screen, white paper) just inside the matte. Find its colour
// on the outermost ring, then eat inwards from the edge for as long as the pixels still match it.
void halo(const Paint& p,std::vector<float>& alpha,int mode,PF_Pixel picked,int reach) {
    if(mode==HaloOff || reach<=0) return;
    const int w=p.w,h=p.h; const size_t count=size_t(w)*h;
    auto open=[&](int x,int y){return x<0||y<0||x>=w||y>=h?false:alpha[size_t(y)*w+x]<.5f;};
    std::vector<int> ring;
    for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
        if(alpha[size_t(y)*w+x]<.5f) continue;
        if(open(x-1,y)||open(x+1,y)||open(x,y-1)||open(x,y+1)) ring.push_back(y*w+x);
    }
    if(ring.size()<32) return;
    float key[3]={float(picked.red),float(picked.green),float(picked.blue)};
    if(mode==HaloAuto) {
        // Median colour of the ring. It only counts as a halo when most of the ring agrees on it and it is
        // bright or strongly coloured: a dark ring is the character's own outline and must stay.
        for(int c=0;c<3;++c) {
            int histogram[256]={}; for(int i:ring) ++histogram[int(p.c[c][i])&255];
            size_t seen=0; int v=0; for(;v<255;++v) {seen+=histogram[v]; if(seen*2>=ring.size()) break;}
            key[c]=float(v);
        }
        size_t agree=0;
        for(int i:ring) {
            const float dr=p.c[0][i]-key[0], dg=p.c[1][i]-key[1], db=p.c[2][i]-key[2];
            agree+=(dr*dr+dg*dg+db*db)<3*48*48;
        }
        const float hi=std::max({key[0],key[1],key[2]}), lo=std::min({key[0],key[1],key[2]});
        const float light=.299f*key[0]+.587f*key[1]+.114f*key[2];
        const bool vivid=hi>90 && (hi-lo)>.5f*hi, bright=light>150;
        if(agree*2<ring.size() || !(vivid || bright)) return;
    }
    auto apart=[&](int i) {
        const float dr=p.c[0][i]-key[0], dg=p.c[1][i]-key[1], db=p.c[2][i]-key[2];
        return std::sqrt((dr*dr+dg*dg+db*db)/3);
    };
    std::vector<int> next,eaten; std::vector<float> before;
    for(int pass=0;pass<reach && !ring.empty();++pass) {
        next.clear();
        for(int i:ring) if(alpha[i]>=.5f && apart(i)<52) {eaten.push_back(i); before.push_back(alpha[i]); alpha[i]=0;}
        for(int i:ring) {
            if(alpha[i]>=.5f) continue;
            const int x=i%w, y=i/w; const int around[4]={x>0?i-1:-1, x<w-1?i+1:-1, y>0?i-w:-1, y<h-1?i+w:-1};
            for(int n:around) if(n>=0 && alpha[n]>=.5f) next.push_back(n);
        }
        std::sort(next.begin(),next.end()); next.erase(std::unique(next.begin(),next.end()),next.end());
        ring.swap(next);
    }
    // A halo is thin: it ends at the character within reach. Where the search was still matching when it ran
    // out of reach, that is a flat area of the character in the halo's colour (a white hat, an eye): give it back.
    std::vector<int> back(count,0); std::vector<int> wave,more;
    for(int i:ring) if(alpha[i]>=.5f && apart(i)<52) wave.push_back(i);
    for(int step=1;step<=reach+2 && !wave.empty();++step) {
        more.clear();
        for(int i:wave) {
            const int x=i%w, y=i/w;
            for(int ny=std::max(0,y-1);ny<=std::min(h-1,y+1);++ny) for(int nx=std::max(0,x-1);nx<=std::min(w-1,x+1);++nx) {
                const int n=ny*w+nx; if(!back[n]) {back[n]=1; more.push_back(n);}
            }
        }
        wave.swap(more);
    }
    for(size_t k=0;k<eaten.size();++k) if(back[eaten[k]]) alpha[eaten[k]]=before[k];
    // The last ring is part halo, part character (blended by the source's own anti-aliasing): fade by likeness.
    for(int i:ring) if(alpha[i]>=.5f && !back[i]) alpha[i]*=smooth(30.f,80.f,apart(i));
}

void render(PF_InData*,PF_ParamDef* params[],const Img& src,const Img& dst) {
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h); const size_t count=size_t(w)*h;
    if(w<4 || h<4) {copy(src,dst); return;}
    const int view=choice(params,View), subject=choice(params,Subject);

    // ---- matte ----
    std::vector<float> alpha(count);
    for(int y=0;y<h;++y) {const PF_Pixel* s=src.row(y); for(int x=0;x<w;++x) alpha[size_t(y)*w+x]=s[x].alpha/255.f;}
    if(subject==AIMatte) {
        auto matte=characterMatte(src);
        const float sx=float(matte->w)/src.w, sy=float(matte->h)/src.h;
        concurrency::parallel_for(0,h,[&](int y) {
            for(int x=0;x<w;++x) {
                const float m=sample(matte->v.data(),matte->w,matte->h,(x+.5f)*sx,(y+.5f)*sy);
                alpha[size_t(y)*w+x]*=smooth(.06f,.94f,m);
            }
        });
    }
    Paint paint; paint.size(w,h);
    concurrency::parallel_for(0,h,[&](int y) {
        const PF_Pixel* s=src.row(y);
        for(int x=0;x<w;++x) {const size_t i=size_t(y)*w+x; paint.c[0][i]=s[x].red; paint.c[1][i]=s[x].green; paint.c[2][i]=s[x].blue;}
    });
    bool cutOut=false;
    if(subject!=LeaveAlpha) for(size_t i=0;i<count && !cutOut;i+=7) cutOut=alpha[i]<.99f;
    if(cutOut) {
        const int specks=int(number(params,Specks)), holes=int(number(params,Holes));
        islands(alpha,w,h,true,specks*specks,0.f);
        islands(alpha,w,h,false,holes*holes,1.f);
        halo(paint,alpha,choice(params,Halo),params[HaloColor]->u.cd.value,int(number(params,HaloReach)));
    }
    const std::vector<float> rawAlpha=alpha;
    if(cutOut) {
        const float choke=number(params,Choke); const int whole=int(choke); const float part=choke-whole;
        if(choke>0) {
            // Choke eats leftover background on the rim, never the drawn outline: dark ink holds its ground.
            std::vector<float> tight=alpha; spread(tight,w,h,-whole);
            if(part>0) {std::vector<float> more=tight; spread(more,w,h,-1); for(size_t i=0;i<count;++i) tight[i]+=(more[i]-tight[i])*part;}
            for(size_t i=0;i<count;++i) {
                const float light=.299f*paint.c[0][i]+.587f*paint.c[1][i]+.114f*paint.c[2][i];
                alpha[i]=tight[i]+(alpha[i]-tight[i])*(1-smooth(60.f,120.f,light));
            }
        }
        const float soft=number(params,EdgeSmooth);
        if(soft>0) {
            // Blur away the stair-steps, then pull the ramp back to about a pixel and a half wide.
            const int radius=std::max(1,int(std::lround(soft)));
            blur(alpha,w,h,radius,2);
            const float half=std::min(.5f,.75f/(radius+.5f));
            for(float& a:alpha) a=smooth(.5f-half,.5f+half,a);
        }
    }

    // ---- paint ----
    const float defringe=number(params,Defringe)*.01f;
    if(cutOut && defringe>0) {
        // Colour from safely inside the character, carried out over the edge pixels that picked up background.
        std::vector<float> inside(count);
        for(size_t i=0;i<count;++i) inside[i]=smooth(.9f,1.f,rawAlpha[i]);
        std::vector<float> reach=inside; const int radius=2;
        blur(reach,w,h,radius,2);
        for(auto& plane:paint.c) {
            std::vector<float> carried(count);
            for(size_t i=0;i<count;++i) carried[i]=plane[i]*inside[i];
            blur(carried,w,h,radius,2);
            for(size_t i=0;i<count;++i) {
                const float t=defringe*(1-inside[i])*smooth(.02f,.1f,reach[i]);
                plane[i]+=(carried[i]/std::max(reach[i],1e-4f)-plane[i])*t;
            }
        }
    }

    // ---- lines ----
    const float reInk=number(params,ReInk)*.01f;
    std::vector<float> ink;
    if(reInk>0 || view==ShowLines) {
        auto lines=lineMap(src);
        ink.resize(count);
        const float sx=float(lines->w)/src.w, sy=float(lines->h)/src.h;
        concurrency::parallel_for(0,h,[&](int y) {
            for(int x=0;x<w;++x) ink[size_t(y)*w+x]=smooth(.12f,.7f,sample(lines->v.data(),lines->w,lines->h,(x+.5f)*sx,(y+.5f)*sy));
        });
        const float weight=number(params,LineWeight); const int whole=int(std::floor(std::fabs(weight)));
        const float part=std::fabs(weight)-whole; const int sign=weight<0?-1:1;
        spread(ink,w,h,sign*whole);
        if(part>0) {std::vector<float> more=ink; spread(more,w,h,sign); for(size_t i=0;i<count;++i) ink[i]+=(more[i]-ink[i])*part;}
    }

    const float denoise=number(params,Denoise)*.01f, flatten=number(params,Flatten)*.01f, screen=number(params,Descreen)*.01f;
    if(screen>0) {
        // The line network inks every dot; where the tone was lifted those are not lines any more.
        const std::vector<float> tone=descreen(paint,screen);
        if(!ink.empty()) for(size_t i=0;i<count;++i) ink[i]*=1-tone[i];
    }
    if(denoise>0 || flatten>0) {
        float sigma=3+18*denoise+34*flatten;
        const int levels=2+(flatten>0)+(flatten>.5f);
        const std::vector<float>* keep=ink.empty()?nullptr:&ink;
        for(int level=0;level<levels;++level) {evenOut(paint,alpha,keep,1<<level,sigma); sigma*=.75f;}
    }

    if(reInk>0) {
        const bool own=ticked(params,OwnColour); const PF_Pixel inkColour=params[InkColor]->u.cd.value;
        const float target[3]={float(inkColour.red),float(inkColour.green),float(inkColour.blue)};
        for(int c=0;c<3;++c) for(size_t i=0;i<count;++i) {
            const float k=ink[i]*reInk, to=own?paint.c[c][i]*.22f:target[c];
            paint.c[c][i]+=(to-paint.c[c][i])*k;
        }
    }

    // ---- finish ----
    const float sharpen=number(params,Sharpen)*.012f;
    if(sharpen>0) for(auto& plane:paint.c) {
        std::vector<float> soft=plane; blur(soft,w,h,1,2);
        for(size_t i=0;i<count;++i) plane[i]=std::clamp(plane[i]+(plane[i]-soft[i])*sharpen,0.f,255.f);
    }
    const float white=255-number(params,WhiteClean)*.9f, black=number(params,BlackClean)*.7f;
    const float pop=1+number(params,Pop)*.006f, range=255/std::max(8.f,white-black);
    const float splitX=number(params,SplitAt)*.01f*w;

    concurrency::parallel_for(0,h,[&](int y) {
        const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
        for(int x=0;x<w;++x) {
            const size_t i=size_t(y)*w+x;
            if(view==Split && x<splitX) {d[x]=s[x]; if(std::fabs(x-splitX)<1.5f) {d[x].red=d[x].green=d[x].blue=255; d[x].alpha=255;} continue;}
            if(view==ShowMatte) {d[x].red=d[x].green=d[x].blue=byte(255*alpha[i]); d[x].alpha=255; continue;}
            if(view==ShowLines) {d[x].red=d[x].green=d[x].blue=byte(255*(1-ink[i])); d[x].alpha=255; continue;}
            float r=(paint.c[0][i]-black)*range, g=(paint.c[1][i]-black)*range, b=(paint.c[2][i]-black)*range;
            if(pop!=1) {const float light=.299f*r+.587f*g+.114f*b; r=light+(r-light)*pop; g=light+(g-light)*pop; b=light+(b-light)*pop;}
            d[x].red=byte(r); d[x].green=byte(g); d[x].blue=byte(b); d[x].alpha=byte(255*alpha[i]);
        }
    });
}
void release() {mattes.clear(); inks.clear(); matteModel=Model(); lineModel=Model();}
const Plugin plugin{"ZT Panel Cleaner","Cleans a cut-out character or a manga / anime panel: tidy edge, no colour fringe, flat paint, fresh ink lines.",
                    BUILD_VERSION,0,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
