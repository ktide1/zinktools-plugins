#pragma once
// Box detectors for anime frames (eyes, heads) shared by ZT Auto Eye Glow, ZT Face Follow and ZT Head Stick.
// The networks are YOLO exports from deepghs (https://huggingface.co/deepghs): one image in, a table of
// candidate boxes out. Results are remembered per frame, so a frame that was looked at once (as the current
// frame or as a neighbour of another frame) is never analysed twice.
#include "plugin.h"
#include <map>

namespace ztai {
struct Box {
    float x=0,y=0,w=0,h=0,score=0;            // left, top, size in frame pixels
    float cx() const {return x+w*.5f;}
    float cy() const {return y+h*.5f;}
};
inline float overlap(const Box& a,const Box& b) {
    const float x0=std::max(a.x,b.x), y0=std::max(a.y,b.y), x1=std::min(a.x+a.w,b.x+b.w), y1=std::min(a.y+a.h,b.y+b.h);
    const float inter=std::max(0.f,x1-x0)*std::max(0.f,y1-y0), all=a.w*a.h+b.w*b.h-inter;
    return all>0?inter/all:0.f;
}

// What one frame holds: its boxes, best first, and its colour make-up (to tell a cut from a move).
struct Seen {
    std::vector<Box> boxes;
    std::array<float,48> tone{};
};
// A hard cut between two frames: their colour make-up has little in common.
inline bool cutBetween(const Seen& a,const Seen& b) {
    float diff=0; for(size_t i=0;i<a.tone.size();++i) diff+=std::abs(a.tone[i]-b.tone[i]);
    return diff/6.f>.42f;
}

class Detector {
    Model model;
    const wchar_t* file;
    uint64_t seed;
    Cache<Seen> cache{96};
public:
    Detector(const wchar_t* modelFile,uint64_t cacheSeed):file(modelFile),seed(cacheSeed) {}
    void reset() {cache.clear(); model=Model();}
    // Every box scoring at least `floor` (keep it low: callers apply their own threshold on top).
    std::shared_ptr<Seen> find(const Img& image,float floor=.12f) {
        const uint64_t key=fingerprint(image,seed);
        if(auto hit=cache.find(key)) return hit;
        if(!model) model.load(runtime(),file);
        constexpr int side=640;
        const float k=float(side)/float(std::max(image.w,image.h));
        const int w=std::clamp(int(image.w*k+.5f),32,side), h=std::clamp(int(image.h*k+.5f),32,side);
        const int pw=(w+31)/32*32, ph=(h+31)/32*32;
        Planes fitted=toPlanes(image,w,h), input(3,ph,pw,114.f/255.f);
        for(int c=0;c<3;++c) for(int y=0;y<h;++y)
            std::memcpy(input.plane(c)+size_t(y)*pw,fitted.plane(c)+size_t(y)*w,size_t(w)*sizeof(float));
        Planes out=model.run(input);
        // Either [values x candidates] or [candidates x values]; values = centre x, centre y, width, height, scores.
        const bool valuesFirst=out.h<out.w;
        const int values=valuesFirst?out.h:out.w, count=valuesFirst?out.w:out.h;
        if(values<5) throw std::runtime_error("Unexpected detector output.");
        auto at=[&](int value,int i){return valuesFirst?out.v[size_t(value)*out.w+i]:out.v[size_t(i)*out.w+value];};
        std::vector<Box> found;
        const float sx=float(image.w)/w, sy=float(image.h)/h;
        for(int i=0;i<count;++i) {
            float score=0; for(int v=4;v<values;++v) score=std::max(score,at(v,i));
            if(score<floor) continue;
            Box b; b.w=at(2,i)*sx; b.h=at(3,i)*sy; b.x=at(0,i)*sx-b.w*.5f; b.y=at(1,i)*sy-b.h*.5f; b.score=score;
            if(b.w>=2 && b.h>=2) found.push_back(b);
        }
        std::sort(found.begin(),found.end(),[](const Box& a,const Box& b){return a.score>b.score;});
        std::vector<Box> kept;
        for(const Box& b:found) {
            bool fresh=true;
            for(const Box& k2:kept) if(overlap(b,k2)>.5f) {fresh=false; break;}
            if(fresh) kept.push_back(b);
            if(kept.size()>=64) break;
        }
        // Test hook (offline host only): ZT_AI_TEST_BOXES="x,y,w,h;..." in fractions of the frame adds boxes.
        if(const char* test=std::getenv("ZT_AI_TEST_BOXES")) {
            float bx,by,bw,bh; const char* q=test;
            while(std::sscanf(q,"%f,%f,%f,%f",&bx,&by,&bw,&bh)==4) {
                kept.push_back(Box{bx*image.w,by*image.h,bw*image.w,bh*image.h,.99f});
                q=std::strchr(q,';'); if(!q) break; ++q;
            }
        }
        Seen seen; seen.boxes=std::move(kept);
        int total=0; const int stride=std::max(2,std::max(image.w,image.h)/128);
        for(int y=0;y<image.h;y+=stride) {
            const PF_Pixel* r=image.row(y);
            for(int x=0;x<image.w;x+=stride,++total) {seen.tone[r[x].red/16]+=1; seen.tone[16+r[x].green/16]+=1; seen.tone[32+r[x].blue/16]+=1;}
        }
        if(total) for(float& t:seen.tone) t/=float(total);
        return cache.put(key,std::move(seen));
    }
};

// The effect's own input at another time. Handed back when the object goes away.
class Neighbour {
    PF_InData* in; PF_ParamDef def{}; bool taken=false;
public:
    Neighbour(PF_InData* in_data,A_long time):in(in_data) {
        taken=PF_CHECKOUT_PARAM(in_data,0,time,in_data->time_step,in_data->time_scale,&def)==PF_Err_NONE;
    }
    ~Neighbour() {if(taken) PF_CHECKIN_PARAM(in,&def);}
    Neighbour(const Neighbour&)=delete; Neighbour& operator=(const Neighbour&)=delete;
    // False outside the layer's in and out points, and when the host hands back a different size.
    bool fits(const Img& like) const {return taken && def.u.ld.data && def.u.ld.width==like.w && def.u.ld.height==like.h;}
    Img image() {Img i; i.init(&def.u.ld); return i;}
};
// Time of the frame `frames` away from the current one, or -1 before the start of the layer.
inline A_long frameAway(const PF_InData* in,int frames) {
    const A_long step=in->time_step?in->time_step:1;
    const double t=double(in->current_time)+double(frames)*double(step);
    if(t<0 || (in->total_time>0 && t>=double(in->total_time))) return -1;
    return A_long(t);
}
// The detector's answer for the frame `frames` away (0 = this frame). Null where there is no frame.
inline std::shared_ptr<Seen> seenAway(PF_InData* in_data,Detector& detector,const Img& current,int frames) {
    if(!frames) return detector.find(current);
    const A_long when=frameAway(in_data,frames);
    if(when<0) return nullptr;
    Neighbour other(in_data,when);
    if(!other.fits(current)) return nullptr;
    return detector.find(other.image());
}
// Box blur along x only (for light streaks).
inline void blurAcross(std::vector<float>& map,int w,int h,int radius,int passes=3) {
    if(radius<1 || w<2) return;
    std::vector<float> other(map.size());
    for(int pass=0;pass<passes;++pass) {
        concurrency::parallel_for(0,h,[&](int y) {
            const float* s=map.data()+size_t(y)*w; float* d=other.data()+size_t(y)*w;
            double sum=0; int count=0;
            for(int x=0;x<=std::min(radius,w-1);++x) {sum+=s[x];++count;}
            for(int x=0;x<w;++x) {
                d[x]=float(sum/count);
                int add=x+radius+1, drop=x-radius;
                if(add<w) {sum+=s[add];++count;}
                if(drop>=0) {sum-=s[drop];--count;}
            }
        });
        map.swap(other);
    }
}
// ---- Following one head (or any box) through a shot ----------------------------------------------------
enum {PickBiggest=1, PickLeft, PickRight, PickNearest};
inline const Box* chooseBox(const std::vector<Box>& boxes,int pick,float minScore,float px,float py) {
    const Box* best=nullptr; float bestValue=-1e30f;
    for(const Box& b:boxes) {
        if(b.score<minScore) continue;
        float value=b.w*b.h;
        if(pick==PickLeft) value=-b.cx(); else if(pick==PickRight) value=b.cx();
        else if(pick==PickNearest) value=-std::hypot(b.cx()-px,b.cy()-py);
        if(value>bestValue) {bestValue=value; best=&b;}
    }
    return best;
}
// The box that is `from` on a neighbouring frame: closest centre, similar size.
inline const Box* nearestBox(const std::vector<Box>& boxes,const Box& from,float reach,float minScore) {
    const Box* best=nullptr; float bestD=reach;
    for(const Box& b:boxes) {
        if(b.score<minScore) continue;
        const float ratio=b.w/std::max(1.f,from.w);
        if(ratio<.5f || ratio>2.f) continue;
        const float d=std::hypot(b.cx()-from.cx(),b.cy()-from.cy());
        if(d<bestD) {bestD=d; best=&b;}
    }
    return best;
}
struct Head {bool found=false; float cx=0,cy=0,w=0,h=0; bool here=false;};   // here: seen on this very frame
// Where the chosen head is on this frame, steadied over `smoothing` frames either side (never across a cut).
// A frame where the detector misses it is bridged from the frames around it.
inline Head trackHead(PF_InData* in,Detector& detector,const Img& src,int pick,float minScore,int smoothing,float px,float py) {
    constexpr int wide=16;
    const float reach=.16f*float(std::max(src.w,src.h));
    std::map<int,std::shared_ptr<Seen>> seen;
    auto get=[&](int k) {
        auto it=seen.find(k); if(it!=seen.end()) return it->second;
        return seen[k]=seenAway(in,detector,src,k);
    };
    const auto now=get(0);
    std::map<int,Box> at;
    int anchor=0; Box start; Head head;
    if(const Box* b=chooseBox(now->boxes,pick,minScore,px,py)) {start=*b; head.here=true;}
    else {
        bool ok=false;
        for(int d=1;d<=wide && !ok;++d) for(int sign=-1;sign<=1 && !ok;sign+=2) {
            const auto s=get(sign*d);
            if(!s || cutBetween(*now,*s)) continue;
            if(const Box* b2=chooseBox(s->boxes,pick,minScore,px,py)) {anchor=sign*d; start=*b2; ok=true;}
        }
        if(!ok) return head;
    }
    at[anchor]=start;
    const int range=head.here?smoothing:wide;
    for(int dir=-1;dir<=1;dir+=2) {
        Box last=start; int missed=0; auto previous=get(anchor);
        for(int k=anchor+dir;std::abs(k)<=range;k+=dir) {
            const auto s=get(k);
            if(!s || cutBetween(*previous,*s)) break;
            if(const Box* b=nearestBox(s->boxes,last,reach,minScore*.7f)) {last=*b; at[k]=*b; missed=0;}
            else if(++missed>3) break;
            previous=s;
        }
    }
    // Weighted straight-line fit through the frames around this one, read off at this frame: steady in the
    // middle of a shot, and no lag or lead at its first and last frames.
    double sw=0,sk=0,skk=0,sx=0,sy=0,skx=0,sky=0,sW=0,sH=0; int n=0;
    for(const auto& [k,b]:at) {
        if(std::abs(k)>smoothing) continue;
        const double wt=double(smoothing+1-std::abs(k));
        sw+=wt; sk+=wt*k; skk+=wt*k*k; sx+=wt*b.cx(); sy+=wt*b.cy(); skx+=wt*k*b.cx(); sky+=wt*k*b.cy(); sW+=wt*b.w; sH+=wt*b.h; ++n;
    }
    head.found=true;
    if(n) {
        const double det=sw*skk-sk*sk;
        if(n>=3 && det>1e-6) {head.cx=float((skk*sx-sk*skx)/det); head.cy=float((skk*sy-sk*sky)/det);}
        else {head.cx=float(sx/sw); head.cy=float(sy/sw);}
        head.w=float(sW/sw); head.h=float(sH/sw);
        return head;
    }
    const Box* before=nullptr; const Box* after=nullptr; int kb=0,ka=0;
    for(const auto& [k,b]:at) {if(k<0) {before=&b; kb=k;} else if(k>0 && !after) {after=&b; ka=k;}}
    if(before && after) {
        const float t=float(-kb)/float(ka-kb);
        head.cx=before->cx()+(after->cx()-before->cx())*t; head.cy=before->cy()+(after->cy()-before->cy())*t;
        head.w=before->w+(after->w-before->w)*t; head.h=before->h+(after->h-before->h)*t;
    } else {
        const Box& b=before?*before:*after;
        head.cx=b.cx(); head.cy=b.cy(); head.w=b.w; head.h=b.h;
    }
    return head;
}
// One pixel of `img` at a fractional position. edge: 0 repeat the edge, 1 mirror, 2 see-through outside.
inline PF_Pixel pixelAt(const Img& img,float x,float y,int edge) {
    x-=.5f; y-=.5f;
    if(edge==2 && (x<-1 || y<-1 || x>img.w || y>img.h)) return PF_Pixel{0,0,0,0};
    auto fold=[&](int v,int n) {
        if(edge==1) {const int period=2*n; v%=period; if(v<0) v+=period; return v<n?v:period-1-v;}
        return std::clamp(v,0,n-1);
    };
    const int x0=int(std::floor(x)), y0=int(std::floor(y));
    const float fx=x-x0, fy=y-y0;
    PF_Pixel c[4];
    for(int i=0;i<4;++i) {
        const int xi=x0+(i&1), yi=y0+(i>>1);
        if(edge==2 && (xi<0 || yi<0 || xi>=img.w || yi>=img.h)) c[i]=PF_Pixel{0,0,0,0};
        else c[i]=*img.px(fold(xi,img.w),fold(yi,img.h));
    }
    const float w00=(1-fx)*(1-fy), w10=fx*(1-fy), w01=(1-fx)*fy, w11=fx*fy;
    const float a=c[0].alpha*w00+c[1].alpha*w10+c[2].alpha*w01+c[3].alpha*w11;
    PF_Pixel out; out.alpha=byte(a);
    if(a<=0) {out.red=out.green=out.blue=0; return out;}
    // Colour weighted by alpha, so see-through pixels do not darken the edge.
    auto mix=[&](A_u_char p0,A_u_char p1,A_u_char p2,A_u_char p3) {
        return byte((p0*c[0].alpha*w00+p1*c[1].alpha*w10+p2*c[2].alpha*w01+p3*c[3].alpha*w11)/a);
    };
    out.red=mix(c[0].red,c[1].red,c[2].red,c[3].red); out.green=mix(c[0].green,c[1].green,c[2].green,c[3].green); out.blue=mix(c[0].blue,c[1].blue,c[2].blue,c[3].blue);
    return out;
}
// A point control, in the pixels of the frame we were handed.
inline void pointAt(PF_InData* in,PF_ParamDef* params[],int id,float& x,float& y) {
    x=float(params[id]->u.td.x_value)/65536.f*float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    y=float(params[id]->u.td.y_value)/65536.f*float(in->downsample_y.num)/float(std::max<A_long>(1,in->downsample_y.den));
}
inline void addPoint(Panel& p,const char* name,int xPercent,int yPercent,int id) {
    p.begin(PF_Param_POINT,name,id);
    p.def.u.td.x_value=p.def.u.td.x_dephault=PF_Fixed(xPercent)<<16; p.def.u.td.y_value=p.def.u.td.y_dephault=PF_Fixed(yPercent)<<16;
    p.add();
}
}
