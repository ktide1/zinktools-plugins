#pragma once
#include "ZTFX_Common.h"
#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ztfx { namespace infiniteframe {
struct Pixel {
    float a=0,r=0,g=0,b=0;
    Pixel operator+(Pixel q)const{return {a+q.a,r+q.r,g+q.g,b+q.b};}
    Pixel operator-(Pixel q)const{return {a-q.a,r-q.r,g-q.g,b-q.b};}
    Pixel operator*(float k)const{return {a*k,r*k,g*k,b*k};}
};
inline float distance(Pixel a,Pixel b){
    return .16f*std::abs(a.a-b.a)+.27f*std::abs(a.r-b.r)+.41f*std::abs(a.g-b.g)+.16f*std::abs(a.b-b.b);
}
inline Pixel blend(Pixel a,Pixel b,float k){return a+(b-a)*k;}
struct Surface {
    PF_EffectWorld* world=nullptr;int depth=8,ox=0,oy=0;
    int w()const{return world&&world->data?world->width:0;}
    int h()const{return world&&world->data?world->height:0;}
    bool has(int x,int y)const{return x>=ox&&y>=oy&&x<ox+w()&&y<oy+h();}
    template<class T>T* ptr(int x,int y)const{
        return reinterpret_cast<T*>(reinterpret_cast<char*>(world->data)+ptrdiff_t(y-oy)*world->rowbytes)+(x-ox);
    }
    template<class T>Pixel load(int x,int y,float scale)const{
        auto p=*ptr<T>(x,y);return {p.alpha*scale,p.red*scale,p.green*scale,p.blue*scale};
    }
    Pixel at(int x,int y)const{
        if(!has(x,y))return {};
        if(depth==32)return load<PF_PixelFloat>(x,y,1);
        if(depth==16)return load<PF_Pixel16>(x,y,1.f/32768);
        return load<PF_Pixel8>(x,y,1.f/255);
    }
    Pixel sample(float x,float y)const{
        int l=int(std::floor(x)),t=int(std::floor(y));float u=x-l,v=y-t;
        return blend(blend(at(l,t),at(l+1,t),u),blend(at(l,t+1),at(l+1,t+1),u),v);
    }
    void put(int x,int y,Pixel p)const{
        if(depth==32){*ptr<PF_PixelFloat>(x,y)={p.a,p.r,p.g,p.b};return;}
        auto q=[](float v,int max){return int(std::clamp(v,0.f,1.f)*max+.5f);};
        if(depth==16){*ptr<PF_Pixel16>(x,y)={A_u_short(q(p.a,32768)),A_u_short(q(p.r,32768)),A_u_short(q(p.g,32768)),A_u_short(q(p.b,32768))};return;}
        *ptr<PF_Pixel8>(x,y)={A_u_char(q(p.a,255)),A_u_char(q(p.r,255)),A_u_char(q(p.g,255)),A_u_char(q(p.b,255))};
    }
    void copy(int x,int y,const Surface& from,int sx,int sy)const{
        // Includes zero-alpha RGB, HDR overs and subnormal float bit patterns.
        int size=depth==32?16:depth==16?8:4;
        std::memcpy(reinterpret_cast<char*>(world->data)+(y-oy)*ptrdiff_t(world->rowbytes)+(x-ox)*size,
                    reinterpret_cast<char*>(from.world->data)+(sy-from.oy)*ptrdiff_t(from.world->rowbytes)+(sx-from.ox)*size,size);
    }
};
struct Params{int mode=1,view=1;float lines=1,guard=.75f,seam=.7f;std::array<int,4> overlap{};bool prepared=false;};
struct Side {
    struct Ray{int t;float slope,reach;};
    struct Grain{Pixel mean{};float amplitude=0,weight=0;};
    struct Tip{Pixel background{};float reach=0;};
    std::vector<Tip> tips;
    std::vector<Ray> rays;
    std::vector<Grain> grain;
    std::vector<Pixel> edgeSum;
    struct Projection{int depth;std::vector<float> position;};
    std::vector<int> knots;
    std::vector<Projection> projections;
    int rim=0;
    const Surface& s;int id,length,normal;std::vector<float> angle,weightPrefix,slopePrefix;
    Side(const Surface& src,int side):s(src),id(side),length(side<2?s.h():s.w()),normal(side<2?s.w():s.h()),angle(length),weightPrefix(length+1),slopePrefix(length+1){}
    Pixel pixel(int t,int d)const{
        t=std::clamp(t,0,length-1);d=std::clamp(d,0,normal-1);
        return id<2?s.at(s.ox+(id?normal-1-d:d),s.oy+t):s.at(s.ox+t,s.oy+(id==3?normal-1-d:d));
    }
    static float light(Pixel p){return .213f*p.r+.715f*p.g+.072f*p.b;}
    void measureRim(){
        // Resampling footage or a precomp can leave a narrow, tinted or
        // translucent perimeter. Test each scanline against its inner neighbors.
        for(int d=0;d<3&&d+4<normal&&length>=16;++d){
            int unusual=0;
            for(int t=2;t<length-2;++t){
                Pixel a=pixel(t,d),b=pixel(t,d+1),c=pixel(t,d+2),e=pixel(t,d+3);
                float jump=distance(a,b);
                if(jump>.023f&&jump>3*(distance(b,c)+distance(c,e))+.009f)++unusual;
            }
            if(unusual>(length-4)*.23f)rim=d+1;
        }
        if(rim&&rim+2<normal)++rim;
        edgeSum.resize(length+1);
        for(int t=0;t<length;++t)edgeSum[t+1]=edgeSum[t]+pixel(t,rim);
    }
    float direction(float u,int radius)const{
        int centre=std::clamp(int(std::round(u)),0,length-1);
        int lo=std::max(0,centre-radius),hi=std::min(length,centre+radius+1);
        return (slopePrefix[hi]-slopePrefix[lo])/std::max(.001f,weightPrefix[hi]-weightPrefix[lo]);
    }
    void measureTips(){
        tips.resize(length);
        if(length<16||normal<16)return;
        for(int t=2;t<length-2;++t){
            Pixel centre=pixel(t,rim);
            auto widthAt=[&](int pos,int dep,int step){
                int n=1;
                while(n<=32&&pos+n*step>=0&&pos+n*step<length&&distance(pixel(pos+n*step,dep),centre)<.10f)++n;
                return n;
            };
            int a=widthAt(t,rim,-1),b=widthAt(t,rim,1),width=a+b-1;
            if(width>34||t-a<5||t+b+5>=length)continue;
            Pixel bgLeft=pixel(t-a-5,rim),bgRight=pixel(t+b+5,rim);
            float contrast=std::min(distance(centre,bgLeft),distance(centre,bgRight));
            if(distance(bgLeft,bgRight)>.14f||contrast<.085f)continue;
            int depth=8,inner=t+(b-a)/2-int(std::round(direction(float(t),5)*depth));
            if(inner<2||inner>=length-2)continue;
            Pixel bg=blend(bgLeft,bgRight,float(a)/(a+b));
            float innerContrast=distance(pixel(inner,rim+depth),bg);
            int wider=widthAt(inner,rim+depth,-1)+widthAt(inner,rim+depth,1)-1;
            float reach=0;
            if(innerContrast>1.35f*contrast+.025f)reach=.5f*width;
            else if(wider>=width+2)reach=float(width*depth)/(wider-width);
            else if(wider<=width-2||distance(pixel(inner,rim+16),bg)<contrast*.6f)reach=1.15f*width;
            if(reach>0)tips[t]={bg,std::clamp(reach,2.f,32.f)};
        }
    }
    void analyseMaterials(){
        grain.resize(length);
        for(int t=0;t<length;++t){
            Grain& g=grain[t];float xx=0,xy=0,yy=0,energy=0,density=0;
            for(int j=2;j<=10;j+=2)for(int k=-6;k<=6;k+=2){
                Pixel v=pixel(t+k,j);g.mean=g.mean+v*(1.f/35);
                float a=light(pixel(t+k-1,j)),b=light(pixel(t+k+1,j)),c=light(pixel(t+k,j-1)),e=light(pixel(t+k,j+1));
                float gx=b-a,gy=e-c,high=light(v)-(a+b+c+e)*.25f;
                xx+=gx*gx;yy+=gy*gy;xy+=gx*gy;energy+=high*high;
                density+=std::abs(high)>.005f?1.f/35:0;
            }
            float coherence=std::hypot(xx-yy,2*xy)/(xx+yy+.00001f);
            g.amplitude=std::min(.12f,std::sqrt(energy/35));
            g.weight=std::clamp((density-.30f)*3.f,0.f,1.f)*std::clamp((.85f-coherence)*3.f,0.f,1.f)*std::clamp((g.amplitude-.003f)*120.f,0.f,1.f);
            if(t<4||t+4>=length||normal<24||(!rays.empty()&&t-rays.back().t<4))continue;
            float contrast=std::max(distance(pixel(t,0),pixel(t-3,0)),distance(pixel(t,0),pixel(t+3,0)));
            if(contrast<.07f)continue;
            float numerator=0,denominator=0,slope=angle[t];int last=0;
            for(int d=4;d<=std::min(48,normal-1);d+=4){
                int predicted=int(std::round(t-slope*d));if(predicted<6||predicted+6>=length)break;
                auto cost=[&](int centre){float error=0;for(int k=-3;k<=3;++k)error+=distance(pixel(t+k,0),pixel(centre+k,d));return error/7;};
                int hit=predicted;float best=cost(hit);
                for(int k=-2;k<=2;++k){float e=cost(predicted+k);if(e<best){best=e;hit=predicted+k;}}
                if(best>std::min(.09f,contrast*.48f))break;
                float a=cost(hit-1),b=cost(hit+1);
                float centre=hit+std::clamp(.5f*(a-b)/std::max(.0001f,a+b-2*best),-.5f,.5f);
                if(last&&std::abs(t-centre-slope*d)>1.3f)break;
                numerator+=d*(t-centre);denominator+=d*d;slope=numerator/denominator;last=d;
            }
            if(last>=20)rays.push_back({t,slope,1.7f*last});
        }
        // A small foreground mark ending at the crop must not colour an
        // entire strip of otherwise continuous texture.
        const auto observed=grain;
        for(int t=16;t+16<length&&normal>18;++t){
            const Grain& a=observed[t-16];
            const Grain& b=observed[t+16];
            Pixel surrounding=blend(a.mean,b.mean,.5f);
            if(std::min(a.weight,b.weight)<.4f||distance(a.mean,b.mean)>.13f)continue;
            if(distance(pixel(t,16),surrounding)>.15f)continue;
            if(distance(pixel(t,0),surrounding)<.15f&&distance(observed[t].mean,surrounding)<.065f)continue;
            grain[t]={surrounding,.5f*(a.amplitude+b.amplitude),1.f};
        }
    }
    void analyse(){
        measureRim();
        if(normal<3||length<3)return;
        const int span=std::min(normal-1,std::clamp(normal/20,8,16));
        std::vector<Pixel> boundary(length),inner(length),middle(length);
        for(int t=0;t<length;++t){boundary[t]=pixel(t,rim);inner[t]=pixel(t,rim+span);middle[t]=pixel(t,rim+span/2);}
        // Sliding-window matching resolves thin strokes using two interior
        // scanlines. Prefix sums keep the cost linear in the side length.
        std::vector<float> best(length,1e10f),sum(length+1);
        for(int shift=-2*span;shift<=2*span;++shift){
            sum[0]=0;
            for(int t=0;t<length;++t){
                int full=std::clamp(t-shift,0,length-1);
                float mid=std::clamp(t-shift*.5f,0.f,float(length-1));int k=int(mid);
                Pixel m=blend(middle[k],middle[std::min(length-1,k+1)],mid-k);
                float delta=distance(boundary[t],inner[full])+distance(boundary[t],m);
                sum[t+1]=sum[t]+std::min(.65f,delta);
            }
            for(int t=0;t<length;++t){
                int lo=std::max(0,t-10),hi=std::min(length,t+11);
                float error=(sum[hi]-sum[lo])/(hi-lo)+.00012f*std::abs(shift)/span;
                if(error<best[t]){best[t]=error;angle[t]=float(shift)/span;}
            }
        }
        auto raw=angle;
        for(int t=1;t+1<length;++t){
            std::array<float,3> a={raw[t-1],raw[t],raw[t+1]};std::sort(a.begin(),a.end());angle[t]=a[1];
        }
        // At the two ends, many candidate scanlines exit the source. Their
        // clamped pixels can falsely turn a straight perspective line back on
        // itself. Use the nearest fully observed neighbourhood for direction.
        int safe=std::min(length/5,span*2+3);
        if(safe>0)for(int t=0;t<safe;++t){angle[t]=angle[safe];angle[length-1-t]=angle[length-1-safe];}
        for(int t=0;t<length;++t){
            float energy=distance(pixel(t-2,0),pixel(t,0))+distance(pixel(t+2,0),pixel(t,0));
            auto lum=[](Pixel v){return .213f*v.r+.715f*v.g+.072f*v.b;};
            // A narrow dark trough has brighter paint on both flanks. A
            // broad shadow boundary ordinarily has brighter paint on one.
            float trough=std::min(lum(pixel(t-3,0)),lum(pixel(t+3,0)))-lum(boundary[t]);
            float weight=.002f+std::min(.55f,energy)+2.f*std::clamp(trough,0.f,.5f);
            weightPrefix[t+1]=weightPrefix[t]+weight;slopePrefix[t+1]=slopePrefix[t]+weight*angle[t];
        }
        analyseMaterials();measureTips();
    }
    void prepareProjection(int maximum,float strength){
        if(!strength||maximum<1||length<3)return;
        int spacing=std::max(4,length/1600);
        for(int i=0;i<length;i+=spacing)knots.push_back(i);
        for(const auto& ray:rays)knots.push_back(ray.t);
        knots.push_back(length-1);std::sort(knots.begin(),knots.end());
        knots.erase(std::unique(knots.begin(),knots.end()),knots.end());
        struct Block{int first,last;float weight,mean;};
        for(int d=0;;d+=std::max(4,d/5)){
            Projection map{d,std::vector<float>(knots.size())};
            std::vector<Block> blocks;blocks.reserve(knots.size());
            for(int k=0;k<int(knots.size());++k){
                int u=knots[k];float slope=direction(float(u),std::clamp(4+d/6,4,28)),weight=1;
                auto ray=std::lower_bound(rays.begin(),rays.end(),u-12,[](const Ray& a,int q){return a.t<q;});
                float sum=slope;
                for(;ray!=rays.end()&&ray->t<=u+12;++ray){
                    float reliability=std::clamp((ray->reach-d*.5f)/16.f,0.f,1.f);
                    float a=(1-std::abs(u-ray->t)/13.f)*reliability;
                    float w=8*a*a;sum+=w*ray->slope;weight+=w;
                }
                float target=.78f*u+strength*d*sum/weight;
                blocks.push_back({k,k,weight,target});
                // Project all crossing structures together and retain their order.
                while(blocks.size()>1&&blocks[blocks.size()-2].mean>blocks.back().mean){
                    Block b=blocks.back();blocks.pop_back();Block& a=blocks.back();
                    a.mean+=(b.mean-a.mean)*b.weight/(a.weight+b.weight);a.weight+=b.weight;a.last=b.last;
                }
            }
            for(const auto& b:blocks)for(int k=b.first;k<=b.last;++k)map.position[k]=b.mean+.22f*knots[k];
            projections.push_back(std::move(map));if(d>=maximum)break;
        }
    }
    float inverse(const Projection& map,float target)const{
        auto it=std::upper_bound(map.position.begin(),map.position.end(),target);
        if(it==map.position.begin())return knots.front()+target-map.position.front();
        if(it==map.position.end())return knots.back()+target-map.position.back();
        size_t hi=size_t(it-map.position.begin()),lo=hi-1;
        return knots[lo]+(knots[hi]-knots[lo])*(target-map.position[lo])/(map.position[hi]-map.position[lo]);
    }
    Pixel extendRaw(int t,int d,const Params& p,bool& supported,int& foot)const{
        float origin=float(t);
        float closest=6.f;
        if(!projections.empty()){
            int travel=d+rim;
            auto hi=std::lower_bound(projections.begin(),projections.end(),travel,[](const Projection& a,int z){return a.depth<z;});
            if(hi==projections.end())hi=projections.end()-1;
            auto lo=hi==projections.begin()?hi:hi-1;
            float f=hi==lo?0.f:std::clamp(float(travel-lo->depth)/(hi->depth-lo->depth),0.f,1.f);
            float a=inverse(*lo,float(t));origin=a+f*(inverse(*hi,float(t))-a);
            auto it=std::lower_bound(rays.begin(),rays.end(),origin-5.f,[](const Ray& a,float z){return a.t<z;});
            for(;it!=rays.end()&&it->t<=origin+5.f;++it)if(d<it->reach)closest=std::min(closest,std::abs(it->t-origin));
        }
        supported=origin>=-.5f&&origin<length-.5f;
        float u=std::clamp(origin,0.f,float(length-1));int base=int(u);
        foot=std::clamp(int(std::round(u)),0,length-1);
        Pixel start=blend(pixel(base,rim),pixel(base+1,rim),u-base);
        // Fine features without a matching interior cross-section have limited
        // support. Let them die out rather than projecting a coloured rail.
        if(closest>=5.f&&d>2&&!edgeSum.empty()){
            int look=std::min(normal-1-rim,12);
            int innerT=base-int(std::round(direction(u,5)*p.lines*look));
            float mismatch=distance(start,pixel(innerT,rim+look));
            int radius=std::clamp(1+d/3,2,32);
            int lo=std::max(0,base-radius),hi=std::min(length,base+radius+1);
            Pixel tone=(edgeSum[hi]-edgeSum[lo])*(1.f/(hi-lo));
            float fade=std::clamp((mismatch-.018f)*7.f,0.f,1.f)*std::min(1.f,(d-2)/14.f);
            start=blend(start,tone,fade);
        }
        if(!grain.empty()&&closest>=5.f){
            const Grain& g=grain[std::clamp(t,0,length-1)];
            if(g.weight>.01f&&g.mean.a>.98f){
                auto noise=[](int x,int y){uint32_t n=uint32_t(x)*0x9e3779b9u+uint32_t(y)*0x85ebca6bu;n^=n>>16;n*=0x7feb352du;n^=n>>15;return (float(n&65535)/65535.f-.5f)*3.4641f;};
                float fine=g.amplitude*(.92f*noise(t,d+17*id)+.36f*noise(t/2,d/2+71*id));
                Pixel surface=g.mean+Pixel{0,fine,fine,fine};surface.a=start.a;
                start=blend(start,surface,g.weight*std::min(1.f,d/3.f));
                if(g.weight>.7f)return start;
            }
        }
        if(p.mode==4||closest<5.f)return start;
        int span=std::min(normal-1,8);
        if(span<1)return start;
        Pixel inner=pixel(base-int(std::round(angle[base]*span*p.lines)),rim+span);
        Pixel mid=pixel(base-int(std::round(angle[base]*span*.5f*p.lines)),rim+span/2);
        float smooth=std::clamp(1.f-distance(mid,blend(inner,start,.5f))*22,0.f,1.f);
        float factor=std::min(d/float(span),3.f)*smooth*p.seam;
        Pixel v=start+(start-inner)*factor;
        v.a=std::clamp(v.a,0.f,1.f);
        return v;
    }
    Pixel extend(int t,int d,const Params& p,bool& supported)const{
        int foot=0;Pixel value=extendRaw(t,d,p,supported,foot);
        if(!tips.empty()){
            const Tip& tip=tips[foot];
            if(tip.reach>0){
                float a=std::clamp((d/tip.reach-.35f)/.9f,0.f,1.f);
                value=blend(value,tip.background,a*a*(3-2*a));
            }
        }
        return value;
    }
};
struct Donor{Surface frame;int dx=0,dy=0;float score=1;bool valid=false,hold=false;};
inline Donor registerFrame(const Surface& a,const Surface& b,float guard){
    Donor m;m.frame=b;
    if(!b.w()||a.w()!=b.w()||a.h()!=b.h()||a.w()<12||a.h()<12)return m;
    auto cost=[&](int dx,int dy){
        float sum=0;int n=0;
        for(int j=0;j<14;++j)for(int i=0;i<20;++i){
            int x=a.ox+int((i+.38)*a.w()/20),y=a.oy+int((j+.43)*a.h()/14);
            if(b.has(x+dx,y+dy)){sum+=std::min(.25f,distance(a.at(x,y),b.at(x+dx,y+dy)));++n;}
        }
        return n>115?sum/n:1.f;
    };
    float orig=cost(0,0);m.score=orig;
    if(orig<.00002f){m.hold=true;return m;}
    int radius=std::max(2,std::min(64,std::min(a.w(),a.h())/5)),step=std::max(1,radius/8);
    for(int dy=-radius;dy<=radius;dy+=step)for(int dx=-radius;dx<=radius;dx+=step){
        float e=cost(dx,dy);if(e<m.score){m.score=e;m.dx=dx;m.dy=dy;}
    }
    int bx=m.dx,by=m.dy;
    for(int y=by-step;y<=by+step;++y)for(int x=bx-step;x<=bx+step;++x){
        float e=cost(x,y);if(e<m.score){m.score=e;m.dx=x;m.dy=y;}
    }
    m.valid=m.score<.043f-.017f*guard&&m.score<orig*.76f&&(m.dx||m.dy);return m;
}
inline float smoothWeight(float u){u=std::clamp(u,0.f,1.f);return u*u*(3-2*u);}
inline PF_Err render(const Surface& s,const Surface& out,const Surface& ref,const std::array<Surface,2>& neighbors,
                     int left,int top,int nominalW,int nominalH,const Params& p,PF_InData* in,const Surface& score={}){
    if(!out.w())return PF_Err_NONE;
    // Anchor the continuation inside the picture. An edge pixel carrying a
    // matte or a one-pixel outline cannot become the boundary of the join.
    auto overlap=p.overlap;
    const bool nominal[]={s.ox==0,s.ox+s.w()==nominalW,s.oy==0,s.oy+s.h()==nominalH};
    for(int i=0;i<4;++i)overlap[i]=nominal[i]?std::min(overlap[i],(i<2?s.w():s.h())/4):0;
    const bool repair=overlap[0]||overlap[1]||overlap[2]||overlap[3];
    PF_EffectWorld innerWorld{};Surface core=s;
    if(repair&&s.w()&&s.h()){
        innerWorld=*s.world;
        core.ox+=overlap[0];core.oy+=overlap[2];
        innerWorld.data=reinterpret_cast<PF_PixelPtr>(s.ptr<char>(s.ox,core.oy)+overlap[0]*(s.depth==32?16:s.depth==16?8:4));
        innerWorld.width-=overlap[0]+overlap[1];innerWorld.height-=overlap[2]+overlap[3];core.world=&innerWorld;
    }
    if(p.view==1&&core.has(out.ox,out.oy)&&core.has(out.ox+out.w()-1,out.oy+out.h()-1)){
        const int bytes=s.depth==32?16:s.depth==16?8:4;
        for(int y=0;y<out.h();++y){
            auto* from=reinterpret_cast<char*>(s.world->data)+ptrdiff_t(y+out.oy-s.oy)*s.world->rowbytes+(out.ox-s.ox)*bytes;
            std::memcpy(reinterpret_cast<char*>(out.world->data)+ptrdiff_t(y)*out.world->rowbytes,from,size_t(out.w())*bytes);
        }
        return PF_Err_NONE;
    }
    std::array<Side,4> sides={Side(core,0),Side(core,1),Side(core,2),Side(core,3)};
    bool baked=p.mode>=6&&ref.has(out.ox+left,out.oy+top)&&ref.has(out.ox+out.w()-1+left,out.oy+out.h()-1+top);
    if(!baked||(repair&&!p.prepared)){
        int extent[]={core.ox-out.ox,out.ox+out.w()-core.ox-core.w(),core.oy-out.oy,out.oy+out.h()-core.oy-core.h()};
        for(int i=0;i<4;++i)if(extent[i]>0){sides[i].analyse();sides[i].prepareProjection(extent[i]+sides[i].rim,p.lines);}
    }
    auto continuation=[&](int x,int y){
        int xx=std::clamp(x,core.ox,core.ox+core.w()-1),yy=std::clamp(y,core.oy,core.oy+core.h()-1);
        int dx=std::abs(x-xx),dy=std::abs(y-yy);
        Pixel px{},py{};bool horizontal=false,vertical=false;
        if(dx)px=sides[x<xx?0:1].extend(y-core.oy,dx,p,horizontal);
        if(dy)py=sides[y<yy?2:3].extend(x-core.ox,dy,p,vertical);
        return dx&&dy?blend(px,py,dy/float(dx+dy)):dx?px:py;
    };
    std::array<Donor,2> motion{};
    if(p.mode==1||p.mode==3)for(int i=0;i<2;++i)motion[i]=registerFrame(s,neighbors[i],p.guard);
    bool held=motion[0].hold||motion[1].hold;
    for(int y=out.oy;y<out.oy+out.h();++y){
        if(in&&!(y%32)&&in->inter.abort){auto err=in->inter.abort(in->effect_ref);if(err)return err;}
        for(int x=out.ox;x<out.ox+out.w();++x){
            bool stored=s.has(x,y);
            bool original=stored||(x>=0&&x<nominalW&&y>=0&&y<nominalH);int method=0;float conf=1;
            bool collar=stored&&!core.has(x,y);
            if((collar||!original)&&p.prepared&&ref.has(x+left,y+top)){
                if(p.view==1)out.copy(x,y,ref,x+left,y+top);
                else{
                    float c=score.has(x+left,y+top)?score.at(x+left,y+top).r:.6f;
                    out.put(x,y,p.view==2?Pixel{1,1-c,c,.08f}:c<.65f?Pixel{1,.97f,.54f,.13f}:c<.99f?Pixel{1,.59f,.29f,.89f}:Pixel{1,.10f,.55f,.92f});
                }
                continue;
            }
            if(original&&!collar&&p.view==1){if(stored)out.copy(x,y,s,x,y);else out.put(x,y,{});continue;}
            Pixel result=original?s.at(x,y):Pixel{};
            if(collar){
                int depths[]={x-s.ox,s.ox+s.w()-1-x,y-s.oy,s.oy+s.h()-1-y};
                float weight=1;
                for(int i=0;i<4;++i)if(overlap[i])weight=std::min(weight,smoothWeight(2.f*depths[i]/overlap[i]-1));
                result=blend(continuation(x,y),result,weight);conf=.62f+.38f*weight;method=3;
            }else if(!original){
                bool art=(p.mode==1||p.mode==5||p.mode==6||p.mode==7)&&ref.has(x+left,y+top);
                if(art&&(p.mode>=6||ref.at(x+left,y+top).a>0)){
                    if(p.view==1&&!repair){out.copy(x,y,ref,x+left,y+top);continue;}
                    method=1;result=ref.at(x+left,y+top);
                    if(score.has(x+left,y+top)){
                        conf=score.at(x+left,y+top).r;
                        if(conf<.65f)method=3;else if(conf<.99f)method=2;
                    }
                }else{
                    int bx=std::clamp(x,s.ox,s.ox+std::max(1,s.w())-1),by=std::clamp(y,s.oy,s.oy+std::max(1,s.h())-1);
                    float best=.10f-.055f*p.guard;bool found=false;
                    if(!held)for(const auto& m:motion){
                        if(!m.valid||!m.frame.has(x+m.dx,y+m.dy))continue;
                        if(repair&&(x+m.dx<m.frame.ox+overlap[0]||x+m.dx>=m.frame.ox+m.frame.w()-overlap[1]||
                                    y+m.dy<m.frame.oy+overlap[2]||y+m.dy>=m.frame.oy+m.frame.h()-overlap[3]))continue;
                        float residual=0;Pixel offset{};int samples=0;
                        for(int depth:{0,3,7})for(int k=-2;k<=2;++k){
                            int cx=std::clamp(bx+(x==bx?k:(x<bx?depth:-depth)),s.ox,s.ox+s.w()-1);
                            int cy=std::clamp(by+(y==by?k:(y<by?depth:-depth)),s.oy,s.oy+s.h()-1);
                            if(!m.frame.has(cx+m.dx,cy+m.dy))continue;
                            Pixel current=s.at(cx,cy),donor=m.frame.at(cx+m.dx,cy+m.dy);
                            offset=offset+(current-donor);residual+=distance(current,donor);++samples;
                        }
                        if(samples>=5&&residual/samples<best){
                            best=residual/samples;result=m.frame.at(x+m.dx,y+m.dy);
                            // Match a small exposure drift only on the generated side.
                            offset.a=0;
                            result=result+offset*(1.f/(samples*(1+.08f*(std::abs(x-bx)+std::abs(y-by)))));
                            found=true;
                        }
                    }
                    if(found){method=2;conf=.89f;}
                    else if(s.w()&&s.h()){
                        int dx=std::abs(x-bx),dy=std::abs(y-by);
                        result=continuation(x,y);
                        conf=.62f/(1+5.f*std::hypot(float(dx),float(dy))/std::max(1,std::min(s.w(),s.h())));method=3;
                    }else{method=3;conf=0;}
                }
            }
            if(!original&&repair&&core.w()&&core.h()&&(method==1||method==2||baked)&&p.view==1){
                float outside=0;
                const int distances[]={s.ox-x,x-(s.ox+s.w()-1),s.oy-y,y-(s.oy+s.h()-1)};
                for(int i=0;i<4;++i)if(distances[i]>0)outside=std::max(outside,distances[i]/float(std::max(1,overlap[i])));
                if(outside<1)result=blend(continuation(x,y),result,smoothWeight(outside));
            }
            if(p.view==2)result={1,1-conf,conf,.08f};
            if(p.view==3){const Pixel keys[]={{1,.2f,.68f,.28f},{1,.10f,.55f,.92f},{1,.59f,.29f,.89f},{1,.97f,.54f,.13f}};result=keys[method];}
            out.put(x,y,result);
        }
    }
    return PF_Err_NONE;
}
}}
