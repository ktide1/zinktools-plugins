// Source-only construction passes for ZT Genga. Points are fractions of the
// current layer; every paint sample, edge and fold comes from the footage.
#pragma once
#include "ZTFX_Kagenashi.h"
#include <array>

namespace ztgenga {
using namespace ztfx;
struct GPos { float x=0, y=0; };
inline GPos operator+(GPos a,GPos b){return {a.x+b.x,a.y+b.y};}
inline GPos operator-(GPos a,GPos b){return {a.x-b.x,a.y-b.y};}
inline GPos operator*(GPos a,float t){return {a.x*t,a.y*t};}
inline float gDot(GPos a,GPos b){return a.x*b.x+a.y*b.y;}
inline float gLength(GPos a){return std::sqrt(gDot(a,a));}
struct GStructure {
    float occlude=0, upperWidth=.07f, lowerWidth=.14f, joinCuff=0;
    GPos track{.4f,.18f}, top{.38f,0},bottom{.29f,1},bandSeed{.65f,.65f};
    float handCel=0,companion=0,clearBetween=0;
    float recover=0,marks=0,markRadius=.027f,fastener=0;
    GPos markA{.3f,.48f},markB{.28f,.77f},fastenerSeed{.62f,.60f};
    const Img* witness=nullptr;
    float upperFold=0;GPos foldStart{.45f,.62f},junction{.59f,.62f};
    GPos palm{.45f,.4f},finger{.32f,.38f},secondTop{.2f,.3f},secondBottom{.08f,1};
    int folds=1; // off, open, folded
    GPos hinge{.5f,.5f}, rimA{.15f,.75f}, rimB{.15f,.25f};
    float earlierFigure=0;GPos earlierSeed{.32f,.55f};
    float stripe=0,cuff=0,cuffHighlight=0,motif=0;GPos spot{.38f,.5f};
    float wash=0,crease=0;GPos creaseA{.3f,.7f},creaseB{.6f,.5f};
    float ribAmount=1, revealBehind=0, isolate=0, cloth=0;
    GPos seed{.5f,.5f}, lit{.4f,.6f}, shade{.5f,.6f};
    const Img* earlier=nullptr;
};
struct GRgb {float r,g,b;};
inline GRgb gSource(const Img& src,GPos p) {
    float c[4]; sampleBilinear(src,p.x,p.y,c);return {c[1],c[2],c[3]};
}
inline float gPaintDistance(GRgb c,GRgb a,GRgb b,float lo,float hi) {
    const float r=b.r-a.r,g=b.g-a.g,z=b.b-a.b;
    const float t=clampf(((c.r-a.r)*r+(c.g-a.g)*g+(c.b-a.b)*z)/std::max(1.f,r*r+g*g+z*z),lo,hi);
    const float dr=c.r-a.r-t*r,dg=c.g-a.g-t*g,db=c.b-a.b-t*z;
    return std::sqrt(dr*dr+dg*dg+db*db);
}
inline GPos gBufferPoint(GPos p,int w,int h){return {p.x*w,p.y*h};}
inline void gMorph(std::vector<uint8_t>& m,int w,int h,int radius,bool grow) {
    std::vector<uint8_t> t(m.size());
    ztkage::kgMinMaxH(m.data(),t.data(),w,h,radius,grow);
    ztkage::kgMinMaxV(t.data(),m.data(),w,h,radius,grow);
}
inline void gComponent(std::vector<uint8_t>& m,int w,int h,GPos p) {
    const int x=int(clampf(p.x,0.f,float(w-1))),y=int(clampf(p.y,0.f,float(h-1)));
    int at=y*w+x;
    if (!m[at]) {
        int best=w*h;
        const int r=std::max(3,h/18);
        for(int j=std::max(0,y-r);j<=std::min(h-1,y+r);++j)for(int k=std::max(0,x-r);k<=std::min(w-1,x+r);++k){
            const int d=(k-x)*(k-x)+(j-y)*(j-y);
            if(m[j*w+k]&&d<best){best=d;at=j*w+k;}
        }
    }
    if(!m[at]) {std::fill(m.begin(),m.end(),0);return;}
    std::vector<int> queue{at};m[at]=128;
    auto add=[&](int i){if(m[i]==255){m[i]=128;queue.push_back(i);}};
    for(size_t k=0;k<queue.size();++k){int i=queue[k],u=i%w;
        if(u) add(i-1);if(u+1<w)add(i+1);if(i>=w)add(i-w);if(i+w<w*h)add(i+w);
    }
    for(auto& v:m)v=v==128?255:0;
}
inline Plane gFeather(const std::vector<uint8_t>& bytes,int w,int h,int r) {
    Plane m;m.init(w,h);for(size_t i=0;i<bytes.size();++i)m.v[i]=bytes[i]/255.f;
    boxBlurH(m,r);boxBlurV(m,r);return m;
}
inline Plane gFigure(const Img& src,int w,int h,const GStructure& s) {
    // Two recurring border colours and their antialias mixtures describe a
    // flat graphic background. Retain the connected subject under the seed.
    struct Bin{int n=0;float r=0,g=0,b=0;};
    std::vector<Bin> bins(32768); const int rim=std::max(1,h/32);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        if(y>=rim&&y<h-rim&&x>=rim&&x<w-rim)continue;
        const auto& p=src.row(y)[x];auto& v=bins[((p.red>>3)<<10)|((p.green>>3)<<5)|(p.blue>>3)];
        ++v.n;v.r+=p.red;v.g+=p.green;v.b+=p.blue;
    }
    auto mode=[&](GRgb from,float separation){
        GRgb best=from;int count=0;
        for(const auto& v:bins)if(v.n>count){
            GRgb c{v.r/v.n,v.g/v.n,v.b/v.n};
            if(gPaintDistance(c,from,from,0,0)>=separation){best=c;count=v.n;}
        }
        return best;
    };
    const GRgb a=mode({0,0,0},0),b=mode(a,48);
    std::vector<uint8_t> keep(size_t(w)*h),edge(keep.size()),residual(keep.size());
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const auto& p=src.row(y)[x];size_t i=size_t(y)*w+x;
        const float d=gPaintDistance({float(p.red),float(p.green),float(p.blue)},a,b,-.05f,1.05f);
        residual[i]=uint8_t(clampf(d,0,255));
        keep[i]=d>9.0f && p.alpha>10?255:0;edge[i]=d>7.f && p.alpha>10?255:0;
    }
    const int r=std::max(1,int(h/110.f+.5f));gMorph(keep,w,h,r,false);gMorph(keep,w,h,r,true);
    gMorph(keep,w,h,r,true);gMorph(keep,w,h,r,false);gComponent(keep,w,h,gBufferPoint(s.seed,w,h));
    for(int j=0;j<r+1;++j){gMorph(keep,w,h,1,true);for(size_t i=0;i<keep.size();++i)keep[i]&=edge[i];}
    gMorph(keep,w,h,1,true);gMorph(keep,w,h,1,false);
    // DCT ringing next to a bright sleeve can lie a few RGB levels outside
    // the background model. Tighten the edge where nearby pigment gives
    // a confident foreground sample; dark hair keeps its original tolerance.
    auto inner=keep,peak=residual;gMorph(inner,w,h,2*r,false);gMorph(peak,w,h,3*r,true);
    const GPos hand=gBufferPoint(s.hinge,w,h);
    const GPos garment=gBufferPoint((s.lit+s.shade)*.5f,w,h),arm=garment-hand;
    const float arm2=std::max(1.f,gDot(arm,arm));
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const size_t i=size_t(y)*w+x;if(!keep[i] || inner[i])continue;
        float cutoff=.24f;
        if(s.folds==3 && s.cloth>0){
            GPos d=GPos{float(x),float(y)}-hand;
            float t=clampf(gDot(d,arm)/arm2,0,.52f);
            float fromWrist=gLength(d-arm*t)/std::sqrt(arm2);
            cutoff=lerpf(.07f,.24f,smoothstepf(.23f,.40f,fromWrist));
        }
        if(residual[i]<std::max(7.f,cutoff*peak[i]))keep[i]=0;
    }
    gMorph(keep,w,h,1,true);gMorph(keep,w,h,1,false);
    return gFeather(keep,w,h,std::max(1,r/2));
}
inline float gPlaneTap(const Plane& p,GPos xy){
    const float x=clampf(xy.x,0.f,float(p.w-1)),y=clampf(xy.y,0.f,float(p.h-1));
    const int i=int(x),j=int(y),k=std::min(p.w-1,i+1),l=std::min(p.h-1,j+1);
    return lerpf(lerpf(p.at(i,j),p.at(k,j),x-i),lerpf(p.at(i,l),p.at(k,l),x-i),y-j);
}
inline Plane gCloth(const Img& src,int w,int h,const GStructure& s){
    // Collapse lit and shaded paint inside one connected cloth piece. True
    // cuts through the material (a cuff, seam or another hand) keep a boundary.
    const GPos p=gBufferPoint(s.lit,w,h),q=gBufferPoint(s.shade,w,h);
    auto average=[&](GPos xy){GRgb c{0,0,0};for(int j=-1;j<=1;++j)for(int k=-1;k<=1;++k){
        GRgb a=gSource(src,xy+GPos{float(k),float(j)});c.r+=a.r/9;c.g+=a.g/9;c.b+=a.b/9;}return c;};
    GRgb a=average(p),b=average(q);std::vector<uint8_t> on(size_t(w)*h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto& c=src.row(y)[x];
        const float maxDist=std::max(h*.14f,gLength(q-p)*1.6f);
        const float dx=x-p.x,dy=y-p.y;
        const float chroma=float(std::max({c.red,c.green,c.blue})-std::min({c.red,c.green,c.blue}));
        float minChroma=std::min(std::max({a.r,a.g,a.b})-std::min({a.r,a.g,a.b}),std::max({b.r,b.g,b.b})-std::min({b.r,b.g,b.b}));
        on[size_t(y)*w+x]=(s.folds==3 || (dx*dx+dy*dy<maxDist*maxDist && chroma>.68f*minChroma)) && c.alpha>10&&gPaintDistance({float(c.red),float(c.green),float(c.blue)},a,b,-.22f,1.20f)<26.f?255:0;}
    const int r=std::max(1,int(h/240.f+.5f));
    gMorph(on,w,h,r,true);gMorph(on,w,h,r,false);gComponent(on,w,h,p);
    return gFeather(on,w,h,std::max(1,r/2));
}

// Form a connected earlier cel from a sampled light fabric, including its
// darker folds. The temporal pass uses it around the occluding hand.
inline Plane gEarlierCel(const Img& src,const GStructure& s){
    int w=src.w,h=src.h;GPos seed=gBufferPoint(s.earlierSeed,w,h);auto c=gSource(src,seed);
    float level=.26f*c.r+.57f*c.g+.17f*c.b;
    std::vector<uint8_t> m(size_t(w)*h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){auto p=src.row(y)[x];
        float ink=.26f*p.red+.57f*p.green+.17f*p.blue;
        bool same=(p.blue-p.red)*(c.b-c.r)>=-800 && (p.green-p.red)*(c.g-c.r)>=-800;
        m[size_t(y)*w+x]=p.alpha>10 && same && ink>level*.47f?255:0;
    }
    int r=std::max(1,h/110);gMorph(m,w,h,r,true);gMorph(m,w,h,r,false);gComponent(m,w,h,seed);
    gMorph(m,w,h,std::max(1,r),true);
    return gFeather(m,w,h,std::max(1,r));
}
inline void gPruneClothSpecks(Plane& ink,float scale){
    const int w=ink.w,h=ink.h;
    std::vector<unsigned char> seen(ink.v.size());
    std::vector<int> component;
    for(size_t start=0;start<ink.v.size();++start){
        if(seen[start] || ink.v[start]<.04f)continue;
        component.clear();component.push_back(int(start));seen[start]=1;
        int x0=w,y0=h,x1=0,y1=0;
        for(size_t j=0;j<component.size();++j){
            int p=component[j],x=p%w,y=p/w;x0=std::min(x0,x);x1=std::max(x1,x);
            y0=std::min(y0,y);y1=std::max(y1,y);
            for(int v=std::max(0,y-1);v<=std::min(h-1,y+1);++v)for(int u=std::max(0,x-1);u<=std::min(w-1,x+1);++u){
                int k=v*w+u;if(!seen[k]&&ink.v[k]>=.04f){seen[k]=1;component.push_back(k);}
            }
        }
        if(std::max(x1-x0,y1-y0)<8*scale)for(int k:component)ink.v[k]=0;
    }
}
inline void gStroke(Plane& dst,GPos a,GPos b,float width,float strength) {
    GPos ab=b-a;const float l2=std::max(.0001f,gDot(ab,ab)),pad=width+1;
    int x0=std::max(0,int(std::floor(std::min(a.x,b.x)-pad))),x1=std::min(dst.w-1,int(std::ceil(std::max(a.x,b.x)+pad)));
    int y0=std::max(0,int(std::floor(std::min(a.y,b.y)-pad))),y1=std::min(dst.h-1,int(std::ceil(std::max(a.y,b.y)+pad)));
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){GPos d=GPos{float(x),float(y)}-a;
        float t=saturate(gDot(d,ab)/l2),distance=gLength(d-ab*t);
        dst.at(x,y)=std::max(dst.at(x,y),strength*saturate(width+.5f-distance));}
}
// Follow each closed material boundary in order, so compression stair steps
// can be smoothed along the contour without broadening the pencil.
inline void gMaterialContour(const Img& src,const Plane& material,Plane& line,float scale){
    Plane field=material;
    int r=std::max(1,int(3*scale+.5f));
    boxBlurH(field,r);boxBlurV(field,r);boxBlurH(field,r);boxBlurV(field,r);
    int w=field.w,h=field.h;
    struct Node{GPos p;int nbr[2]={-1,-1};bool visited=false;};
    std::vector<int> ids(size_t(w)*h*2,-1);std::vector<Node> nodes;
    for(int y=0;y<h-1;++y)for(int x=0;x<w-1;++x){
        int crossing[4],count=0;
        auto edge=[&](int u,int v,int vertical){
            float a=field.at(u,v),b=field.at(u+1-vertical,v+vertical);
            if((a>.5f)==(b>.5f))return;
            int& id=ids[(size_t(v)*w+u)*2+vertical];
            if(id<0){float t=(.5f-a)/(b-a);id=int(nodes.size());
                nodes.push_back({{u+t*(1-vertical),v+t*vertical}});}
            crossing[count++]=id;
        };
        edge(x,y,0);edge(x+1,y,1);edge(x,y+1,0);edge(x,y,1);
        for(int j=1;j<count;j+=2){int a=crossing[j-1],b=crossing[j];
            nodes[a].nbr[nodes[a].nbr[0]==-1?0:1]=b;
            nodes[b].nbr[nodes[b].nbr[0]==-1?0:1]=a;}
    }
    auto trace=[&](int start){
        std::vector<GPos> path;
        int prev=-1,at=start;
        while(at!=-1&&!nodes[at].visited){
            auto& n=nodes[at];path.push_back(n.p);n.visited=true;
            int next=n.nbr[0]!=prev?n.nbr[0]:n.nbr[1];prev=at;at=next;
        }
        bool closed=at==start;int count=int(path.size());if(count<9*scale)return;
        auto index=[&](int k){return closed?(k%count+count)%count:std::max(0,std::min(count-1,k));};
        std::vector<GPos> snapped(count);
        for(int i=0;i<count;++i){
            GPos dir=path[index(i+3)]-path[index(i-3)];
            float len=gLength(dir);GPos normal={-dir.y/std::max(.01f,len),dir.x/std::max(.01f,len)};
            float best=-1;GPos p=path[i];snapped[i]=p;
            for(float offset=-6*scale;offset<=6*scale;offset+=std::max(.4f,.55f*scale)){
                GPos q=p+normal*offset;auto a=gSource(src,q-normal*scale),b=gSource(src,q+normal*scale);
                float score=(std::fabs(a.r-b.r)+std::fabs(a.g-b.g)+std::fabs(a.b-b.b))/
                        (3.f+1.2f*std::fabs(offset)/scale)-.70f*std::fabs(offset)/scale;
                if(score>best){best=score;snapped[i]=q;}
            }
        }
        std::vector<GPos> clean(count);
        const int span=std::max(3,int(6*scale));
        for(int i=0;i<count;++i){GPos sum{};float weight=0;
            for(int j=-span;j<=span;++j){float t=float(span+1-std::abs(j));sum=sum+snapped[index(i+j)]*t;weight+=t;}
            clean[i]=sum*(1/weight);
        }
        for(int i=1;i<count;++i)gStroke(line,clean[i-1],clean[i],.63f*scale,.94f);
        if(closed)gStroke(line,clean.back(),clean.front(),.63f*scale,.94f);
    };
    for(int i=0;i<int(nodes.size());++i)if(nodes[i].nbr[1]<0&&!nodes[i].visited)trace(i);
    for(int i=0;i<int(nodes.size());++i)if(!nodes[i].visited)trace(i);
}
// Search a strip of the finished paint for a continuous dark trough or
// material junction. Empty and flat search strips produce no pencil mark.
inline void gClothCrease(const Img& src,const GStructure& s,const Plane& cloth,Plane& stroke,float scale,bool pinEnd=false){
    GPos a=gBufferPoint(s.creaseA,cloth.w,cloth.h),b=gBufferPoint(s.creaseB,cloth.w,cloth.h);
    GPos d=b-a;float len=gLength(d);if(len<8*scale)return;
    GPos n{-d.y/len,d.x/len};int steps=std::min(2048,std::max(10,int(len/scale)));
    constexpr int bins=21;std::vector<int> back((steps+1)*bins),path(steps+1);
    std::vector<float> confidence(back.size());std::array<float,bins> prev{},next{};
    auto luminance=[](GRgb v){return .26f*v.r+.57f*v.g+.17f*v.b;};
    for(int i=0;i<=steps;++i){
        GPos center=a+d*(float(i)/steps);
        for(int k=0;k<bins;++k){
            GPos q=center+n*((k-10)*scale);
            GRgb mid=gSource(src,q),l=gSource(src,q+n*(2.6f*scale)),r=gSource(src,q-n*(2.6f*scale));
            float depth=clampf(std::min(luminance(l),luminance(r))-luminance(mid),0,14);
            float step=clampf(std::fabs(luminance(l)-luminance(r)),0,28);
            float material=std::max(gPlaneTap(cloth,q+n*(2*scale)),gPlaneTap(cloth,q-n*(2*scale)));
            float evidence=(depth+.20f*step)*material;confidence[i*bins+k]=evidence;
            int best=k;float score=prev[k];
            for(int j=std::max(0,k-1);j<=std::min(bins-1,k+1);++j){
                float v=prev[j]-1.7f*std::abs(k-j);if(v>score){score=v;best=j;}}
            next[k]=score+evidence-.23f*std::abs(k-10);back[i*bins+k]=best;
        }
        prev=next;
    }
    path[steps]=int(std::max_element(prev.begin(),prev.end())-prev.begin());
    for(int i=steps;i>0;--i)path[i-1]=back[i*bins+path[i]];
    int support=0;for(int i=0;i<=steps;++i)if(confidence[i*bins+path[i]]>2.5f)++support;
    if(support<.48f*steps)return;
    GPos last{};
    for(int i=0;i<=steps;++i){float offset=0,sig=0;
        for(int j=-4;j<=4;++j){int l=std::max(0,std::min(steps,i+j));offset+=path[l]-10;sig+=confidence[l*bins+path[l]];}
        const float t=float(i)/steps;
        if(pinEnd)offset*=1.f-smoothstepf(.80f,1.f,t);
        GPos q=a+d*t+n*(offset*scale/9);
        if(i)gStroke(stroke,last,q,.65f*scale,s.crease*(.42f+.52f*smoothstepf(1.3f,6.f,sig/9)));
        last=q;
    }
}
// Fit a printed oval to the connected pigment around the selected spot.
inline void gOvalPrint(const Img& src,const GStructure& s,const Plane& fan,Plane& trim,float scale){
    GPos seed=gBufferPoint(s.spot,fan.w,fan.h);GRgb paint=gSource(src,seed);
    std::vector<uint8_t> sample(size_t(fan.w)*fan.h);
    for(int y=0;y<fan.h;++y)for(int x=0;x<fan.w;++x){
        if(fan.at(x,y)<.4f)continue;const PF_Pixel& p=src.row(y)[x];
        float dr=p.red-paint.r,dg=p.green-paint.g,db=p.blue-paint.b;
        if(std::fabs(db-dg)<21 && std::fabs(dr-dg)<19 && std::fabs((dr+dg+db)/3)<24)
            sample[size_t(y)*fan.w+x]=255;
    }
    gComponent(sample,fan.w,fan.h,seed);double n=0,xs=0,ys=0,xx=0,xy=0,yy=0;
    for(int y=0;y<fan.h;++y)for(int x=0;x<fan.w;++x)if(sample[size_t(y)*fan.w+x]){
        double dx=x-seed.x,dy=y-seed.y;n++;xs+=dx;ys+=dy;xx+=dx*dx;xy+=dx*dy;yy+=dy*dy;
    }
    if(n<18*scale*scale || n>.04*fan.w*fan.h)return;
    xs/=n;ys/=n;xx=xx/n-xs*xs;yy=yy/n-ys*ys;xy=xy/n-xs*ys;
    float sum=float(xx+yy),delta=float(std::hypot(xx-yy,2*xy)),angle=.5f*float(std::atan2(2*xy,xx-yy));
    float halfA=std::sqrt(std::max(0.f,2*(sum+delta))),halfB=std::sqrt(std::max(0.f,2*(sum-delta)));
    if(halfB<2*scale || halfA>6*halfB || n<.7*kPI*halfA*halfB)return;
    GPos u{std::cos(angle)*halfA,std::sin(angle)*halfA},v{-std::sin(angle)*halfB,std::cos(angle)*halfB};
    GPos center=seed+GPos{float(xs),float(ys)},last=center+u;
    for(int i=1;i<=96;++i){float t=2*kPI*i/96;
        GPos q=center+u*std::cos(t)+v*std::sin(t);gStroke(trim,last,q,.64f*scale,.96f*s.motif);last=q;}
}
// Find a second cloth boundary on the wrist side of the sleeve opening.
inline void gWristBand(const Img& src,const GStructure& s,const Plane& cloth,const Plane& figure,Plane& lines,float scale){
    GPos hub=gBufferPoint(s.hinge,cloth.w,cloth.h);
    GPos middle=gBufferPoint((s.lit+s.shade)*.5f,cloth.w,cloth.h);
    GPos axis=middle-hub;float len=gLength(axis);if(len<18*scale)return;axis=axis*(1/len);
    GPos side{axis.y,-axis.x},center{};bool found=false;
    for(float r=3*scale;r<len;r+=scale){GPos q=hub+axis*r;
        if(gPlaneTap(cloth,q)>.65f){center=q;found=true;break;}}
    if(!found)return;
    float span=std::min(.29f*len,38*scale);int steps=std::max(8,int(2*span/scale));
    constexpr int bins=16;
    std::vector<GPos> mouth(steps+1),bestPath(steps+1);
    std::vector<int> back((steps+1)*bins),path(steps+1);
    std::vector<float> sig(back.size());std::array<float,bins> previous{},next{};
    for(int i=0;i<=steps;++i){
        GPos base=center+side*(span*(2.f*i/steps-1));
        float best=-1,z=0;
        for(float r=-16*scale;r<=16*scale;r+=.5f*scale){
            GPos q=base+axis*r;
            float g=gPlaneTap(cloth,q+axis*(2*scale))-gPlaneTap(cloth,q-axis*(2*scale))-.009f*std::fabs(r)/scale;
            if(g>best){best=g;z=r;}
        }
        mouth[i]=base+axis*z;
    }
    for(int i=0;i<=steps;++i){
        GPos smooth{};for(int j=-4;j<=4;++j)smooth=smooth+mouth[std::max(0,std::min(steps,i+j))];
        smooth=smooth*(1.f/9);bestPath[i]=smooth;
        for(int k=0;k<bins;++k){
            GPos q=smooth-axis*((4.f+k)*scale);
            GRgb a=gSource(src,q+axis*1.6f*scale),b=gSource(src,q-axis*1.6f*scale);
            float col=(std::fabs(a.r-b.r)+std::fabs(a.g-b.g)+std::fabs(a.b-b.b))/3;
            float material=figure.v.empty()?1.f:gPlaneTap(figure,q);
            float evidence=std::min(20.f,col)*material;sig[i*bins+k]=evidence;
            int chosen=k;float val=previous[k];
            for(int j=std::max(0,k-1);j<=std::min(bins-1,k+1);++j)
                if(previous[j]-2.5f*std::abs(j-k)>val){chosen=j;val=previous[j]-2.5f*std::abs(j-k);}
            back[i*bins+k]=chosen;next[k]=val+evidence-.10f*std::fabs(k-5.f);
        }
        previous=next;
    }
    path[steps]=int(std::max_element(previous.begin(),previous.end())-previous.begin());
    for(int i=steps;i>0;--i)path[i-1]=back[i*bins+path[i]];
    GPos last{};float lastSupport=0;
    for(int i=0;i<=steps;++i){GPos q{};float support=0;
        for(int j=-4;j<=4;++j){int k=std::max(0,std::min(steps,i+j));q=q+bestPath[k]-axis*((4.f+path[k])*scale);support+=sig[k*bins+path[k]];}
        q=q*(1.f/9);support/=9;
        float cover=smoothstepf(2.4f,8.f,std::min(support,lastSupport))*s.cuff;
        if(i && cover>.03f)gStroke(lines,last,q,.65f*scale,cover);
        last=q;lastSupport=support;
    }
}
// At an arm band, a compact painted highlight can produce a false second
// seam. Use the edge on the cuff side of the highlight as the seam evidence.
struct GCuffEdge {GPos first{},last{};bool valid=false;};
inline void gCuffHighlight(const Img& src,const GStructure& s,Plane& erase,Plane& seam,float scale,GCuffEdge* measured=nullptr){
    const int w=erase.w,h=erase.h;GPos end=gBufferPoint(s.creaseB,w,h);
    GPos dir=end-gBufferPoint(s.lit,w,h);float len=gLength(dir);if(len<14*scale)return;
    dir=dir*(1/len);GPos normal{-dir.y,dir.x};
    if(gDot(normal,end-gBufferPoint(s.hinge,w,h))<0)normal=normal*(-1);
    GRgb body=gSource(src,gBufferPoint(s.seed,w,h));
    auto luma=[](GRgb c){return .26f*c.r+.57f*c.g+.17f*c.b;};
    float limit=luma(body)+38.f;std::vector<uint8_t> m(size_t(w)*h);
    float best=-1;GPos inside{};
    int x0=std::max(0,int(end.x-72*scale)),x1=std::min(w-1,int(end.x+72*scale));
    int y0=std::max(0,int(end.y-72*scale)),y1=std::min(h-1,int(end.y+72*scale));
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
        GPos delta=GPos{float(x),float(y)}-end;float u=gDot(delta,dir)/scale,v=gDot(delta,normal)/scale;
        if(u<4||u>67||std::fabs(v)>28)continue;
        const auto& p=src.row(y)[x];float l=.26f*p.red+.57f*p.green+.17f*p.blue;
        float sat=float(std::max({p.red,p.green,p.blue})-std::min({p.red,p.green,p.blue}));
        if(l>limit && sat<91 && p.alpha>10){
            m[size_t(y)*w+x]=255;float merit=l-.45f*std::fabs(u-29)-.6f*std::fabs(v);
            if(merit>best){best=merit;inside={float(x),float(y)};}
        }
    }
    if(best<0)return;gComponent(m,w,h,inside);
    std::array<float,68> outer;outer.fill(-1e6f);int area=0,lo=68,hi=0;
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)if(m[size_t(y)*w+x]){
        GPos delta=GPos{float(x),float(y)}-end;int u=int(gDot(delta,dir)/scale+.5f);
        if(u<0||u>67)continue;outer[u]=std::max(outer[u],gDot(delta,normal)/scale);++area;lo=std::min(lo,u);hi=std::max(hi,u);
    }
    if(area<16*scale*scale || area>640*scale*scale || hi-lo<8 || hi-lo>54)return;
    gMorph(m,w,h,std::max(1,int(2.2f*scale)),true);
    erase=gFeather(m,w,h,std::max(1,int(scale)));
    GPos last=end;
    for(int u=lo;u<=hi;++u){float sum=0,n=0;
        for(int k=std::max(lo,u-3);k<=std::min(hi,u+3);++k)if(outer[k]>-1e5f){sum+=outer[k];n++;}
        if(n==0)continue;
        GPos q=end+dir*(u*scale)+normal*((sum/n+.7f)*scale);
        if(measured){
            if(u==lo+2)measured->first=q;
            if(u==lo+std::max(6,(hi-lo)/2)){measured->last=q;measured->valid=true;}
        }
        if(!measured || u!=lo)gStroke(seam,last,q,.64f*scale,s.cuffHighlight*.92f);
        last=q;
    }
}
inline void gTriangle(Plane& mask,GPos a,GPos b,GPos c,float amount=1){
    auto cross=[](GPos p,GPos q){return p.x*q.y-p.y*q.x;};
    const float det=cross(b-a,c-a);if(std::fabs(det)<.01f)return;
    const int x0=std::max(0,int(std::min({a.x,b.x,c.x}))),x1=std::min(mask.w-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
    const int y0=std::max(0,int(std::min({a.y,b.y,c.y}))),y1=std::min(mask.h-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
        GPos d=GPos{float(x),float(y)}-a;float u=cross(d,c-a)/det,v=cross(b-a,d)/det;
        if(u>=0 && v>=0 && u+v<=1)mask.at(x,y)=amount;
    }
}
inline float gRgbStep(GRgb a,GRgb b){return (std::fabs(a.r-b.r)+std::fabs(a.g-b.g)+std::fabs(a.b-b.b))/3;}

inline void gMeasureFan(const Img& src,const GStructure& s,const Plane* figure,const Plane* silhouette,Plane& mask,Plane& ink,Plane& trim,Plane& wash,float openRim=0) {
    int w=ink.w,h=ink.h;const float scale=std::max(.45f,h/360.f);
    const GPos hub=gBufferPoint(s.hinge,w,h),a=gBufferPoint(s.rimA,w,h),b=gBufferPoint(s.rimB,w,h);
    const GPos chord=b-a;const float length=gLength(chord);if(length<8*scale)return;
    const int count=std::min(1100,std::max(24,int(length/(.62f*scale))));
    std::vector<GPos> rim(count+1);
    std::vector<float> strength(count+1);
    if(s.folds==3) {
        GPos along=chord*(1/length),normal{-along.y,along.x};
        if(gDot(hub-a,normal)>0)normal=normal*(-1);
        for(int i=0;i<=count;++i){
            float t=float(i)/count;GPos base=a+chord*t;float offset=0,best=-1;
            float band=length*.24f*std::sin(kPI*t);
            for(float q=band;q>=-band*.25f;q-=scale){
                GPos at=base+normal*q;
                float step;
                step=gRgbStep(gSource(src,at-normal*(1.8f*scale)),gSource(src,at+normal*(1.8f*scale)))/60.f;
                if(figure){
                    float inside=gPlaneTap(*figure,at-normal*(3*scale));
                    float outside=gPlaneTap(*figure,at+normal*(3*scale));
                    step*=.10f+.90f*inside;
                    step+=.43f*(inside-outside);
                }
                // Prefer the outside edge to the printed motifs farther in.
                float score=std::min(1.35f,step)+.15f*q/std::max(1.f,band);
                if(score>best){best=score;offset=q;}
            }
            rim[i]=base+normal*offset;
        }
        // Median along the rim rejects a one-sample compression excursion.
        auto raw=rim;
        for(int i=2;i<count-1;++i){float v[5];for(int j=-2;j<=2;++j)v[j+2]=gDot(raw[i+j]-a,normal);
            std::sort(v,v+5);rim[i]=a+chord*(float(i)/count)+normal*v[2];}
        std::vector<float> bulges;
        for(int i=count/6;i<5*count/6;++i){
            float t=float(i)/count;bulges.push_back(gDot(rim[i]-(a+chord*t),normal)/(4*t*(1-t)));}
        if(!bulges.empty()){
            std::sort(bulges.begin(),bulges.end());float bend=bulges[bulges.size()/2];
            for(int i=0;i<=count;++i){
                float t=float(i)/count;GPos center=a+chord*t+normal*(bend*4*t*(1-t));
                float best=-1;GPos choice=center;
                for(float k=-6*scale;k<=6*scale;k+=.5f*scale){
                    GPos q=center+normal*k;float score=gRgbStep(gSource(src,q-normal*(1.4f*scale)),gSource(src,q+normal*(1.4f*scale)))-1.65f*std::fabs(k)/scale;
                    if(score>best){best=score;choice=q;}
                }
                rim[i]=choice;
            }
            raw=rim;
            for(int i=3;i<count-2;++i){float v[7];for(int k=-3;k<=3;++k)v[k+3]=gDot(raw[i+k]-a,normal);
                std::sort(v,v+7);rim[i]=a+chord*(float(i)/count)+normal*v[3];}
        }
        if(silhouette){
            for(int i=0;i<=count;++i){
                float t=float(i)/count;GPos base=a+chord*t;
                float band=10*scale+length*.30f*std::sin(kPI*t),best=.42f;
                for(float q=band;q>=-5*scale;q-=.45f*scale){
                    GPos at=base+normal*q;float support=gPlaneTap(*silhouette,at);
                    float border=gPlaneTap(*figure,at-normal*4*scale)-gPlaneTap(*figure,at+normal*4*scale);
                    float score=support*(.45f+.55f*std::max(0.f,border))+.08f*q/band;
                    if(score>best){best=score;rim[i]=at;}
                }
            }
            raw=rim;
            for(int i=2;i<count-1;++i){float v[5];for(int k=-2;k<=2;++k)v[k+2]=gDot(raw[i+k]-a,normal);
                std::sort(v,v+5);rim[i]=a+chord*(float(i)/count)+normal*v[2];}
            // Ordered progression along the chord removes backwards turns
            // when a row straddles both sides of a tooth.
            for(int j=0;j<2;++j){raw=rim;
                for(int i=2;i<count-1;++i){
                    float mid=gDot(raw[i]-a,normal),l=gDot(raw[i-2]-a,normal),r=gDot(raw[i+2]-a,normal);
                    rim[i]=raw[i]+normal*(.55f*(clampf(mid,std::min(l,r)-scale,std::max(l,r)+scale)-mid));
                }}
        }
        for(int i=0;i<=count;++i){
            float val=0;
            for(int depth=2;depth<=8;depth+=2){
                GPos p=rim[i]-normal*(depth*scale),d=along*(1.4f*scale);
                val+=gRgbStep(gSource(src,p-d),gSource(src,p+d));
            }
            strength[i]=val*.25f;
        }
    } else {
        float t0=std::atan2(a.y-hub.y,a.x-hub.x),sweep=std::atan2(b.y-hub.y,b.x-hub.x)-t0;
        if(sweep>kPI)sweep-=2*kPI;if(sweep<-kPI)sweep+=2*kPI;
        for(int i=0;i<=count;++i){
            const float t=float(i)/count,angle=t0+t*sweep;
            GPos dir{std::cos(angle),std::sin(angle)},normal{-dir.y,dir.x};
            float radius=lerpf(gLength(a-hub),gLength(b-hub),t);
            rim[i]=hub+dir*radius;float sum=0;int n=0;
            for(float r=std::max(10*scale,.17f*radius);r<radius;r+=2.2f*scale){
                GPos p=hub+dir*r;if(p.x<2||p.y<2||p.x>w-3||p.y>h-3)continue;
                float across=gRgbStep(gSource(src,p-normal*scale),gSource(src,p+normal*scale));
                float along=gRgbStep(gSource(src,p-dir*scale),gSource(src,p+dir*scale));
                sum+=clampf(across-.68f*along,0,80);++n;
            }
            strength[i]=n>7?sum/n:0;
        }
    }
    // Select prominent angular peaks; never lay down a fixed count of spokes.
    std::vector<int> order(count-1);
    for(int i=1;i<count;++i)order[i-1]=i;
    std::sort(order.begin(),order.end(),[&](int l,int r){return strength[l]!=strength[r]?strength[l]>strength[r]:l<r;});
    std::vector<int> selected;
    const float minGap=(s.folds==3?(figure?8.f:13.f):13.f)*scale;
    for(int i:order){
        if(strength[i]<(s.folds==3?5.f:2.7f))break;
        if(strength[i]<strength[i-1]||strength[i]<strength[i+1])continue;
        bool close=false;for(int j:selected)if(gLength(rim[i]-rim[j])<minGap){close=true;break;}
        if(close)continue;
        selected.push_back(i);
    }
    if(selected.size()<3)return;
    std::vector<float> rimInk;
    if(s.folds==2 && openRim>0){
        constexpr int span=23,bins=2*span+1;
        const float step=1.45f*scale;
        std::vector<int> back((count+1)*bins),path(count+1);
        std::vector<float> evidence(back.size());
        std::array<float,bins> prev{},next{};
        for(int i=0;i<=count;++i){
            GPos d=rim[i]-hub,normal=d*(1/std::max(1.f,gLength(d)));
            for(int j=0;j<bins;++j){
                GPos q=rim[i]+normal*((j-span)*step);
                float e=0;
                if(q.x>3*scale && q.x<w-1-3*scale && q.y>3*scale && q.y<h-1-3*scale)
                    e=gRgbStep(gSource(src,q-normal*(2.3f*scale)),gSource(src,q+normal*(2.3f*scale)));
                float best=prev[j];int from=j;
                for(int k=std::max(0,j-1);k<=std::min(bins-1,j+1);++k){
                    float score=prev[k]-2.5f*std::abs(j-k);
                    if(score>best){best=score;from=k;}
                }
                evidence[i*bins+j]=e;back[i*bins+j]=from;
                next[j]=best+std::min(e,36.f)-.29f*std::abs(j-span);
            }prev=next;
        }
        path[count]=int(std::max_element(prev.begin(),prev.end())-prev.begin());
        for(int i=count;i>0;--i)path[i-1]=back[i*bins+path[i]];
        rimInk.resize(count+1);
        for(int i=0;i<=count;++i){
            float offset=0,confidence=0,weight=0;
            for(int j=-5;j<=5;++j){int k=std::max(0,std::min(count,i+j));float v=float(6-std::abs(j));
                offset+=v*(path[k]-span);confidence+=v*std::min(35.f,evidence[k*bins+path[k]]);weight+=v;}
            rimInk[i]=smoothstepf(3,14,confidence/weight)*openRim;
            GPos d=rim[i]-hub;
            rim[i]=rim[i]+d*(offset*step/(weight*std::max(1.f,gLength(d))));
        }
    }
    if(s.folds==3){
        // A pleated edge alternates valleys and peaks. Simplify its measured
        // silhouette, keeping turns significant at the current render scale.
        std::vector<std::pair<int,int>> todo{{0,count}};std::vector<int> turns;
        while(!todo.empty()){
            auto ends=todo.back();todo.pop_back();int lo=ends.first,hi=ends.second,k=-1;
            GPos seg=rim[hi]-rim[lo];float length2=std::max(.1f,gDot(seg,seg)),best=1.08f*scale;
            for(int j=lo+2;j<hi-1;++j){
                GPos d=rim[j]-rim[lo];float t=saturate(gDot(d,seg)/length2),err=gLength(d-seg*t);
                if(err>best){best=err;k=j;}
            }
            if(k>=0){turns.push_back(k);todo.push_back({lo,k});todo.push_back({k,hi});}
        }
        std::sort(turns.begin(),turns.end());std::vector<int> anchors;
        for(int k:turns){
            if(gLength(rim[k]-a)<4*scale||gLength(rim[k]-b)<4*scale)continue;
            if(!anchors.empty()&&gLength(rim[k]-rim[anchors.back()])<3*scale)continue;
            anchors.push_back(k);
        }
        if(silhouette && anchors.size()>=6)selected.swap(anchors);
        // A change of paint along many adjacent ribs describes the curved
        // stripe printed across the paper. Follow the strongest supported
        // transition, with a continuity cost across neighbouring samples.
        constexpr int bins=34;std::vector<int> back((count+1)*bins),path(count+1);
        std::array<float,bins> before{},after{};
        for(int i=0;i<=count;++i){
            GPos d=rim[i]-hub;float len=std::max(1.f,gLength(d));GPos radial=d*(1/len);
            for(int j=0;j<bins;++j){
                float t=.46f+.45f*j/(bins-1);GPos at=hub+d*t;
                GRgb outer=gSource(src,at+radial*2.1f*scale),inner=gSource(src,at-radial*2.1f*scale);
                float score=clampf((outer.r-inner.r+outer.b-inner.b)*.5f,0,55);
                float best=-1e20f;int last=j;
                for(int prev=std::max(0,j-2);prev<=std::min(bins-1,j+2);++prev){
                    float value=before[prev]-2.8f*std::abs(j-prev);
                    if(value>best){best=value;last=prev;}
                }
                after[j]=best+score;back[i*bins+j]=last;
            }
            before=after;
        }
        path[count]=int(std::max_element(before.begin(),before.end())-before.begin());
        for(int i=count;i>0;--i)path[i-1]=back[i*bins+path[i]];
        GPos last{};float evidence=s.stripe*(*std::max_element(before.begin(),before.end()))/(count+1);
        for(int i=0;i<=count && evidence>5;++i){
            float mean=0;GPos end{};for(int j=-4;j<=4;++j){int k=std::max(0,std::min(count,i+j));mean+=path[k];end=end+rim[k];}
            GPos at=hub+(end*(1.f/9)-hub)*(.46f+.45f*mean/(9*(bins-1)));
            if(i)gStroke(trim,last,at,.52f*scale,.74f*s.ribAmount*s.stripe);
            last=at;
        }
    }
    if(s.folds==2 && s.wash>0){
        auto borders=selected;std::sort(borders.begin(),borders.end());
        borders.insert(borders.begin(),0);borders.push_back(count);
        std::vector<float> light;float lo=255,hi=0;
        for(size_t j=1;j<borders.size();++j){
            GPos far=rim[(borders[j-1]+borders[j])/2];float sum=0;int samples=0;
            for(float t=.28f;t<.91f;t+=.035f){GPos q=hub+(far-hub)*t;
                if(q.x<1||q.y<1||q.x>w-2||q.y>h-2)continue;
                GRgb c=gSource(src,q);sum+=.26f*c.r+.57f*c.g+.17f*c.b;++samples;}
            float val=samples?sum/samples:0;light.push_back(val);
            if(samples){lo=std::min(lo,val);hi=std::max(hi,val);}
        }
        if(hi-lo>4){
            for(size_t j=0;j<light.size();++j){
                // Compare the two neighbouring sheets of folded paper. This
                // removes slow changes in illumination across the whole fan.
                float prev=light[j?j-1:j+1],next=light[j+1<light.size()?j+1:j-1];
                float amount=smoothstepf(2,16,.5f*(prev+next)-light[j])*s.wash;
                if(amount>.01f)
                    for(int i=borders[j]+1;i<=borders[j+1];++i)
                        gTriangle(wash,hub,rim[i-1],rim[i],amount);
            }
            boxBlurH(wash,1);boxBlurV(wash,1);
        }
    }
    for(int i:selected){
        GPos d=rim[i]-hub;
        gStroke(ink,hub+d*(s.folds==3?.10f:.09f),rim[i],.55f*scale,
                s.ribAmount*(s.folds==3?.49f+.24f*smoothstepf(3,24,strength[i]):.42f+.46f*smoothstepf(3,24,strength[i])));
    }
    for(int i=1;i<=count;++i){
        gTriangle(mask,hub,rim[i-1],rim[i]);
        if(s.folds==3)gStroke(ink,rim[i-1],rim[i],.54f*scale,.91f*s.ribAmount);
        else if(!rimInk.empty() && rimInk[i]>.04f)
            gStroke(ink,rim[i-1],rim[i],.56f*scale,.9f*s.ribAmount*rimInk[i]);
    }
    if(s.folds==3){gStroke(ink,a,hub,.62f*scale,.93f*s.ribAmount);gStroke(ink,b,hub,.55f*scale,.84f*s.ribAmount);}
    if(s.folds==3 && s.motif>0)gOvalPrint(src,s,mask,trim,scale);
    boxBlurH(mask,std::max(1,int(scale)));boxBlurV(mask,std::max(1,int(scale)));
}
} // namespace ztgenga
