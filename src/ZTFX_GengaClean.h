#pragma once
#include "ZTFX_GengaStructure.h"

namespace ztgenga {
struct GInkArc {GPos start{},middle{},end{};};
struct GInkMaterial {
    GPos lo{},hi{};std::array<GPos,4> sample{};GPos reject{};
};
struct GInkEye {GPos left{},right{},iris{};};
struct GCleanDrawing {
    std::array<GInkMaterial,3> materials{};std::array<GInkEye,2> eyes{};
    float merge=0,eyeInk=0,secondary=0,secondaryRGB[3]={48,46,50};
    float amount=0,limit=0,accent=0;
    std::array<GInkArc,17> arcs{};
    std::array<GPos,12> subject{},garment{};
    std::array<GPos,8> backgroundCast{};
};

// Rasterize a loose inclusion area without drawing its perimeter. The polygon
// confines the search for source strokes and can extend beyond the frame.
template<size_t K>
inline void gInkArea(const std::array<GPos,K>& points,Plane& area){
    std::array<GPos,K> p;
    for(size_t i=0;i<K;++i)p[i]=gBufferPoint(points[i],area.w,area.h);
    for(int y=0;y<area.h;++y){
        std::array<float,K> xs;int n=0;
        for(size_t j=0;j<K;++j){GPos a=p[j],b=p[(j+1)%K];
            if((a.y>y)!=(b.y>y))xs[n++]=a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y);
        }
        std::sort(xs.begin(),xs.begin()+n);
        for(int j=0;j+1<n;j+=2)for(int x=std::max(0,int(std::ceil(xs[j])));x<=std::min(area.w-1,int(xs[j+1]));++x)area.at(x,y)=1;
    }
}

inline GPos gInkUnit(GPos v){return v*(1.f/std::max(.0001f,gLength(v)));}

// Link non-maximum-suppressed edges along their tangent. Each connected run
// gets one pencil stroke. Short codec fragments and isolated peaks drop out.
inline Plane gContinuousInk(const Img& src,const Plane& slope,const Plane& nx,const Plane& ny,float scale){
    const int w=slope.w,h=slope.h;
    Plane ink;ink.init(w,h);
    std::vector<float> strength(size_t(w)*h);
    std::vector<GPos> nodes(strength.size());
    std::vector<int> order;
    const float sample=std::max(1.f,1.5f*scale);
    for(int y=1;y<h-1;++y)for(int x=1;x<w-1;++x){
        const int i=y*w+x;float peak=slope.v[i];if(peak<.85f)continue;
        GPos normal{nx.v[i],ny.v[i]},p{float(x),float(y)};
        float l=gPlaneTap(slope,p-normal*sample),r=gPlaneTap(slope,p+normal*sample);
        if(peak<l||peak<=r)continue;
        float delta=.5f*(r-l)/std::max(.0001f,2*peak-l-r)*sample;
        nodes[i]=p+normal*clampf(delta,-.65f,.65f);
        strength[i]=peak;order.push_back(i);
    }
    std::stable_sort(order.begin(),order.end(),[&](int a,int b){return strength[a]>strength[b];});
    std::vector<uint8_t> used(strength.size());
    auto walk=[&](int seed,GPos heading){
        std::vector<int> path;int i=seed;
        for(;;){
            int x=i%w,y=i/w,best=-1;float score=-1e6f;
            for(int v=std::max(1,y-2);v<=std::min(h-2,y+2);++v)for(int u=std::max(1,x-2);u<=std::min(w-2,x+2);++u){
                int j=v*w+u;if(used[j]||strength[j]<=0)continue;
                GPos d=nodes[j]-nodes[i];float len=gLength(d);if(len<.3f||len>2.65f)continue;
                float forward=gDot(d,heading)/len,agree=std::fabs(nx.v[i]*nx.v[j]+ny.v[i]*ny.v[j]);
                if(forward<.43f||agree<.46f)continue;
                float quality=3.4f*forward+2.1f*agree-.90f*len+.12f*std::log1p(strength[j]);
                if(quality>score){score=quality;best=j;}
            }
            if(best<0)break;
            GPos tangent{-ny.v[best],nx.v[best]};
            if(gDot(tangent,heading)<0)tangent=tangent*(-1);
            heading=gInkUnit(tangent+gInkUnit(nodes[best]-nodes[i]));
            i=best;used[i]=1;path.push_back(i);
        }
        return path;
    };
    for(int seed:order){
        if(used[seed]||strength[seed]<1.65f)continue;
        used[seed]=1;GPos tangent{-ny.v[seed],nx.v[seed]};
        auto left=walk(seed,tangent),right=walk(seed,tangent*(-1));
        std::reverse(left.begin(),left.end());left.push_back(seed);left.insert(left.end(),right.begin(),right.end());
        const int count=int(left.size());if(count<3)continue;
        float length=0,sum=0;
        for(int k=0;k<count;++k){sum+=std::min(24.f,strength[left[k]]);if(k)length+=gLength(nodes[left[k]]-nodes[left[k-1]]);}
        float mean=sum/count;
        if(length<scale*(mean>11?5.f:mean>4?9.f:17.f))continue;
        // Smooth along the stroke. Turning corners keeps its silhouette;
        // smoothing across the image would also grow a second parallel edge.
        int span=std::max(2,int(4.2f*scale));GPos last{};
        for(int k=0;k<count;++k){GPos q{};float sumW=0;
            for(int a=-span;a<=span;++a){int j=std::max(0,std::min(count-1,k+a));float weight=float(span+1-std::abs(a));q=q+nodes[left[j]]*weight;sumW+=weight;}
            q=q*(1.f/sumW);
            if(k){
                float pressure=(.40f+.55f*smoothstepf(1.4f,12.f,mean))*(.60f+.40f*smoothstepf(0,3.f*scale,float(std::min(k,count-k))));
                gStroke(ink,last,q,.56f*scale,pressure);
            }
            last=q;
        }
    }
    return ink;
}

// Search a curved strip in the source's RGB channels. Low-contrast lines in
// dark hair can have more chroma evidence than luminance evidence.
inline void gInkArc(const Img& src,const GInkArc& guide,Plane& line,Plane& erase,float scale,
                    std::vector<GPos>* measured=nullptr){
    GPos a=gBufferPoint(guide.start,src.w,src.h),m=gBufferPoint(guide.middle,src.w,src.h),b=gBufferPoint(guide.end,src.w,src.h);
    float len=gLength(a-m)+gLength(m-b);if(len<9*scale||gLength(b-a)<5*scale)return;
    GPos c=m*2-(a+b)*.5f;
    int steps=std::max(10,std::min(1500,int(len/scale))),span=std::min(14,std::max(4,int(len/scale*.15f))),bins=2*span+1;
    std::vector<GPos> centers(steps+1),normals(steps+1);std::vector<int> back((steps+1)*bins),path(steps+1);
    std::vector<float> scores(back.size()),prev(bins),next(bins);
    for(int i=0;i<=steps;++i){
        float t=float(i)/steps,v=1-t;centers[i]=a*(v*v)+c*(2*t*v)+b*(t*t);
        GPos d=gInkUnit((c-a)*v+(b-c)*t);normals[i]={-d.y,d.x};
        for(int k=0;k<bins;++k){
            float off=(k-span)*scale;GPos normal=normals[i],p=centers[i]+normal*off;
            auto l=gSource(src,p-normal*2*scale),r=gSource(src,p+normal*2*scale),o=gSource(src,p);
            float contrast=gRgbStep(l,r),valley=std::max(0.f,std::min(gBandLuma(l),gBandLuma(r))-gBandLuma(o));
            float level=.5f*(gBandLuma(l)+gBandLuma(r));
            float signal=std::min(20.f,contrast+1.15f*valley)/(.56f+.006f*level);
            scores[i*bins+k]=signal;
            float best=prev[k];int from=k;
            for(int j=std::max(0,k-1);j<=std::min(bins-1,k+1);++j){
                float q=prev[j]-1.3f*std::abs(j-k);if(q>best){best=q;from=j;}
            }
            next[k]=best+signal-(.31f+.8f*std::pow(std::fabs(2*t-1),5.f))*std::abs(k-span);
            back[i*bins+k]=from;
        }
        prev.swap(next);
    }
    path[steps]=int(std::max_element(prev.begin(),prev.end())-prev.begin());
    for(int i=steps;i>0;--i)path[i-1]=back[i*bins+path[i]];
    int supported=0;float signal=0;
    for(int i=0;i<=steps;++i){float q=scores[i*bins+path[i]];supported+=q>1.05f;signal+=q;}
    if(supported<.40f*steps || signal/(steps+1)<1.6f)return;
    int smooth=std::max(4,std::min(18,steps/5));GPos last{};
    for(int i=0;i<=steps;++i){float sum=0,weight=0;
        for(int j=-smooth;j<=smooth;++j){float w=float(smooth+1-std::abs(j));sum+=w*(path[std::max(0,std::min(steps,i+j))]-span);weight+=w;}
        float t=float(i)/steps;GPos q=centers[i]+normals[i]*(scale*sum/weight);
        if(measured)measured->push_back(q);
        else if(i){float pressure=.18f+.82f*smoothstepf(0,std::min(.06f,2.6f*scale/len),std::min(t,1-t));
            gStroke(erase,last,q,3.6f*scale,.98f);gStroke(line,last,q,.65f*scale,pressure);}
        last=q;
    }
}
}
namespace ztgenga {
inline GRgb gInkPaintAt(const Img& src,GPos p,float scale){
    GRgb result{};for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
        GRgb v=gSource(src,p+GPos{float(x),float(y)}*scale);
        result.r+=v.r/9;result.g+=v.g/9;result.b+=v.b/9;
    }return result;
}
inline void gMergeInkMaterial(const Img& src,const GInkMaterial& region,float scale,Plane& clear,Plane& outline,int material){
    int w=src.w,h=src.h;
    GPos a=gBufferPoint(region.lo,w,h),b=gBufferPoint(region.hi,w,h);
    int x0=std::max(0,int(a.x)),x1=std::min(w-1,int(b.x)),y0=std::max(0,int(a.y)),y1=std::min(h-1,int(b.y));
    if(x1-x0<8*scale || y1-y0<8*scale)return;
    std::array<GRgb,4> palette;std::array<GPos,4> points;
    for(int i=0;i<4;++i){points[i]=gBufferPoint(region.sample[i],w,h);palette[i]=gInkPaintAt(src,points[i],scale);}
    GRgb outside=gInkPaintAt(src,gBufferPoint(region.reject,w,h),scale);
    std::vector<uint8_t> paint(size_t(w)*h);
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
        auto p=src.row(y)[x];if(!p.alpha)continue;GRgb c{float(p.red),float(p.green),float(p.blue)};
        float nearest=1e5f;
        for(int i=0;i<4;++i)for(int j=i+1;j<4;++j)
            nearest=std::min(nearest,gPaintDistance(c,palette[i],palette[j],-.05f,1.05f));
        float reject=gPaintDistance(c,outside,outside,0,0);
        if(nearest<std::min(11.f+.08f*gBandLuma(c),.84f*reject))paint[size_t(y)*w+x]=255;
    }
    int rad=std::max(1,int(2.15f*scale+.5f));gMorph(paint,w,h,rad,true);gMorph(paint,w,h,rad,false);
    // Keep only islands of this material that touch a supplied paint sample.
    std::vector<uint8_t> kept(paint.size());
    for(GPos point:points){
        int x=int(clampf(point.x,0,w-1.f)),y=int(clampf(point.y,0,h-1.f));
        if(kept[size_t(y)*w+x])continue;
        auto part=paint;gComponent(part,w,h,point);
        for(size_t i=0;i<part.size();++i)kept[i]|=part[i];
    }
    if(material==2){
        Plane matte=gFeather(kept,w,h,std::max(1,rad/2)),edge;edge.init(w,h);
        gMaterialContour(src,matte,edge,scale);
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
            size_t i=size_t(y)*w+x;
            float inset=float(std::min({x-x0,x1-x,y-y0,y1-y}));
            outline.v[i]=std::max(outline.v[i],edge.v[i]*smoothstepf(2*scale,8*scale,inset));
        }
        gMorph(kept,w,h,rad,true);
    }
    if(material!=2 && gBandLuma(palette[2])>gBandLuma(palette[0])+35){
        float high=gBandLuma(palette[2]),base=gBandLuma(palette[0]);
        std::vector<uint8_t> glints(kept.size());
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
            GPos delta=GPos{float(x),float(y)}-points[2];
            if(std::fabs(delta.x)>.40f*(x1-x0)||std::fabs(delta.y)>.13f*(y1-y0))continue;
            auto c=gSource(src,{float(x),float(y)});
            if(gBandLuma(c)>lerpf(base,high,.53f) && gPaintDistance(c,palette[0],palette[2],.35f,1.5f)<32)
                glints[size_t(y)*w+x]=255;
        }
        gMorph(glints,w,h,std::max(2,int(4*scale)),true);
        for(size_t i=0;i<glints.size();++i)if(glints[i])clear.v[i]=1;
    }
    // A colour classifier is evidence for an interior, never a newly
    // drawn boundary. Preserve the source contours at the silhouette.
    if(material!=2)gMorph(kept,w,h,std::max(1,int(1.8f*scale)),false);
    Plane interior=gFeather(kept,w,h,std::max(1,rad/2));
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
        size_t i=size_t(y)*w+x;
        float dist=float(std::min({x-x0,x1-x,y-y0,y1-y}));
        float taper=smoothstepf(1*scale,7*scale,dist);
        clear.v[i]=std::max(clear.v[i],interior.v[i]*taper);
    }
}

// A lash is a dark ridge across a skin/eye opening. Fit one continuous
// centerline and locate the iris in the photographed eye's own pigment.
inline void gLidInk(const Img& src,const GInkEye& eye,float scale,Plane& clear,Plane& pencil){
    int w=src.w,h=src.h;GPos a=gBufferPoint(eye.left,w,h),b=gBufferPoint(eye.right,w,h),iris=gBufferPoint(eye.iris,w,h);
    GPos u=b-a;float len=gLength(u);if(len<5*scale || len>240*scale)return;
    u=u*(1/len);GPos down{-u.y,u.x};if(down.y<0)down=down*(-1);
    float irisDepth=gDot(iris-a,down);const bool open=irisDepth>1.7f*scale;
    int steps=std::max(8,int(len/scale)),span=std::max(3,std::min(12,int(.22f*len/scale))),bins=2*span+1;
    std::vector<int> back((steps+1)*bins),path(steps+1);std::vector<float> previous(bins),next(bins);
    float totalSignal=0;
    for(int i=0;i<=steps;++i){
        float t=float(i)/steps;GPos p=a+(b-a)*t;
        for(int k=0;k<bins;++k){
            GPos q=p+down*((k-span)*scale);
            float v=gBandLuma(gSource(src,q)),above=gBandLuma(gSource(src,q-down*2*scale)),below=gBandLuma(gSource(src,q+down*3*scale));
            float support=clampf((above-v)*.38f+(below-v)*.72f,-15,36);
            int from=k;float best=previous[k];
            for(int j=std::max(0,k-1);j<=std::min(bins-1,k+1);++j){
                float score=previous[j]-2*std::abs(j-k);if(score>best){from=j;best=score;}}
            next[k]=best+support-.70f*std::abs(k-span);back[i*bins+k]=from;
        }previous.swap(next);
    }
    path[steps]=int(std::max_element(previous.begin(),previous.end())-previous.begin());
    totalSignal=previous[path[steps]]/(steps+1);
    if(totalSignal<1.8f)return;
    for(int i=steps;i>0;--i)path[i-1]=back[i*bins+path[i]];
    std::vector<GPos> lash(steps+1);GPos last{};
    for(int i=0;i<=steps;++i){
        float t=float(i)/steps,off=0,weight=0;
        for(int j=-4;j<=4;++j){float v=float(5-std::abs(j));off+=v*(path[std::max(0,std::min(steps,i+j))]-span);weight+=v;}
        lash[i]=a+(b-a)*t+down*(scale*off/weight);
    }
    // Smooth the dark strip as one upper lid. Local searches sometimes
    // follow an isolated glint for a few samples in otherwise continuous ink.
    GPos first=lash.front(),end=lash.back();
    float bendSum=0,bendWeight=0;
    for(int i=1;i<steps;++i){float t=float(i)/steps,weight=4*t*(1-t);
        bendSum+=weight*gDot(lash[i]-(first+(end-first)*t),down);bendWeight+=weight*weight;}
    float bend=bendSum/std::max(.01f,bendWeight);
    for(int i=0;i<=steps;++i){float t=float(i)/steps;lash[i]=first+(end-first)*t+down*(4*t*(1-t)*bend);}
    int irisIndex=std::max(0,std::min(steps,int(gDot(iris-a,u)*steps/len+.5f)));
    if(open)irisDepth=clampf(gDot(iris-lash[irisIndex],down),.155f*len,.38f*len);
    // The opening is smooth even where the digital eyelash is rectangular.
    // Sample the lower edge underneath the lash, then fit its overall arch.
    float arch=0,weights=0;
    for(int i=1;i<steps;++i){
        float t=float(i)/steps,shape=std::sin(kPI*t);
        if(shape<.30f)continue;
        float expected=std::max(4*scale,2.05f*irisDepth)*std::pow(shape,.67f);
        float best=-1,depth=expected;
        for(float z=.57f*expected;z<1.5f*expected+scale;z+=std::max(.4f,.5f*scale)){
            GPos q=lash[i]+down*z;
            float contrast=gRgbStep(gSource(src,q-down*1.5f*scale),gSource(src,q+down*1.5f*scale));
            float score=std::min(32.f,contrast)-1.2f*std::fabs(z-expected)/scale;
            if(score>best){best=score;depth=z;}
        }
        float weight=(2+std::max(0.f,best))*shape;
        arch+=weight*depth/std::pow(shape,.67f);weights+=weight;
    }
    arch=clampf(arch/std::max(1.f,weights),2*scale,.55f*len);
    std::vector<GPos> lower(steps+1);
    for(int i=0;i<=steps;++i){
        float t=float(i)/steps,shape=std::max(0.f,std::sin(kPI*t));
        lower[i]=lash[i]+down*(open?arch*std::pow(shape,.67f):0);
        if(i){
            GPos p=lash[i-1],q=lash[i],lo=lower[i],prior=lower[i-1];
            gStroke(clear,(p+prior)*.5f,(q+lo)*.5f,.5f*gLength(lo-q)+3.2f*scale,1);
            gStroke(pencil,p,q,(.48f+.93f*shape)*scale,.83f+.17f*shape);
            if(open)gStroke(pencil,prior,lo,.47f*scale,(.23f+.54f*shape)*smoothstepf(0,.12f,t));
        }
    }
    if(open){
        // Eyebrow pigment is sometimes visible only in short gaps between
        // bangs. Fit its height and slope to the supported dark valleys.
        float sumW=0,sumT=0,sumTT=0,sumZ=0,sumTZ=0;int good=0;
        std::vector<float> evidence(steps+1);
        for(int k=0;k<=steps;++k){
            float t=float(k)/steps,guess=.42f*len+.08f*len*std::sin(kPI*t);
            float best=-1,depth=guess;
            for(float z=.25f*len;z<=.75f*len;z+=std::max(.4f,.65f*scale)){
                GPos q=lash[k]-down*z;
                float mid=gBandLuma(gSource(src,q));
                float above=gBandLuma(gSource(src,q-down*(2.2f*scale))),below=gBandLuma(gSource(src,q+down*(2.2f*scale)));
                float valley=std::min(above,below)-mid;
                float score=std::min(30.f,valley)-.45f*std::fabs(z-guess)/scale;
                if(score>best){best=score;depth=z;evidence[k]=std::max(0.f,valley);}
            }
            if(evidence[k]<3.4f)continue;
            ++good;float weight=std::min(16.f,evidence[k]);
            float z=depth-.09f*len*std::sin(kPI*t);
            sumW+=weight;sumT+=weight*t;sumTT+=weight*t*t;sumZ+=weight*z;sumTZ+=weight*t*z;
        }
        float determinant=sumW*sumTT-sumT*sumT;
        if(good>.24f*steps && determinant>.01f){
            float intercept=(sumZ*sumTT-sumT*sumTZ)/determinant;
            float slope=(sumW*sumTZ-sumT*sumZ)/determinant;
            int pad=std::max(2,steps/10);GPos prev{};
            for(int k=0;k<=steps;++k){
                float t=float(k)/steps,depth=clampf(intercept+slope*t+.09f*len*std::sin(kPI*t),.23f*len,.78f*len);
                GPos q=lash[k]-down*depth;float peaks=0;
                for(int j=std::max(0,k-pad);j<=std::min(steps,k+pad);++j)peaks=std::max(peaks,evidence[j]);
                if(k&&peaks>3.4f){
                    gStroke(clear,prev,q,1.65f*scale,.88f);
                    gStroke(pencil,prev,q,.47f*scale,.78f*(.35f+.65f*std::sin(kPI*t)));
                }
                prev=q;
            }
        }
    }
    if(!open)return;
    // Fit both iris sides to colour changes in the middle of the opening.
    // A single ellipse through those measurements also spans painted glints.
    float center=gDot(iris-a,u);
    float guess=clampf(.24f*len,2.f*scale,.36f*len),side[2]={-guess,guess};
    for(int sign:{-1,1}){
        float best=-1;
        for(float z=.47f*guess;z<=1.5f*guess;z+=std::max(.4f,.50f*scale)){
            float pos=center+sign*z;if(pos<.06f*len||pos>.94f*len)continue;
            int ix=std::max(0,std::min(steps,int(pos*steps/len+.5f)));float evidence=0;
            for(float d:{.35f,.5f,.65f}){
                GPos q=lash[ix]+(lower[ix]-lash[ix])*d;
                evidence+=gRgbStep(gSource(src,q-u*scale),gSource(src,q+u*scale));
            }
            float score=std::min(32.f,evidence/3)-1.30f*std::fabs(z-guess)/scale;
            if(score>best){best=score;side[sign>0]=sign*z;}
        }
    }
    center+=(side[0]+side[1])*.5f;
    int ix=std::max(0,std::min(steps,int(center*steps/len+.5f)));
    float rx=std::max(1.4f*scale,(side[1]-side[0])*.5f);
    float height=gDot(lower[ix]-lash[ix],down);
    GPos centerPt=lash[ix]+down*(height*.43f);
    float ry=std::max(height*.61f,rx*1.10f);
    bool connected=false;
    for(int i=0;i<=72;++i){
        float angle=2*kPI*i/72.f;
        GPos q=centerPt+u*(rx*std::cos(angle))+down*(ry*std::sin(angle));
        int k=std::max(0,std::min(steps,int(gDot(q-a,u)*steps/len+.5f)));
        bool inside=gDot(q-lash[k],down)>=-.2f*scale && gDot(lower[k]-q,down)>=-.3f*scale;
        if(inside && connected)gStroke(pencil,last,q,.53f*scale,.91f);
        last=q;connected=inside;
    }
    // An interior mark needs a measured dark pigment minimum inside the iris.
    float strongest=0,pupilX=0;
    for(float x=-.45f*rx;x<=.45f*rx;x+=std::max(.5f,.50f*scale)){
        float sum=0;
        for(float f:{.38f,.51f,.64f}){
            GPos q=lash[ix]+down*(height*f)+u*x;
            float mid=gBandLuma(gSource(src,q));
            float l=gBandLuma(gSource(src,q-u*(.38f*rx))),r=gBandLuma(gSource(src,q+u*(.38f*rx)));
            sum+=std::min(l,r)-mid;
        }
        if(sum>strongest){strongest=sum;pupilX=x;}
    }
    if(strongest>8 && rx>2.8f*scale){
        GPos p=lash[ix]+u*pupilX+down*(.29f*height);
        GPos q=p+down*(.47f*height);
        gStroke(pencil,p,q,.43f*scale,.72f*smoothstepf(7,32,strongest));
    }

    float bright=0,glintX=0;
    for(float x=-.50f*rx;x<=.50f*rx;x+=std::max(.4f,.5f*scale)){
        float response=0;
        for(float f:{.35f,.48f,.61f}){
            GPos q=lash[ix]+down*(height*f)+u*x;
            float mid=gBandLuma(gSource(src,q));
            float low=gBandLuma(gSource(src,q-u*(.35f*rx))),high=gBandLuma(gSource(src,q+u*(.35f*rx)));
            response+=mid-std::max(low,high);
        }
        if(response>bright){bright=response;glintX=x;}
    }
    if(bright>30 && rx>3.2f*scale){
        GPos top=lash[ix]+u*(glintX-scale)+down*(.30f*height);
        GPos mid=top-u*(.45f*scale)+down*(.18f*height),bottom=mid+u*scale+down*(.15f*height);
        float pressure=.65f*smoothstepf(25,72,bright);
        gStroke(pencil,top,mid,.40f*scale,pressure);gStroke(pencil,mid,bottom,.40f*scale,pressure);
    }

}
}
namespace ztgenga {
// Fit one closed silhouette to a loosely marked piece of cloth. The search
// follows measured paint transitions around the garment, including dark folds
// that open onto the image border. This avoids filling between separate cels.
inline bool gFittedGarment(const Img& src,const std::array<GPos,12>& seed,float scale,Plane& fill,Plane& ink){
    std::array<GPos,12> knots;
    float perimeter=0,area=0;
    for(int k=0;k<12;++k)knots[k]=gBufferPoint(seed[k],src.w,src.h);
    for(int k=0;k<12;++k){auto a=knots[k],b=knots[(k+1)%12];perimeter+=gLength(b-a);area+=a.x*b.y-b.x*a.y;}
    if(perimeter<40*scale||std::fabs(area)<150*scale*scale)return false;
    std::vector<GPos> p;
    for(int k=0;k<12;++k){
        GPos a=knots[(k+11)%12],b=knots[k],c=knots[(k+1)%12],d=knots[(k+2)%12];
        int count=std::max(1,std::min(400,int(gLength(c-b)/std::max(scale,1.f))));
        for(int i=0;i<count;++i){float t=float(i)/count,v=1-t;
            // Short tangents retain pointed cuffs while rounding the elbow.
            p.push_back(b*(v*v*(1+2*t))+c*(t*t*(3-2*t))+(c-a)*(.35f*t*v*v)-(d-b)*(.35f*t*t*v));}
    }
    int n=int(p.size());constexpr int span=10,bins=2*span+1;
    std::vector<GPos> normals(n),trace(n);std::vector<int> back(size_t(n)*bins),path(n);
    std::vector<float> prev(bins),next(bins),support(size_t(n)*bins);
    for(int i=0;i<n;++i){
        GPos dir=gInkUnit(p[(i+1)%n]-p[(i+n-1)%n]);normals[i]={-dir.y,dir.x};
        for(int k=0;k<bins;++k){
            GPos q=p[i]+normals[i]*((k-span)*scale);
            auto a=gSource(src,q-normals[i]*2*scale),b=gSource(src,q+normals[i]*2*scale);
            float evidence=std::min(35.f,gRgbStep(a,b));
            int from=k;float best=prev[k];
            for(int j=std::max(0,k-2);j<=std::min(bins-1,k+2);++j){
                float score=prev[j]-2.45f*std::abs(j-k);if(score>best){best=score;from=j;}}
            next[k]=best+evidence-.53f*std::abs(k-span);support[i*bins+k]=evidence;back[i*bins+k]=from;
        }prev.swap(next);
    }
    path.back()=int(std::max_element(prev.begin(),prev.end())-prev.begin());
    for(int i=n-1;i>0;--i)path[i-1]=back[i*bins+path[i]];
    int matches=0;for(int i=0;i<n;++i)matches+=support[i*bins+path[i]]>4;
    if(matches<.43f*n)return false;
    for(int i=0;i<n;++i){
        float offset=0,weight=0;for(int j=-6;j<=6;++j){
            float v=float(7-std::abs(j));offset+=v*(path[(i+n+j)%n]-span);weight+=v;}
        trace[i]=p[i]+normals[i]*(offset*scale/weight);
    }
    for(int y=0;y<src.h;++y){std::vector<float> cuts;
        for(int k=0;k<n;++k){auto a=trace[k],b=trace[(k+1)%n];
            if((a.y>y)!=(b.y>y))cuts.push_back(a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y));}
        std::sort(cuts.begin(),cuts.end());
        for(size_t k=0;k+1<cuts.size();k+=2)for(int x=std::max(0,int(std::floor(cuts[k])));x<=std::min(src.w-1,int(std::ceil(cuts[k+1])));++x)
            fill.at(x,y)=saturate(std::min(x-cuts[k],cuts[k+1]-x)+.5f);
    }
    for(int i=0;i<n;++i){
        auto a=trace[i],b=trace[(i+1)%n];float evidence=0;
        for(int j=-3;j<=3;++j){int k=(i+n+j)%n;evidence+=support[k*bins+path[k]]/7;}
        gStroke(ink,a,b,.64f*scale,.57f+.38f*smoothstepf(2,13,evidence));
    }
    return true;
}
}
