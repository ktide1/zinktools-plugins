// Registered, source-derived cel boundaries and garment junctions.
#pragma once
#include "ZTFX_GengaStructure.h"
namespace ztgenga {
inline float gBandLuma(GRgb c){return .26f*c.r+.57f*c.g+.17f*c.b;}

// Zero-mean correlation tolerates the animated lighting in the finished plate.
inline GPos gTrackEarlier(const Img& earlier,const Img& now,GPos anchor,float scale,float* confidence=nullptr){
    if(confidence)*confidence=0;
    if(earlier.w!=now.w || earlier.h!=now.h)return {};
    const int x=int(anchor.x*now.w+.5f),y=int(anchor.y*now.h+.5f);
    const int stride=std::max(1,int(2*scale+.5f)),radius=7*stride;
    if(x-radius<0 || x+radius>=now.w || y-radius<0 || y+radius>=now.h)return {};
    double av[3]={},energy=0;std::array<std::array<float,3>,225> patch{};
    int i=0;
    for(int v=-radius;v<=radius;v+=stride)for(int u=-radius;u<=radius;u+=stride){
        const auto& p=earlier.row(y+v)[x+u];patch[i]={float(p.red),float(p.green),float(p.blue)};
        for(int c=0;c<3;++c)av[c]+=patch[i][c];++i;
    }
    for(auto& p:patch)for(int c=0;c<3;++c){p[c]-=float(av[c]/225);energy+=p[c]*p[c];}
    if(energy<225*12)return {};
    int dx=0,dy=0;double best=-1;
    struct Candidate {int x,y;double score;};
    std::vector<Candidate> coarse;
    auto consider=[&](int a,int b,bool retain){
        if(x+a-radius<0||x+a+radius>=now.w||y+b-radius<0||y+b+radius>=now.h)return;
        double sums[3]={},sq=0,cross=0;int k=0;
        for(int v=-radius;v<=radius;v+=stride)for(int u=-radius;u<=radius;u+=stride){
            const auto& p=now.row(y+b+v)[x+a+u];const float q[3]={float(p.red),float(p.green),float(p.blue)};
            for(int c=0;c<3;++c){sums[c]+=q[c];sq+=q[c]*q[c];cross+=q[c]*patch[k][c];}++k;
        }
        for(auto t:sums)sq-=t*t/225;
        double score=cross/std::sqrt(std::max(1.,energy*sq))-.000025*(std::abs(a)+std::abs(b))/scale;
        if(retain)coarse.push_back({a,b,score});
        if(score>best){best=score;dx=a;dy=b;}
    };
    const int step=std::max(2,int(3*scale)),rx=int(48*scale),ry=int(24*scale);
    for(int b=-ry;b<=ry;b+=step)for(int a=-rx;a<=rx;a+=step)consider(a,b,true);
    // Repeated folds can score higher on the coarse grid than the correct
    // off-grid displacement. Refine several peaks before choosing a match.
    const size_t peaks=std::min<size_t>(6,coarse.size());
    std::partial_sort(coarse.begin(),coarse.begin()+peaks,coarse.end(),
                      [](const Candidate& a,const Candidate& b){return a.score>b.score;});
    for(size_t i=0;i<peaks;++i){
        auto peak=coarse[i];
        for(int b=peak.y-step;b<=peak.y+step;++b)for(int a=peak.x-step;a<=peak.x+step;++a)consider(a,b,false);
    }
    if(confidence)*confidence=float(best);
    return best>.55?GPos{float(dx),float(dy)}:GPos{};
}

// Each row may move either boundary to a strong paint edge. The horizontal
// search widths constrain the subject without specifying its silhouette.
inline void gFrontCel(const Img& earlier,const GStructure& s,Plane& coverage,Plane& outline,float scale){
    const int w=earlier.w,h=earlier.h;
    GPos upper=gBufferPoint(s.top,w,h),lower=gBufferPoint(s.bottom,w,h);
    int y0=std::max(0,int(upper.y)),y1=std::min(h-1,int(lower.y));
    if(y1-y0<12*scale)return;
    std::vector<int> paths[2];
    for(int side=0;side<2;++side){
        int sign=side?1:-1;const int rows=y1-y0+1;
        std::vector<int8_t> back(size_t(rows)*w);std::vector<float> prev(w,-1e9f),next(w);
        const int maxStep=std::min(12,std::max(2,int(3*scale+.5f)));
        for(int y=y0;y<=y1;++y){
            std::fill(next.begin(),next.end(),-1e9f);
            float t=saturate((y-upper.y)/std::max(1.f,lower.y-upper.y)),cx=lerpf(upper.x,lower.x,t);
            float width=w*lerpf(s.upperWidth,s.lowerWidth,t),pred=cx+sign*width,band=width*.65f+8*scale;
            int first=std::max(0,int(pred-band)),last=std::min(w-1,int(pred+band));
            for(int x=first;x<=last;++x){
                if((x-cx)*sign<4*scale)continue;
                GPos q{float(x),float(y)};
                GRgb a=gSource(earlier,q-GPos{2*scale,0}),b=gSource(earlier,q+GPos{2*scale,0});
                float r=a.r-b.r,g=a.g-b.g,z=a.b-b.b,d=(x-pred)/band;
                float score=.19f*std::min(90.f,std::sqrt(r*r+g*g+z*z))-4*d*d;
                int bestX=x;float best=y==y0?0:prev[x];
                if(y>y0)for(int j=std::max(0,x-maxStep);j<=std::min(w-1,x+maxStep);++j){
                    float test=prev[j]-1.5f*std::abs(x-j);if(test>best){best=test;bestX=j;}
                }
                next[x]=best+score;back[size_t(y-y0)*w+x]=int8_t(bestX-x);
            }
            prev.swap(next);
        }
        int best=int(std::max_element(prev.begin(),prev.end())-prev.begin());
        if(prev[best]<1.2f*rows)return;
        paths[side].resize(rows);
        for(int i=rows-1;i>=0;--i){paths[side][i]=best;best+=back[size_t(i)*w+best];}
    }
    GPos prev[2]{};
    for(int y=y0;y<=y1;++y){
        int row=y-y0;GPos p[2];
        for(int side=0;side<2;++side){
            float x=0;for(int k=-2;k<=2;++k)x+=paths[side][std::max(0,std::min(y1-y0,row+k))];
            p[side]={x/5,float(y)};
        }
        if(p[1].x<=p[0].x)continue;
        for(int x=std::max(0,int(p[0].x-1));x<=std::min(w-1,int(p[1].x+1));++x)
            coverage.at(x,y)=saturate(std::min(x-p[0].x,p[1].x-x)+.5f);
        for(int side=0;side<2;++side){
            if(row)gStroke(outline,prev[side],p[side],.70f*scale,.95f);prev[side]=p[side];
        }
    }
}

inline Plane gHandPaint(const Img& src,const GStructure& s,float scale){
    int w=src.w,h=src.h;GPos palm=gBufferPoint(s.palm,w,h),tip=gBufferPoint(s.finger,w,h);
    GPos u=tip-palm;float reach=gLength(u);Plane empty;empty.init(w,h);
    if(reach<8*scale)return empty;
    u=u*(1/reach);GPos v{-u.y,u.x};
    GRgb a=gSource(src,palm),b=gSource(src,tip);
    if(gRgbStep(a,b)<12)return empty;
    auto residual=[](GRgb x,GRgb c){
        float r=x.r-c.r,g=x.g-c.g,b=x.b-c.b,mean=(r+g+b)/3;
        r-=mean;g-=mean;b-=mean;return std::sqrt(r*r+g*g+b*b)+.55f*std::fabs(mean);
    };
    std::vector<uint8_t> m(size_t(w)*h);
    for(int y=std::max(0,int(palm.y-2*reach));y<=std::min(h-1,int(palm.y+2*reach));++y)
        for(int x=std::max(0,int(palm.x-2*reach));x<=std::min(w-1,int(palm.x+2*reach));++x){
            GPos d=GPos{float(x),float(y)}-palm;float l=gDot(d,u)/reach,n=gDot(d,v)/reach;
            if(l<-.55f || l>1.72f || std::fabs(n)>.93f)continue;
            auto p=src.row(y)[x];GRgb c{float(p.red),float(p.green),float(p.blue)};
            bool palmTone=l<.64f && std::fabs(n)<.59f && residual(c,a)<36;
            bool fingerTone=l>-.08f && residual(c,b)<39;
            if(p.alpha && (palmTone||fingerTone))m[size_t(y)*w+x]=255;
        }
    int r=std::max(1,int(1.4f*scale));gMorph(m,w,h,r,true);gMorph(m,w,h,r,false);gComponent(m,w,h,palm);
    return gFeather(m,w,h,r);
}

// Compare registered exposures of the same garment. Lift detail only where
// the earlier paint is bright and the second plate still contains pale fabric.
inline Img gRecoveredFabric(const Img& first,const Img& other,const GStructure& s,
                            const Plane& subject,float scale,std::vector<PF_Pixel>& storage){
    int w=first.w,h=first.h;
    float confidence=0;
    GPos offset=gTrackEarlier(first,other,s.markA,scale,&confidence);
    if(confidence<=.55f)return first;
    Plane amount;amount.init(w,h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        size_t i=size_t(y)*w+x;if(subject.v[i]<=0)continue;
        int u=x+int(offset.x),v=y+int(offset.y);if(u<0||v<0||u>=w||v>=h)continue;
        auto p=first.row(y)[x],q=other.row(v)[u];
        float prior=.26f*p.red+.57f*p.green+.17f*p.blue,seen=.26f*q.red+.57f*q.green+.17f*q.blue;
        float samePaint=smoothstepf(75,142,seen)*(1-smoothstepf(87,146,float(q.blue)-q.red));
        amount.v[i]=s.recover*samePaint*smoothstepf(130,197,prior)*subject.v[i];
    }
    blurPlane(amount,std::max(1.f,2*scale));
    storage.resize(size_t(w)*h);Img out=first;out.base=storage.data();out.rowbytes=w*sizeof(PF_Pixel);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        int u=std::max(0,std::min(w-1,x+int(offset.x))),v=std::max(0,std::min(h-1,y+int(offset.y)));
        auto p=first.row(y)[x],q=other.row(v)[u];float t=amount.at(x,y);
        out.row(y)[x]={p.alpha,A_u_char(lerpf(p.red,q.red,t)+.5f),A_u_char(lerpf(p.green,q.green,t)+.5f),A_u_char(lerpf(p.blue,q.blue,t)+.5f)};
    }
    return out;
}

inline void gMeasuredLoop(const Img& src,GPos seed,float radius,float scale,Plane& lift,Plane& pencil){
    GPos c=gBufferPoint(seed,src.w,src.h);
    if(radius<3*scale || c.x<radius || c.y<radius || c.x>src.w-1-radius || c.y>src.h-1-radius)return;
    constexpr int count=64;std::array<float,count> bestRadius{},support{};
    int ok=0;float mean=0;
    for(int i=0;i<count;++i){
        float a=2*kPI*i/count;GPos dir{std::cos(a),std::sin(a)};float best=-1e5f;
        for(float r=.60f*radius;r<=1.36f*radius;r+=std::max(.5f,.6f*scale)){
            GPos at=c+dir*r;float k=gRgbStep(gSource(src,at-dir*(1.5f*scale)),gSource(src,at+dir*(1.5f*scale)));
            float merit=std::min(38.f,k)-.85f*std::fabs(r-radius)/scale;
            if(merit>best){best=merit;bestRadius[i]=r;support[i]=k;}
        }
        if(support[i]>4.5f)++ok;mean+=support[i]/count;
    }
    if(ok<.54f*count || mean<5.f)return;
    // Fit the low harmonics of the sampled radius, removing stair steps and
    // isolated high-contrast marks that run into the measured perimeter.
    float modes[5]={};
    for(int i=0;i<count;++i){float t=2*kPI*i/count,r=bestRadius[i]/count;
        modes[0]+=r;modes[1]+=2*r*std::cos(t);modes[2]+=2*r*std::sin(t);
        modes[3]+=2*r*std::cos(2*t);modes[4]+=2*r*std::sin(2*t);
    }
    GPos last{};
    for(int i=0;i<=count;++i){float t=2*kPI*i/count;
        float r=modes[0]+modes[1]*std::cos(t)+modes[2]*std::sin(t)+modes[3]*std::cos(2*t)+modes[4]*std::sin(2*t);
        GPos q=c+GPos{std::cos(t),std::sin(t)}*r;
        if(i){gTriangle(lift,c,last,q);gStroke(pencil,last,q,.58f*scale,.95f);gStroke(lift,last,q,1.9f*scale,1);}
        last=q;
    }
}

// The button sits behind the band. Retain the outside arch and search its
// interior for a shorter crescent supported by a second paint transition.
inline void gButtonReturn(const Img& src,const GStructure& s,float r,float scale,Plane& lift,Plane& line){
    int w=src.w,h=src.h;GPos center=gBufferPoint(s.fastenerSeed,w,h);
    GPos down=gBufferPoint(s.creaseB,w,h)-center;down=down*(1/std::max(1.f,gLength(down)));
    GPos right{down.y,-down.x};
    for(int y=std::max(0,int(center.y-2*r));y<=std::min(h-1,int(center.y+2*r));++y)
        for(int x=std::max(0,int(center.x-2*r));x<=std::min(w-1,int(center.x+2*r));++x){
            float z=gDot(GPos{float(x),float(y)}-center,down);
            float occluded=smoothstepf(.25f*r,.62f*r,z);
            line.at(x,y)*=1-occluded;lift.at(x,y)*=1-occluded;
        }
    if(*std::max_element(line.v.begin(),line.v.end())<.1f)return;
    constexpr int count=25;GPos path[count];float signal[count]={};
    for(int i=0;i<count;++i){
        float t=float(i)/(count-1),ang=kPI*(1.06f+t*1.01f);
        GPos d=right*std::cos(ang)+down*std::sin(ang);
        float best=-1,dist=.52f*r;
        for(float k=.28f*r;k<.72f*r;k+=std::max(.33f,.4f*scale)){
            GPos q=center+d*k+down*(.23f*r);
            float contrast=gRgbStep(gSource(src,q-d*scale),gSource(src,q+d*scale));
            float score=contrast-.6f*std::fabs(k-.50f*r)/scale;
            if(score>best){best=score;dist=k;signal[i]=contrast;}
        }
        path[i]=center+d*dist+down*(.23f*r);
    }
    GPos prev{};for(int i=0;i<count;++i){
        GPos q{};float k=0;for(int j=-2;j<=2;++j){int u=std::max(0,std::min(count-1,i+j));q=q+path[u];k+=signal[u];}
        q=q*.2f;if(i)gStroke(line,prev,q,.51f*scale,.84f*smoothstepf(1.2f,6,k/5));prev=q;
    }
}

inline Plane gCelShade(const Img& prior,int w,int h,float scale){
    std::vector<uint8_t> lum(size_t(w)*h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){auto p=prior.row(y)[x];
        lum[size_t(y)*w+x]=uint8_t(.26f*p.red+.57f*p.green+.17f*p.blue);}
    auto local=lum;gMorph(local,w,h,std::max(1,int(12*scale)),true);
    Plane shade;shade.init(w,h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        size_t i=size_t(y)*w+x;auto p=prior.row(y)[x];
        float cool=smoothstepf(31,94,float(p.blue)-p.red);
        shade.v[i]=cool*smoothstepf(43,90,lum[i])*(1-smoothstepf(140,194,lum[i]))*
                   (.08f+.92f*smoothstepf(14,62,float(local[i]-lum[i])));
    }
    boxBlurH(shade,1);boxBlurV(shade,1);return shade;
}

// Track both sides of the band. Its lower edge terminates at the observed
// sleeve crease and the nearby paint junction, even as the band changes tone.
// A second piece of cloth can continue below the band. Look for a long
// material boundary that actually exits its lower edge. Cap local contrast
// so that a short, bright highlight cannot pull the whole seam sideways.
inline void gCuffExit(const Img& src,GPos left,GPos right,GPos outward,float length,float scale,
                      Plane& clear,Plane& lines){
    GPos across=right-left;
    float width=gLength(across);if(width<6*scale || length<16*scale)return;
    GPos normal=across*(1/width),down{-normal.y,normal.x};
    if(gDot(down,outward)<0)down=down*(-1);
    float best=0;
    GPos bestStart{},bestDirection{};
    float bestBend=0;int bestSteps=0;
    for(int pick=2;pick<=8;++pick)for(int angle=-6;angle<=6;++angle)for(int bend=-1;bend<=1;++bend){
        GPos start=left+across*(pick*.10f),direction=down+normal*(angle*.055f);
        float curve=bend*.13f*width,evidence=0;int count=0,support=0;
        for(float d=3*scale;d<length;d+=2*scale){
            float t=d/length;
            GPos q=start+direction*d+normal*(4*curve*t*(1-t));
            if(q.x<2*scale||q.y<2*scale||q.x>=src.w-2*scale||q.y>=src.h-2*scale)break;
            float difference=gRgbStep(gSource(src,q-normal*2*scale),gSource(src,q+normal*2*scale));
            evidence+=std::min(16.f,difference);support+=difference>5;++count;
        }
        if(count<10 || support<.62f*count)continue;
        float score=evidence/count-.17f*std::abs(angle)-.25f*std::abs(bend);
        if(score>best){best=score;bestStart=start;bestDirection=direction;bestBend=curve;bestSteps=count;}
    }
    if(best<8)return;
    GPos last=bestStart;
    for(int i=1;i<=bestSteps*2+3;++i){
        float d=i*scale,t=d/length;GPos q=bestStart+bestDirection*d+normal*(4*bestBend*t*(1-t));
        gStroke(clear,last,q,1.85f*scale,.94f);
        gStroke(lines,last,q,.64f*scale,.91f);
        last=q;
    }
}
inline bool gJoinedBand(const Img& src,const GStructure& s,GPos& end,const GCuffEdge& binding,Plane& clear,Plane& lines,float scale,GPos& topCorner){
    const int w=src.w,h=src.h;
    GPos mid=gBufferPoint(s.bandSeed,w,h);
    GPos u=mid-gBufferPoint((s.lit+s.shade)*.5f,w,h);
    float len=gLength(u);if(len<10*scale)return false;u=u*(1/len);GPos v{-u.y,u.x};
    if(gDot(end-mid,v)<0)v=v*(-1);
    float depth=gDot(end-mid,v),leftGuess=-gDot(end-mid,u);
    if(depth<7*scale||depth>90*scale||leftGuess<3*scale||leftGuess>65*scale)return false;
    auto edge=[&](GPos p,GPos n){
        const auto a=gSource(src,p-n*1.8f*scale),b=gSource(src,p+n*1.8f*scale);
        return .5f*gRgbStep(a,b)+.5f*std::max(0.f,gBandLuma(b)-gBandLuma(a));
    };
    // Find the far limit of the dark material above the sample.
    float best=-1,top=-depth;
    for(float z=-1.30f*depth;z<-.46f*depth;z+=.5f*scale){
        float contrast=0;
        for(int k=-3;k<=3;++k)contrast+=gRgbStep(gSource(src,mid+v*(z-2*scale)+u*(k*scale)),
                                                  gSource(src,mid+v*(z+2*scale)+u*(k*scale)));
        float score=contrast/7-.18f*std::fabs(z+depth)/scale;
        if(score>best){best=score;top=z;}
    }
    if(best<3)return false;
    const int count=std::max(8,int((depth-top)/scale)),bins=std::min(90,std::max(8,int(2.3f*leftGuess/scale+9)));
    std::vector<GPos> side[2];
    for(int k=0;k<2;++k){
        int sign=k?1:-1;std::vector<float> before(bins),next(bins);std::vector<int> back((count+1)*bins);
        for(int i=0;i<=count;++i){
            float t=float(i)/count;GPos origin=mid+v*lerpf(top,depth,t);
            for(int j=0;j<bins;++j){
                float dist=(j+2)*scale;GPos q=origin+u*(sign*dist);
                float evidence=std::min(48.f,edge(q,u*float(sign)));
                float prior=.40f*std::fabs(dist-leftGuess)/scale;
                if(!k)prior+=4.f*smoothstepf(.70f,1.f,t)*std::fabs(dist-leftGuess)/scale;
                int prev=j;float maxV=before[j];
                for(int b=std::max(0,j-2);b<=std::min(bins-1,j+2);++b){
                    float vv=before[b]-2.5f*std::abs(b-j);if(vv>maxV){maxV=vv;prev=b;}
                }
                next[j]=maxV+evidence-prior;back[i*bins+j]=prev;
            }
            before.swap(next);
        }
        int j=int(std::max_element(before.begin(),before.end())-before.begin());if(before[j]<3.f*count)return false;
        side[k].resize(count+1);for(int i=count;i>=0;--i){
            side[k][i]=mid+v*lerpf(top,depth,float(i)/count)+u*(sign*(j+2)*scale);j=back[i*bins+j];
        }
        auto raw=side[k];
        for(int i=0;i<=count;++i){GPos sum{};
            for(int z=-3;z<=3;++z)sum=sum+raw[std::max(0,std::min(count,i+z))];side[k][i]=sum*(1.f/7);}
    }
    if(binding.valid){
        GPos tangent=binding.last-binding.first,normal{-tangent.y,tangent.x};
        float slope=gDot(normal,v);
        if(std::fabs(slope)>.35f*gLength(tangent)){
            for(int k=0;k<2;++k){
                int base=std::max(0,count-std::max(3,int(.16f*count)));
                GPos terminal=side[k].back();
                float shift=clampf(gDot(binding.first-terminal,normal)/slope,-7*scale,7*scale);
                for(int i=base;i<=count;++i)
                    side[k][i]=side[k][i]+v*(shift*smoothstepf(float(base),float(count),float(i)));
            }
            end=side[0].back();
        }
    }else side[0].back()=end;
    topCorner=side[0].front();
    for(int i=1;i<=count;++i){
        GPos a=side[0][i-1],b=side[1][i-1],c=side[1][i],d=side[0][i];
        gTriangle(clear,a,b,c);gTriangle(clear,a,c,d);
        gStroke(lines,a,d,.68f*scale,.98f);gStroke(lines,b,c,.68f*scale,.98f);
    }
    gStroke(lines,side[0].front(),side[1].front(),.60f*scale,.88f);
    gStroke(lines,end,side[1].back(),.67f*scale,.97f);
    gCuffExit(src,end,side[1].back(),v,1.75f*(depth-top),scale,clear,lines);
    if(binding.valid)gStroke(lines,side[1].back(),binding.first,.63f*scale,.93f);
    // Include the old paint-edge antialias under the replacement stroke.
    for(size_t i=0;i<lines.v.size();++i)clear.v[i]=std::max(clear.v[i],lines.v[i]);
    return true;
}

// A crease can disappear into its own paint shadow for several pixels. Fit
// one cubic to a connected run of measured valleys instead of inking the
// compression fragments independently. Two folds may share a junction.
inline bool gFittedCrease(const Img& src,const Plane& cloth,GPos a,GPos b,bool pinEnd,float scale,
                         Plane& erase,Plane& ink,GPos query,GPos& nearest,bool paired=false,bool cuffReturn=false){
    GPos axis=b-a;float len=gLength(axis);if(len<9*scale)return false;
    GPos n{-axis.y/len,axis.x/len};int steps=std::min(1024,std::max(12,int(len/scale)));
    int span=std::max(4,std::min(20,int(.18f*len/scale))),bins=span*2+1;
    std::vector<float> prior(bins),next(bins),signal((steps+1)*bins);
    std::vector<int> back(signal.size()),path(steps+1);
    for(int i=0;i<=steps;++i){float t=float(i)/steps;GPos p=a+axis*t;
        for(int k=0;k<bins;++k){float offset=(k-span)*scale;GPos q=p+n*offset;
            float c=gBandLuma(gSource(src,q)),l=gBandLuma(gSource(src,q-n*(2.8f*scale))),r=gBandLuma(gSource(src,q+n*(2.8f*scale)));
            float ridge=clampf(std::min(l,r)-c,0,24),step=std::min(35.f,std::fabs(l-r));
            float mask=std::max(gPlaneTap(cloth,q+n*scale),gPlaneTap(cloth,q-n*scale));
            float evidence=mask*(ridge+.17f*step);signal[i*bins+k]=evidence;
            int best=k;float cost=prior[k];
            for(int j=std::max(0,k-1);j<=std::min(bins-1,k+1);++j){
                float v=prior[j]-1.55f*std::abs(k-j);if(v>cost){cost=v;best=j;}}
            float anchor=pinEnd?2.3f*smoothstepf(.80f,1.f,t):0.f;
            next[k]=cost+evidence-(.16f+anchor)*std::abs(k-span);back[i*bins+k]=best;
        }
        prior.swap(next);
    }
    path[steps]=int(std::max_element(prior.begin(),prior.end())-prior.begin());
    for(int i=steps;i>0;--i)path[i-1]=back[i*bins+path[i]];
    float eq[4][5]={};int supported=0;
    for(int i=0;i<=steps;++i){
        float t=float(i)/steps,v=1-t,basis[4]={v*v*v,3*v*v*t,3*v*t*t,t*t*t};
        float sig=signal[i*bins+path[i]];if(sig>2)++supported;
        float weight=.20f+std::min(12.f,sig),off=(path[i]-span)*scale;
        if(pinEnd && i==steps){weight+=180;off=0;}
        for(int j=0;j<4;++j){
            for(int k=0;k<4;++k)eq[j][k]+=weight*basis[j]*basis[k];
            eq[j][4]+=weight*basis[j]*off;
        }
    }
    if(supported<.46f*steps)return false;
    for(int i=0;i<4;++i){
        float div=eq[i][i];if(std::fabs(div)<.0001f)return false;
        for(int k=i;k<5;++k)eq[i][k]/=div;
        for(int j=0;j<4;++j)if(j!=i){float factor=eq[j][i];for(int k=i;k<5;++k)eq[j][k]-=factor*eq[i][k];}
    }
    std::vector<GPos> seam(steps+1);
    float closest=1e15f;GPos last{},lastInner{};
    for(int i=0;i<=steps;++i){
        float t=float(i)/steps,v=1-t;
        float off=v*v*v*eq[0][4]+3*v*v*t*eq[1][4]+3*v*t*t*eq[2][4]+t*t*t*eq[3][4];
        if(pinEnd)off*=1-smoothstepf(.94f,1.f,t);
        GPos q=a+axis*t+n*off;seam[i]=q;float d=gDot(q-query,q-query);
        if(d<closest){closest=d;nearest=q;}
        GPos inside=q;float innerStrength=0;
        if(paired){
            float center=gBandLuma(gSource(src,q));
            float p=gBandLuma(gSource(src,q+n*(4.0f*scale))),m=gBandLuma(gSource(src,q-n*(4.0f*scale)));
            float depth=std::min(p,m)-center;
            float width=scale*(.65f+1.8f*smoothstepf(2,14,depth))*std::sin(kPI*t);
            inside=q+n*width;innerStrength=.76f*smoothstepf(1.5f,8.f,depth)*std::sin(kPI*t);
        }
        if(i){
            float pressure=.12f+.84f*smoothstepf(.015f,.14f,t);
            gStroke(erase,last,q,3.2f*scale,1);
            gStroke(ink,last,q,.65f*scale,pressure);
            if(paired)gStroke(ink,lastInner,inside,.45f*scale,innerStrength);
        }
        last=q;lastInner=inside;
    }
    if(cuffReturn){
        // Some cuffs have a narrow dart at the bottom corner. Require a
        // second, sustained paint edge before drawing the returning stroke.
        int first=std::max(0,steps-int(std::min(.42f*len,39*scale)*steps/len));
        float best=0,amplitude=0;
        for(int k=-8;k<=8;++k){
            if(std::abs(k)<3)continue;
            float sum=0;int count=0,supported=0;
            for(int i=first+1;i<steps;++i){
                float t=float(i-first)/(steps-first),bend=std::sin(kPI*t);
                if(bend<.36f)continue;
                GPos q=seam[i]+n*(k*scale*bend);
                float difference=gRgbStep(gSource(src,q-n*scale),gSource(src,q+n*scale));
                sum+=std::min(30.f,difference);supported+=difference>7;++count;
            }
            if(count<4 || supported<.61f*count)continue;
            float vote=sum/count;
            if(vote>best){best=vote;amplitude=k*scale;}
        }
        if(best>9){
            GPos previous=seam[first];
            for(int i=first+1;i<=steps;++i){
                float t=float(i-first)/(steps-first),bend=std::sin(kPI*t);
                GPos q=seam[i]+n*(amplitude*bend);
                gStroke(ink,previous,q,.54f*scale,.83f*smoothstepf(0,.18f,t));previous=q;
            }
        }
    }
    return true;
}
}
