// ZT AI Matte - cuts anime characters out of their background with the ISNet anime segmentation
// network (SkyTNT anime-segmentation, Apache-2.0). No green screen, no rotoscoping.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/depth.h"
#include "zt_ai/detect.h"
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 3

namespace {
using namespace ztai;
// Append only: old projects keep their values by position.
enum {Input, View, EdgeTopic, ClipBackground, ClipSubject, Grow, Soften, EdgeEnd,
      LookTopic, TintColor, TintAmount, BackdropColor, LookEnd, Fallback,
      SmartTopic, SnapEdges, EdgeDetail, CleanColour, FillHoles, DropHaze, Steady, SmartEnd, Count};
enum {CutOut=1, BackgroundOnly, ShowMatte, Tinted, OnColor};

struct Matte {int w=0,h=0; std::vector<float> v;};
Model model;
Cache<Matte> cache(16), fallbacks(8);
Depth depth;

// For frames the character network draws a blank on (manga panels, props, backgrounds): whatever stands
// nearest the camera, cut along the picture's own edges.
std::shared_ptr<Matte> nearest(const Img& src) {
    const uint64_t key=fingerprint(src,0x4E454152u);
    if(auto hit=fallbacks.find(key)) return hit;
    auto map=depth.get(src,518);
    const int w=std::min(src.w,1024), h=std::max(1,int(std::lround(double(src.h)*w/src.w)));
    std::vector<float> nearness=fit(*map,w,h);
    // Otsu: the depth that best splits the frame into a near and a far group.
    double histogram[64]={}; for(float d:nearness) histogram[std::min(63,int(d*64))]+=1;
    double total=double(nearness.size()), sumAll=0; for(int i=0;i<64;++i) sumAll+=i*histogram[i];
    double below=0,sumBelow=0,best=-1,apart=0; int split=32;
    for(int i=0;i<63;++i) {
        below+=histogram[i]; sumBelow+=i*histogram[i];
        if(below<1 || total-below<1) continue;
        const double a=sumBelow/below, b=(sumAll-sumBelow)/(total-below), score=below*(total-below)*(a-b)*(a-b);
        if(score>best) {best=score; split=i+1; apart=(b-a)/64;}
    }
    // One thing fills the frame (a face in close-up): there is no nearer and farther group, so keep all of it.
    const float cut=apart<.22?-1.f:split/64.f;
    // Guided filter against the picture, so the cut follows drawn edges and not the soft depth map.
    Planes rgb=toPlanes(src,w,h); const size_t count=size_t(w)*h;
    std::vector<float> I(count),P(count),II(count),IP(count);
    for(size_t i=0;i<count;++i) {
        I[i]=.299f*rgb.plane(0)[i]+.587f*rgb.plane(1)[i]+.114f*rgb.plane(2)[i];
        P[i]=smooth(cut-.08f,cut+.08f,nearness[i]); II[i]=I[i]*I[i]; IP[i]=I[i]*P[i];
    }
    const int radius=std::max(2,w/160);
    blur(I,w,h,radius,1); blur(P,w,h,radius,1); blur(II,w,h,radius,1); blur(IP,w,h,radius,1);
    std::vector<float> A(count),B(count);
    for(size_t i=0;i<count;++i) {A[i]=(IP[i]-I[i]*P[i])/(II[i]-I[i]*I[i]+2e-3f); B[i]=P[i]-A[i]*I[i];}
    blur(A,w,h,radius,1); blur(B,w,h,radius,1);
    Matte matte; matte.w=w; matte.h=h; matte.v.resize(count);
    for(size_t i=0;i<count;++i) {
        const float light=.299f*rgb.plane(0)[i]+.587f*rgb.plane(1)[i]+.114f*rgb.plane(2)[i];
        matte.v[i]=smooth(.25f,.75f,A[i]*light+B[i]);
    }
    return fallbacks.put(key,std::move(matte));
}

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",5,"Cut Out Character|Background Only|Show Matte|Tint Check|Character on Colour",1,View);
    p.topic("Matte Edge",EdgeTopic,true);
    p.slider("Clip Background",0,100,12,ClipBackground);
    p.slider("Clip Character",0,100,12,ClipSubject);
    p.slider("Grow / Shrink (px)",-40,40,0,Grow);
    p.slider("Soften (px)",0,40,0,Soften);
    p.end(EdgeEnd);
    p.topic("Look",LookTopic);
    p.color("Tint Colour",255,40,90,TintColor);
    p.slider("Tint Amount",0,100,55,TintAmount,PF_Precision_INTEGER);
    p.color("Backdrop Colour",20,200,80,BackdropColor);
    p.end(LookEnd);
    p.menu("If No Character Found",2,"Cut Out Nearest Thing (Depth)|Leave Empty",1,Fallback);
    p.topic("Smart Edges",SmartTopic,true);
    p.box("Snap To Drawn Edges",true,SnapEdges);
    p.slider("Edge Detail",0,100,50,EdgeDetail,PF_Precision_INTEGER);
    p.slider("Clean Edge Colour (%)",0,100,100,CleanColour,PF_Precision_INTEGER);
    p.box("Fill Holes In Body",true,FillHoles);
    p.box("Remove Loose Haze",true,DropHaze);
    p.slider("Steady Edges (frames)",0,3,1,Steady,PF_Precision_INTEGER);
    p.end(SmartEnd);
    out_data->num_params=Count;
    return p.err;
}

std::shared_ptr<Matte> analyse(const Img& src) {
    const uint64_t key=fingerprint(src);
    if(auto hit=cache.find(key)) return hit;
    if(!model) model.load(runtime(),L"isnetis.onnx");
    // The network wants 1024 x 1024: fit the frame inside, centred, black bars around it.
    constexpr int side=1024;
    const double scale=double(side)/std::max(src.w,src.h);
    const int w=std::clamp(int(std::lround(src.w*scale)),1,side), h=std::clamp(int(std::lround(src.h*scale)),1,side);
    const int left=(side-w)/2, top=(side-h)/2;
    Planes fitted=toPlanes(src,w,h), input(3,side,side);
    for(int c=0;c<3;++c) for(int y=0;y<h;++y)
        std::memcpy(input.plane(c)+size_t(y+top)*side+left,fitted.plane(c)+size_t(y)*w,size_t(w)*sizeof(float));
    Planes out=model.run(input);
    if(out.w!=side || out.h!=side) throw std::runtime_error("Unexpected matte size.");
    Matte matte; matte.w=w; matte.h=h; matte.v.resize(size_t(w)*h);
    for(int y=0;y<h;++y) for(int x=0;x<w;++x)
        matte.v[size_t(y)*w+x]=std::clamp(out.plane(0)[size_t(y+top)*side+x+left],0.f,1.f);
    return cache.put(key,std::move(matte));
}

// ---- Fast helpers -------------------------------------------------------------------------------
// One-pass box mean that walks memory in order (rows, then strips of columns with running sums), so it
// costs the same at any radius and stays in cache. The framework blur walks columns one at a time.
void boxMean(std::vector<float>& map,int w,int h,int r) {
    if(r<1 || w<2 || h<2) return;
    std::vector<float> tmp(map.size());
    concurrency::parallel_for(0,h,[&](int y) {
        const float* s=map.data()+size_t(y)*w; float* d=tmp.data()+size_t(y)*w;
        double sum=0; int count=0;
        for(int x=0;x<=std::min(r,w-1);++x) {sum+=s[x];++count;}
        for(int x=0;x<w;++x) {
            d[x]=float(sum/count);
            if(x+r+1<w) {sum+=s[x+r+1];++count;}
            if(x-r>=0) {sum-=s[x-r];--count;}
        }
    });
    constexpr int strip=64;
    concurrency::parallel_for(0,(w+strip-1)/strip,[&](int part) {
        const int x0=part*strip, x1=std::min(w,x0+strip), n=x1-x0;
        std::vector<double> sum(n,0.0); int count=0;
        for(int y=0;y<=std::min(r,h-1);++y) {const float* s=tmp.data()+size_t(y)*w+x0; for(int i=0;i<n;++i) sum[i]+=s[i]; ++count;}
        for(int y=0;y<h;++y) {
            float* d=map.data()+size_t(y)*w+x0;
            for(int i=0;i<n;++i) d[i]=float(sum[i]/count);
            if(y+r+1<h) {const float* s=tmp.data()+size_t(y+r+1)*w+x0; for(int i=0;i<n;++i) sum[i]+=s[i]; ++count;}
            if(y-r>=0) {const float* s=tmp.data()+size_t(y-r)*w+x0; for(int i=0;i<n;++i) sum[i]-=s[i]; --count;}
        }
    });
}

// Grow (radius>0) or shrink (radius<0) a 0/1 map by a square, through the box mean: any set pixel in
// reach sets it (grow), any unset pixel in reach clears it (shrink).
void grow(std::vector<float>& map,int w,int h,int radius) {
    if(!radius) return;
    boxMean(map,w,h,std::abs(radius));
    const float edge=.5f/float((2*std::abs(radius)+1)*(2*std::abs(radius)+1));
    for(float& v:map) v=radius>0?(v>edge?1.f:0.f):(v>1-edge?1.f:0.f);
}

// Fill every pixel with the colour of the nearest pixels where `keep` is set, by averaging down a
// pyramid (keeping only kept pixels) and filling the gaps back up from coarser levels. Linear time.
Planes pushColour(const Planes& rgb,const std::vector<float>& keep,int w,int h) {
    struct Level {int w,h; std::vector<float> c[3], k;};
    std::vector<Level> levels(1);
    Level& top=levels[0]; top.w=w; top.h=h; top.k=keep;
    const size_t n=size_t(w)*h;
    for(int c=0;c<3;++c) {top.c[c].resize(n); for(size_t i=0;i<n;++i) top.c[c][i]=rgb.v[c*n+i]*keep[i];}
    while(levels.back().w>1 || levels.back().h>1) {
        const Level& a=levels.back(); Level b; b.w=std::max(1,(a.w+1)/2); b.h=std::max(1,(a.h+1)/2);
        const size_t m=size_t(b.w)*b.h; b.k.assign(m,0.f); for(auto& c:b.c) c.assign(m,0.f);
        concurrency::parallel_for(0,b.h,[&](int by) {
            for(int y=by*2;y<std::min(a.h,by*2+2);++y) for(int x=0;x<a.w;++x) {
                const size_t i=size_t(y)*a.w+x, j=size_t(by)*b.w+x/2;
                b.k[j]+=a.k[i]; for(int c=0;c<3;++c) b.c[c][j]+=a.c[c][i];
            }
        });
        levels.push_back(std::move(b));
    }
    // Normalise every level to colours (sum / weight), then fill from coarse to fine.
    for(auto& L:levels) for(size_t i=0;i<L.k.size();++i) if(L.k[i]>0) for(int c=0;c<3;++c) L.c[c][i]/=L.k[i];
    for(int l=int(levels.size())-2;l>=0;--l) {
        Level& a=levels[l]; const Level& b=levels[l+1];
        concurrency::parallel_for(0,a.h,[&](int y) {
            for(int x=0;x<a.w;++x) {
                const size_t i=size_t(y)*a.w+x; const float k=std::min(1.f,a.k[i]);
                if(k>=1) continue;
                for(int c=0;c<3;++c) {
                    const float coarse=sample(b.c[c].data(),b.w,b.h,(x+.5f)*.5f,(y+.5f)*.5f);
                    a.c[c][i]=a.c[c][i]*k+coarse*(1-k);
                }
                a.k[i]=1;
            }
        });
    }
    Planes out(3,h,w);
    for(int c=0;c<3;++c) std::memcpy(out.v.data()+c*n,levels[0].c[c].data(),n*sizeof(float));
    return out;
}

// ---- Understanding the figure, not just the frame ------------------------------------------------

// Grey the network gives far from any part it is sure of is not the character: speed lines, smoke, a
// glow behind it. Grey is kept only within reach of a confident body part (hair tips, a hand in blur).
void dropHaze(Matte& m) {
    const size_t n=m.v.size(); std::vector<float> reach(n);
    for(size_t i=0;i<n;++i) reach[i]=m.v[i]>.7f?1.f:0.f;
    grow(reach,m.w,m.h,std::max(2,m.w*12/1000));
    boxMean(reach,m.w,m.h,std::max(1,m.w*6/1000)); boxMean(reach,m.w,m.h,std::max(1,m.w*6/1000));
    for(size_t i=0;i<n;++i) m.v[i]*=std::min(1.f,reach[i]*1.5f);
}

// The network sometimes leaves grey holes in a coat or a sleeve. Close the confident body like a rubber
// band (grow it, shrink it back) and fill the grey that sits inside. Background seen through a real gap
// (between an arm and the body) is near 0 there and stays out.
void fillHoles(Matte& m) {
    const size_t n=m.v.size(); std::vector<float> body(n);
    for(size_t i=0;i<n;++i) body[i]=m.v[i]>.7f?1.f:0.f;
    const int r=std::max(2,m.w*10/1000);
    grow(body,m.w,m.h,r); grow(body,m.w,m.h,-r);
    for(size_t i=0;i<n;++i) m.v[i]=std::max(m.v[i],body[i]*std::clamp((m.v[i]-.15f)/.3f,0.f,1.f));
}

// Edges chatter because each frame is judged alone. Where the picture did not change between this frame
// and a neighbour (a held background, a body part that is still), their mattes are averaged; where it
// moved, this frame's answer stands, so nothing lags behind the drawing. A cut changes every pixel, so
// nothing is ever averaged across one.
void steady(PF_InData* in,const Img& src,Matte& m,int frames) {
    if(frames<1 || !in) return;
    // The change test runs on a half-size copy: whether a patch moved does not need every pixel.
    const int gw=std::max(1,m.w/2), gh=std::max(1,m.h/2); const size_t gn=size_t(gw)*gh;
    const Planes here=toPlanes(src,gw,gh);
    const size_t n=m.v.size();
    std::vector<float> sum=m.v, weight(n,1.f), still(gn);
    // Walk outward on each side and stop at the first cut, so nothing from another shot is ever used.
    for(int side=-1;side<=1;side+=2) for(int step=1;step<=frames;++step) {
        const int k=side*step;
        const A_long when=frameAway(in,k); if(when<0) break;
        Neighbour other(in,when); if(!other.fits(src)) break;
        const Img img=other.image();
        const Planes there=toPlanes(img,gw,gh);
        double change=0;
        for(size_t i=0;i<gn;++i) {
            float d=0; for(int c=0;c<3;++c) d=std::max(d,std::abs(here.v[c*gn+i]-there.v[c*gn+i]));
            still[i]=std::clamp(1.f-d/.08f,0.f,1.f); change+=d;
        }
        if(change/double(gn)>.38) break;  // a cut or a flash frame (moves measured .01-.31, cuts .41-.76)
        auto theirs=analyse(img);
        if(theirs->w!=m.w || theirs->h!=m.h) break;
        const float trust=.8f/float(std::abs(k));
        concurrency::parallel_for(0,m.h,[&](int y) {
            for(int x=0;x<m.w;++x) {
                const size_t i=size_t(y)*m.w+x;
                const float w=still[size_t(std::min(gh-1,y/2))*gw+std::min(gw-1,x/2)]*trust;
                sum[i]+=theirs->v[i]*w; weight[i]+=w;
            }
        });
    }
    for(size_t i=0;i<n;++i) m.v[i]=sum[i]/weight[i];
}

// Snap the soft network edge onto the drawn edge. A guided filter fits matte = a * picture + b in every
// small window, so the edge lands where the colour really changes (the outer side of the ink line)
// instead of a blur beside it. Run per colour channel and averaged, so a red coat on a brown wall still
// separates by hue. Only the grey band is touched; solid inside and solid outside stay as they were.
// Box mean of one small tile, single-threaded (the tiles themselves run in parallel).
void tileMean(float* map,float* tmp,int w,int h,int r) {
    for(int y=0;y<h;++y) {
        const float* s=map+size_t(y)*w; float* d=tmp+size_t(y)*w; float sum=0; int count=0;
        for(int x=0;x<=std::min(r,w-1);++x) {sum+=s[x];++count;}
        for(int x=0;x<w;++x) {d[x]=sum/count; if(x+r+1<w) {sum+=s[x+r+1];++count;} if(x-r>=0) {sum-=s[x-r];--count;}}
    }
    for(int x=0;x<w;++x) {
        float sum=0; int count=0;
        for(int y=0;y<=std::min(r,h-1);++y) {sum+=tmp[size_t(y)*w+x];++count;}
        for(int y=0;y<h;++y) {
            map[size_t(y)*w+x]=sum/count;
            if(y+r+1<h) {sum+=tmp[size_t(y+r+1)*w+x];++count;}
            if(y-r>=0) {sum-=tmp[size_t(y-r)*w+x];--count;}
        }
    }
}

void snap(const Img& src,std::vector<float>& a,int r,float eps) {
    const int W=src.w,H=src.h;
    // Only 48-pixel tiles that hold part of the grey band are worked on; most of a frame is solid.
    constexpr int T=48; const int tx=(W+T-1)/T, ty=(H+T-1)/T;
    std::vector<int> tiles;
    for(int j=0;j<ty;++j) for(int i=0;i<tx;++i) {
        bool grey=false;
        for(int y=j*T;y<std::min(H,j*T+T) && !grey;++y) for(int x=i*T;x<std::min(W,i*T+T);++x) {
            const float v=a[size_t(y)*W+x]; if(v>.01f && v<.99f) {grey=true; break;}
        }
        if(grey) tiles.push_back(j*tx+i);
    }
    const std::vector<float> before=a;
    const int pad=2*r+2;
    concurrency::parallel_for(size_t(0),tiles.size(),[&](size_t t) {
        const int i=tiles[t]%tx, j=tiles[t]/tx;
        const int x0=std::max(0,i*T-pad), y0=std::max(0,j*T-pad), x1=std::min(W,i*T+T+pad), y1=std::min(H,j*T+T+pad);
        const int w=x1-x0, h=y1-y0; const size_t n=size_t(w)*h;
        std::vector<float> p(n), P(n), I(n), II(n), IP(n), plain(n), out(n,0.f), tmp(n), sure(n,0.f);
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) p[size_t(y)*w+x]=before[size_t(y+y0)*W+x+x0];
        P=p; tileMean(P.data(),tmp.data(),w,h,r);
        for(int c=0;c<3;++c) {
            for(int y=0;y<h;++y) {
                const PF_Pixel* s=src.row(y+y0)+x0;
                for(int x=0;x<w;++x) {
                    const size_t k=size_t(y)*w+x;
                    const float v=(c==0?s[x].red:c==1?s[x].green:s[x].blue)/255.f;
                    plain[k]=I[k]=v; II[k]=v*v; IP[k]=v*p[k];
                }
            }
            tileMean(I.data(),tmp.data(),w,h,r); tileMean(II.data(),tmp.data(),w,h,r); tileMean(IP.data(),tmp.data(),w,h,r);
            for(size_t k=0;k<n;++k) {
                const float variance=std::max(0.f,II[k]-I[k]*I[k]);
                sure[k]=std::max(sure[k],variance/(variance+eps));   // how much this window has an edge to follow
                const float g=(IP[k]-I[k]*P[k])/(variance+eps);
                II[k]=g; IP[k]=P[k]-g*I[k];
            }
            tileMean(II.data(),tmp.data(),w,h,r); tileMean(IP.data(),tmp.data(),w,h,r);
            for(size_t k=0;k<n;++k) out[k]+=(II[k]*plain[k]+IP[k])/3.f;
        }
        // Where the picture has no edge to follow (dark hair on a dark wood), the filter would only blur
        // the network's edge, so keep the network's answer there.
        tileMean(sure.data(),tmp.data(),w,h,r);
        for(size_t k=0;k<n;++k) out[k]=out[k]*sure[k]+p[k]*(1-sure[k]);
        // Write back only this tile's own pixels, and only near grey ones.
        for(int y=j*T;y<std::min(H,j*T+T);++y) for(int x=i*T;x<std::min(W,i*T+T);++x) {
            bool near=false;
            for(int yy=std::max(0,y-r-1);yy<=std::min(H-1,y+r+1) && !near;yy+=std::max(1,r)) 
                for(int xx=std::max(0,x-r-1);xx<=std::min(W-1,x+r+1);xx+=std::max(1,r)) {
                    const float v=before[size_t(yy)*W+xx]; if(v>.01f && v<.99f) {near=true; break;}
                }
            if(near) a[size_t(y)*W+x]=std::clamp((out[size_t(y-y0)*w+x-x0]-.1f)/.8f,0.f,1.f);
        }
    });
}

void render(PF_InData* in_data,PF_ParamDef* params[],const Img& src,const Img& dst) {
    auto base=analyse(src);
    bool fellBack=false;
    if(choice(params,Fallback)==1) {
        // Only a confident answer counts: a faint grey haze means the network did not recognise a character.
        size_t sure=0; for(float v:base->v) sure+=v>.6f;
        if(double(sure)<.01*double(base->v.size())) {base=nearest(src); fellBack=true;}
    }
    Matte matte=*base;
    if(!fellBack) {
        if(ticked(params,DropHaze)) dropHaze(matte);
        if(ticked(params,FillHoles)) fillHoles(matte);
        steady(in_data,src,matte,int(number(params,Steady)+.5f));
    }
    const float toMatte=float(matte.w)/src.w;
    spread(matte.v,matte.w,matte.h,int(std::lround(number(params,Grow)*toMatte)));
    blur(matte.v,matte.w,matte.h,int(std::lround(number(params,Soften)*toMatte)));

    // Full-size matte, snapped to the drawing and clipped.
    const int W=std::min(src.w,dst.w), H=std::min(src.h,dst.h);
    const float sx=float(matte.w)/src.w, sy=float(matte.h)/src.h;
    std::vector<float> alpha(size_t(src.w)*src.h);
    concurrency::parallel_for(0,src.h,[&](int y) {
        for(int x=0;x<src.w;++x) alpha[size_t(y)*src.w+x]=sample(matte.v.data(),matte.w,matte.h,(x+.5f)*sx,(y+.5f)*sy);
    });
    if(ticked(params,SnapEdges) && number(params,Soften)<.5f) {
        const float detail=number(params,EdgeDetail)*.01f;
        const int r=std::max(1,int(std::lround(src.w/1000.0*(4.0-2.0*detail))));
        snap(src,alpha,r,float(std::pow(10.0,-1.5-2.0*detail)));
    }
    const float lo=number(params,ClipBackground)*.0049f, hi=1-number(params,ClipSubject)*.0049f;
    for(float& a:alpha) a=std::clamp((a-lo)/std::max(.02f,hi-lo),0.f,1.f);

    // Colour clean-up: what the character and the background look like on their own, at the matte's
    // size, so a cut-out edge carries no rim of the old background (and the background no rim of the
    // character).
    const int view=choice(params,View);
    const float clean=number(params,CleanColour)*.01f;
    const bool cleaning=clean>0 && (view==CutOut || view==OnColor || view==BackgroundOnly);
    Planes fore, back; std::vector<float> nearBody;
    if(cleaning) {
        const Planes rgb=toPlanes(src,matte.w,matte.h);
        const size_t n=matte.v.size(); std::vector<float> in(n), out(n);
        for(size_t i=0;i<n;++i) {in[i]=matte.v[i]>.95f?1.f:0.f; out[i]=matte.v[i]<.05f?1.f:0.f;}
        fore=pushColour(rgb,in,matte.w,matte.h); back=pushColour(rgb,out,matte.w,matte.h);
        // Only the rim right beside solid character is fringe. Faint stuff further out (smoke, a glow,
        // a motion smear) keeps its own colour; painting it with the body colour makes dark smudges.
        nearBody=in; grow(nearBody,matte.w,matte.h,std::max(2,matte.w*5/1000));
        boxMean(nearBody,matte.w,matte.h,std::max(1,matte.w*3/1000));
    }

    const PF_Pixel tint=params[TintColor]->u.cd.value, backdrop=params[BackdropColor]->u.cd.value;
    const float tintAmount=number(params,TintAmount)*.01f;
    concurrency::parallel_for(0,H,[&](int y) {
        const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
        for(int x=0;x<W;++x) {
            const float m=alpha[size_t(y)*src.w+x];
            PF_Pixel o=s[x];
            if(cleaning && m>.002f && m<.98f) {
                const float u=(x+.5f)*sx, v=(y+.5f)*sy;
                const size_t n=matte.v.size();
                float c[3]={s[x].red/255.f,s[x].green/255.f,s[x].blue/255.f}, f[3], b[3];
                for(int k=0;k<3;++k) {
                    f[k]=sample(fore.v.data()+k*n,matte.w,matte.h,u,v);
                    b[k]=sample(back.v.data()+k*n,matte.w,matte.h,u,v);
                }
                float fix[3];
                if(view==BackgroundOnly) {
                    // Solve picture = m*character + (1-m)*background for the background.
                    const float keep=std::clamp((.8f-m)/.5f,0.f,1.f);
                    for(int k=0;k<3;++k) {
                        const float solved=std::clamp((c[k]-m*f[k])/std::max(1e-3f,1-m),0.f,1.f);
                        fix[k]=solved*keep+b[k]*(1-keep);
                    }
                } else {
                    // ...and for the character. Where the matte is faint the solve is noisy, so lean on
                    // the pushed character colour instead.
                    const float keep=std::clamp((m-.2f)/.5f,0.f,1.f);
                    for(int k=0;k<3;++k) {
                        const float solved=std::clamp((c[k]-(1-m)*b[k])/std::max(1e-3f,m),0.f,1.f);
                        fix[k]=solved*keep+f[k]*(1-keep);
                    }
                }
                const float amount=clean*sample(nearBody.data(),matte.w,matte.h,u,v);
                o.red=byte(255*(c[0]+(fix[0]-c[0])*amount));
                o.green=byte(255*(c[1]+(fix[1]-c[1])*amount));
                o.blue=byte(255*(c[2]+(fix[2]-c[2])*amount));
            }
            switch(view) {
            case BackgroundOnly: o.alpha=byte(s[x].alpha*(1-m)); break;
            case ShowMatte: o.red=o.green=o.blue=byte(255*m); o.alpha=255; break;
            case Tinted: {
                float k=m*tintAmount;
                o.red=byte(o.red+(tint.red-o.red)*k); o.green=byte(o.green+(tint.green-o.green)*k); o.blue=byte(o.blue+(tint.blue-o.blue)*k);
                break;
            }
            case OnColor: {
                float k=m*s[x].alpha/255.f;
                o.red=byte(backdrop.red+(o.red-backdrop.red)*k); o.green=byte(backdrop.green+(o.green-backdrop.green)*k);
                o.blue=byte(backdrop.blue+(o.blue-backdrop.blue)*k); o.alpha=255;
                break;
            }
            default: o.alpha=byte(s[x].alpha*m); break;
            }
            d[x]=o;
        }
    });
}
void release() {cache.clear(); fallbacks.clear(); depth.reset(); model=Model();}
const Plugin plugin{"ZT Matte","Cuts anime characters out of the background with a neural matte. No green screen needed.",
                    BUILD_VERSION,PF_OutFlag_WIDE_TIME_INPUT,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
