#pragma once
#include "ZTFX_DrawingDesk.h"
#include "ZTFX_CamAE.h"

namespace ztfx { namespace glassdrift {
using drawingdesk::RGBA;
using drawingdesk::World;
using drawingdesk::V;
using drawingdesk::sat;
using drawingdesk::mix;
constexpr double pi=3.141592653589793;

struct Params {
    int look=1, count=38, seed=7, output=1;
    V anchor{};
    CamAE camera{};
    double heroDepth=0;
    double hero=.58, size=.16, yaw=.60, pitch=-.30, roll=-.66;
    double seconds=0, drift=1, tumble=1, thickness=.11;
    float refraction=1, magnify=1.15f, rim=1, reflection=.36f, prism=0, strength=1, glints=.52f;
    double light=-.82;
    RGBA tint{.88f,.94f,1,1};
};
struct Vec3 {
    double x,y,z;
    Vec3 operator+(Vec3 b)const{return {x+b.x,y+b.y,z+b.z};}
    Vec3 operator-(Vec3 b)const{return {x-b.x,y-b.y,z-b.z};}
    Vec3 operator*(double s)const{return {x*s,y*s,z*s};}
};
inline double dot3(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline Vec3 unit(Vec3 a){return a*(1./std::max(.00001,std::sqrt(dot3(a,a))));}
struct Axes {
    Vec3 u,v,n;
    Axes(double yaw,double pitch,double roll){
        double a=std::cos(yaw),b=std::sin(yaw),c=std::cos(pitch),d=std::sin(pitch),e=std::cos(roll),f=std::sin(roll);
        u={e*a,f*a,-b};v={e*b*d-f*c,f*b*d+e*c,a*d};n=cross(u,v);
    }
    Vec3 map(Vec3 p)const{return u*p.x+v*p.y+n*p.z;}
};
inline double random(int seed,int i,int stream){
    uint32_t v=uint32_t(seed)*0x85ebca6bu+uint32_t(i+1)*0x9e3779b9u+uint32_t(stream+7)*0xc2b2ae35u;
    v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;v^=v>>16;
    return double(v)/4294967296.;
}
struct Edge {float a,b,c;};
struct Facet {
    std::array<Edge,7> edges{};
    int n=0,x0=0,y0=0,x1=0,y1=0;
    V centre{},offset{};
    float zoom=1,shine=0,reflect=0,line=0,absorb=0,edgeWidth=1;
    float bandX=0,bandY=0,bandOffset=0,bandLight=0;
    bool bevel=false;
};
struct Scene {
    struct Glint {V point;float reach,energy;};
    int w,h,cols;
    std::vector<Facet> facets;
    std::vector<std::vector<int>> bins;
    std::vector<Glint> glints;
    std::vector<std::vector<int>> glintBins;
    Scene(int width,int height):w(width),h(height),cols((w+31)/32),bins(cols*((h+31)/32)),glintBins(bins.size()){}
    void addGlint(V point,float reach,float energy){
        if(point.x+reach<0||point.x-reach>=w||point.y+reach<0||point.y-reach>=h)return;
        int id=int(glints.size());glints.push_back({point,reach,energy});
        for(int y=std::max(0,int(point.y-reach))/32;y<=std::min(h-1,int(point.y+reach))/32;++y)
            for(int x=std::max(0,int(point.x-reach))/32;x<=std::min(w-1,int(point.x+reach))/32;++x)
                glintBins[y*cols+x].push_back(id);
    }
    void put(Facet facet){
        int id=int(facets.size());facets.push_back(facet);
        for(int y=facet.y0/32;y<=facet.y1/32;++y)
            for(int x=facet.x0/32;x<=facet.x1/32;++x)bins[y*cols+x].push_back(id);
    }
};
struct Pane {double x,y,z,radius,yaw,pitch,roll,aspect; int index;};
// A convex six-sided face gains at most one vertex at the near plane.
inline int clipNear(const std::array<Vec3,6>& face,int count,double limit,std::array<Vec3,7>& result){
    int n=0;
    Vec3 a=face[count-1];
    for(int i=0;i<count;++i){
        Vec3 b=face[i];
        if((a.z<limit && b.z>limit)||(a.z>limit && b.z<limit))
            result[n++]=a+(b-a)*((limit-a.z)/(b.z-a.z));
        if(b.z<=limit)result[n++]=b;
        a=b;
    }
    return n;
}
inline Scene project(int w,int h,const Params& p){
    Scene scene(w,h);
    if(w<1||h<1)return scene;
    std::vector<Pane> panes;
    const auto& camera=p.camera;
    const double t=p.seconds, legacyFocal=2.85*h;
    const double focal=camera.hasCamera?camera.dist:legacyFocal;
    // Rebase the original hero plane to AE world Z=0. This fixed scale
    // preserves the authored framing without making world positions depend on zoom.
    const double worldScale=legacyFocal/(legacyFocal-.80*h);
    auto viewDirection=[&](Vec3 v)->Vec3{
        if(!camera.hasCamera)return v;
        Vec3 ae{v.x,v.y,-v.z};
        return {dot3(ae,{camera.xx,camera.xy,camera.xz}),dot3(ae,{camera.yx,camera.yy,camera.yz}),
                -dot3(ae,{camera.zx,camera.zy,camera.zz})};
    };
    auto viewOrigin=[&](const Pane& pane)->Vec3{
        if(!camera.hasCamera)return {pane.x,pane.y,pane.z};
        Vec3 relative{w*.5+pane.x*worldScale-camera.px,h*.5+pane.y*worldScale-camera.py,
                      (pane.z-.80*h)*worldScale+camera.pz-(pane.index<0?p.heroDepth:0.)};
        return viewDirection(relative)+Vec3{0,0,focal};
    };
    int count=p.look==3?int(p.count*1.5):p.count;
    for(int i=0;i<count;++i){
        auto r=[&](int s){return random(p.seed,i,s);};
        double phase=r(1)*2*pi,depth=r(2);
        double z=(depth-.58)*1.35*h;
        double pan=t*p.drift*(.047+.045*depth);
        auto wrap=[](double v){return v-std::floor(v);};
        double x=(wrap((i+.32*r(4))*.61803399+random(p.seed,0,51)+pan*.29)-.5)*1.39*w;
        double y=(wrap((i+.32*r(5))*.41421356+random(p.seed,0,52)-pan*.20)-.5)*1.49*h;
        x+=h*.046*std::sin(phase+t*.57*p.drift);
        y+=h*.025*std::sin(phase+t*.38*p.drift);
        double radius=h*p.size*(.23+1.4*std::pow(r(6),2.20))*(.82+.55*depth);
        if(p.look==3)radius*=.69;
        if(p.look==2)radius*=1.36;
        double spin=t*p.tumble*(.23+.58*r(7))*(r(8)>.5?1:-1);
        panes.push_back({x,y,z,radius,phase+spin,r(9)*pi+.58*spin,2*pi*r(10)+.45*spin,
                         (p.look==3?.09:.20)+r(11)*(p.look==3?.30:.65),i});
    }
    if(p.hero>0){
        const double z=.80*h,k=(legacyFocal-z)/legacyFocal;
        double x=(p.anchor.x-w*.5)*k+h*.064*std::sin(t*.56*p.drift);
        double y=(p.anchor.y-h*.5)*k+h*.032*std::sin(t*.79*p.drift);
        panes.push_back({x,y,z,h*p.hero*.65,p.yaw+.54*t*p.tumble,
                        p.pitch+.32*std::sin(t*.62*p.tumble),p.roll+.20*t*p.tumble,.55,-1});
    }
    std::stable_sort(panes.begin(),panes.end(),[&](const Pane&a,const Pane&b){return viewOrigin(a).z<viewOrigin(b).z;});
    Vec3 key=viewDirection(unit({std::cos(p.light)*.77,std::sin(p.light)*.77,.64}));
    for(const auto& pane:panes){
        if(pane.radius<.2)continue;
        Axes axes(pane.yaw,pane.pitch,pane.roll);
        Vec3 origin=viewOrigin(pane);
        const double radius=pane.radius*(camera.hasCamera?worldScale:1.);
        axes.u=viewDirection(axes.u);axes.v=viewDirection(axes.v);axes.n=viewDirection(axes.n);
        const double nearDistance=camera.hasCamera?std::max(.01,h/1080.):.25*focal;
        auto screen=[&](Vec3 v){double k=focal/std::max(nearDistance,focal-v.z);return V{w*.5+v.x*k,h*.5+v.y*k};};
        V centre=screen(origin);
        // Chipped corners are cut from a convex outline. Several pieces retain a long knife edge.
        std::array<V,6> shape{};
        int n;
        auto r=[&](int s){return random(pane.index<0?7:p.seed,pane.index,s);};
        if(pane.index<0){n=4;shape={V{-1,.63},V{.68,-1},V{1,-.85},V{.32,.88}};}
        else if(r(12)<.43){n=3;shape={V{-1,.63},V{.84,-.96},V{.25+r(13)*.55,.97}};}
        else {n=5;shape={V{-1,.55},V{-.36,-.24-r(14)*.25},V{.74,-1},V{.97,-.70+r(15)*.25},V{.21+r(16)*.38,.94}};}
        std::array<std::array<Vec3,6>,4> rings{};
        double thick=p.thickness*radius*.49, inset=std::min(.16,p.thickness*.43);
        for(int k=0;k<4;++k)for(int j=0;j<n;++j){
            double scale=(k==0||k==3)?1-inset*(.44+1.05*r(30+j)):1;
            const double levels[4]={-1,-.44,.44,1};
            rings[k][j]=origin+axes.map({shape[j].x*radius*scale,shape[j].y*radius*pane.aspect*scale,thick*levels[k]});
        }
        float peak=0;V glintPosition{};
        auto addFacet=[&](std::array<Vec3,6> points,int nv,bool bevel){
            Vec3 normal=unit(cross(points[1]-points[0],points[2]-points[0]));
            Vec3 view=unit(Vec3{0,0,focal}-points[0]);
            double facing=dot3(normal,view);
            if(facing<=.00001)return;
            std::array<Vec3,7> visible{};
            if(camera.hasCamera)nv=clipNear(points,nv,focal-nearDistance,visible);
            else std::copy_n(points.begin(),nv,visible.begin());
            if(nv<3)return;
            Facet face;face.n=nv;face.centre=centre;face.bevel=bevel;
            std::array<V,7> pix{};
            double xmin=w,xmax=-1,ymin=h,ymax=-1;
            for(int j=0;j<nv;++j){
                pix[j]=screen(visible[j]);xmin=std::min(xmin,pix[j].x);xmax=std::max(xmax,pix[j].x);
                ymin=std::min(ymin,pix[j].y);ymax=std::max(ymax,pix[j].y);
            }
            if(xmin>w||xmax<0||ymin>h||ymax<0)return;
            face.x0=std::clamp(int(std::floor(xmin-.5)),0,w-1);face.x1=std::clamp(int(std::ceil(xmax+.5)),0,w-1);
            face.y0=std::clamp(int(std::floor(ymin-.5)),0,h-1);face.y1=std::clamp(int(std::ceil(ymax+.5)),0,h-1);
            for(int j=0;j<nv;++j){V a=pix[j],b=pix[(j+1)%nv],v=b-a;
                double len= drawingdesk::length(v);if(len<.00001)return;
                float nx=float(-v.y/len),ny=float(v.x/len);
                face.edges[j]={nx,ny,float(-nx*a.x-ny*a.y)};
            }
            double size=radius*focal/std::max(nearDistance,focal-origin.z);
            double deflect=p.refraction*(.18*size+1.4*h/1080.)*(bevel?1.8:1);
            face.offset={normal.x*deflect,normal.y*deflect};
            face.zoom=float(1/std::max(.30,double(p.magnify)+(bevel?.1:0)));
            Vec3 reflected=normal*(2*dot3(normal,view))-view;
            double fresnel=std::pow(1-std::clamp(facing,0.,1.),3);
            double spec=std::pow(std::max(0.,dot3(reflected,key)),bevel?7:23);
            if(bevel&&spec>peak){peak=float(spec);glintPosition=pix[1];}
            double direction=std::max(0.,dot3(normal,key));
            face.reflect=float(p.reflection*(.07+.43*fresnel+(bevel?.32:0)));
            face.shine=float(std::clamp(p.reflection*(.10+.5*fresnel+1.55*spec)+
                         (bevel?p.rim*(.15+direction*.99+spec*.5):0.),0.,.99));
            // A broad reflected strip crosses the cut. Its position tracks the
            // reflected viewing ray, so a glint travels as the pane turns.
            double stripeScale=2.5/std::max(1.,size);
            face.bandX=float((.82*axes.u.x-.57*axes.u.y)*stripeScale);
            face.bandY=float((.82*axes.u.y+.57*axes.u.x)*stripeScale);
            face.bandOffset=float((reflected.x*key.x+reflected.y*key.y)*2.8-.45);
            face.bandLight=float(bevel?p.rim*(.16+.32*direction):p.reflection*(.18+.36*fresnel));
            face.line=float(p.rim*(bevel?.46:.22)*(.34+direction));
            face.edgeWidth=float(std::max(.35,h/1080.*1.55));
            face.absorb=float((bevel?.24:.045)*(1.2-.55*facing));
            scene.put(face);
        };
        std::array<Vec3,6> back{};
        for(int j=0;j<n;++j)back[j]=rings[0][n-1-j];
        addFacet(back,n,false);addFacet(rings[3],n,false);
        if(thick>.0001)for(int k=0;k<3;++k)for(int j=0;j<n;++j){int q=(j+1)%n;
            addFacet({rings[k][j],rings[k][q],rings[k+1][q],rings[k+1][j]},4,true);
        }
        float energy=p.glints*p.rim*sat((peak-.42f)/.58f);
        if(energy>.015f){
            float reach=float(std::clamp(pane.radius*.14,3.*h/360.,15.*h/360.))*(.6f+energy);
            scene.addGlint(glintPosition,reach,energy);
        }
    }
    return scene;
}
inline RGBA samplePlate(const World& src,double x,double y){
    return src.sample(std::clamp(x,0.,double(src.w-1)),std::clamp(y,0.,double(src.h-1)));
}
inline RGBA shade(const Scene& s,const World& src,const Params& p,int x,int y){
    const RGBA base=src.read(x,y);
    RGBA out=p.output==1?base:RGBA{};
    for(int id:s.bins[(y/32)*s.cols+x/32]){
        auto& f=s.facets[id];
        if(x<f.x0||x>f.x1||y<f.y0||y>f.y1)continue;
        float d=1.e9f;
        for(int k=0;k<f.n;++k){auto e=f.edges[k];d=std::min(d,e.a*(x+.5f)+e.b*(y+.5f)+e.c);}
        float coverage=sat(d+.5f);if(coverage<=0)continue;
        if(p.output==3){out=mix(out,{1,1,1,1},coverage);continue;}
        float edge=sat(1.f-std::max(d,0.f)/f.edgeWidth)*f.line;
        float band=float((x-f.centre.x)*f.bandX+(y-f.centre.y)*f.bandY)+f.bandOffset;
        float strip=sat(1.f-std::abs(band));
        float light=sat(f.shine+edge+f.bandLight*strip*strip);
        RGBA optical;
        if(p.output==4){optical={p.tint.r*light,p.tint.g*light,p.tint.b*light,light};}
        else {
            V loc=f.centre+(V{double(x),double(y)}-f.centre)*f.zoom+f.offset;
            RGBA through=samplePlate(src,loc.x,loc.y);
            if(p.prism>0){
                V split=f.offset*(p.prism*.22);
                auto red=samplePlate(src,loc.x+split.x,loc.y+split.y),blue=samplePlate(src,loc.x-split.x,loc.y-split.y);
                if(red.a>.0001f)through.r=red.r/red.a*through.a;
                if(blue.a>.0001f)through.b=blue.b/blue.a*through.a;
            }
            RGBA echo=samplePlate(src,2*f.centre.x-x+f.offset.x,2*f.centre.y-y+f.offset.y);
            through=mix(through,echo,sat(f.reflect));
            through.r*=1-f.absorb*(1-p.tint.r);through.g*=1-f.absorb*(1-p.tint.g);through.b*=1-f.absorb*(1-p.tint.b);
            optical=mix(through,p.tint,light);
        }
        out=mix(out,optical,coverage);
    }
    if(p.output!=3)for(int id:s.glintBins[(y/32)*s.cols+x/32]){
        const auto& g=s.glints[id];
        double dx=x+.5-g.point.x,dy=y+.5-g.point.y;
        float u=float(std::abs(.958*dx+.287*dy)),v=float(std::abs(-.287*dx+.958*dy));
        float width=std::max(.60f,g.reach*.09f);
        float ray=sat(1-u/g.reach)*sat(1-v/width);
        ray=std::max(ray,sat(1-v/(.73f*g.reach))*sat(1-u/width));
        out=mix(out,p.tint,sat(ray*ray*g.energy));
    }
    return mix(p.output==1?base:RGBA{},out,p.strength);
}
}}
