#pragma once
#include "water_forms.h"
namespace ztfx::practical::bow {
namespace cache {
#include "bow_density.inl"
}
struct V {float x,y,z;};
inline V add(V a,V b,float t){return {a.x+t*b.x,a.y+t*b.y,a.z+t*b.z};}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V unit(V a){float n=1/std::sqrt(std::max(.000001f,dot(a,a)));return {a.x*n,a.y*n,a.z*n};}
constexpr int nx=152,ny=66,nz=78;
struct Grid {
    std::vector<float> values=std::vector<float>(nx*ny*nz);
    static constexpr int tileX=(nx+3)/4,tileY=(ny+3)/4,tileZ=(nz+3)/4;
    std::vector<unsigned char> occupied=std::vector<unsigned char>(tileX*tileY*tileZ);
    int first[3]={nx,ny,nz},last[3]={0,0,0};
    void decode(int frame,float weight){
        if(weight<=0)return;
        static const auto bytes=[]{
            std::array<unsigned,128> alphabet{};
            const char* base="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            for(unsigned i=0;i<64;++i)alphabet[unsigned(base[i])]=i;
            std::vector<unsigned char> data;unsigned carry=0;int bits=0;
            for(auto* chunk:cache::volume64)for(auto* c=chunk;*c&&*c!='=';++c){
                carry=(carry<<6)|alphabet[unsigned(*c)];bits+=6;
                if(bits>=8){bits-=8;data.push_back(static_cast<unsigned char>(carry>>bits));}
            }
            return data;
        }();
        auto* data=bytes.data()+cache::offsets[frame];
        for(int z=0;z<nz;++z)for(int y=0;y<ny;++y){
            int left=*data++,len=*data++;
            if(len&&y>=4){
                float* row=values.data()+(z*ny+y)*nx+left;
                int a=nx,b=-1;
                for(int i=0;i<len;++i){
                    row[i]+=weight*data[i];
                    if(data[i]>=53){a=std::min(a,left+i);b=left+i;}
                }
                if(a<=b&&y>=6){
                    a=std::max(0,a-1);b=std::min(nx-1,b+1);
                    first[0]=std::min(first[0],a);last[0]=std::max(last[0],b);
                    first[1]=std::min(first[1],y-1);last[1]=std::max(last[1],y+1);
                    first[2]=std::min(first[2],z-1);last[2]=std::max(last[2],z+1);
                    for(int c=std::max(0,z-1)/4;c<=z/4;++c)for(int j=(y-1)/4;j<=y/4;++j)
                        std::fill_n(&occupied[(c*tileY+j)*tileX+a/4],b/4-a/4+1,1);
                }
            }
            data+=len;
        }
    }
    float sample(V q)const{
        if(q.x<0||q.x>=nx-1||q.y<0||q.y>=ny-1||q.z<0||q.z>=nz-1)return 0;
        int x=int(q.x),y=int(q.y),z=int(q.z);
        float u=q.x-x,v=q.y-y,w=q.z-z;
        const float* a=values.data()+(z*ny+y)*nx+x;
        auto line=[&](int k){return a[k]+u*(a[k+1]-a[k]);};
        float p=line(0),s=line(nx*ny);
        return (p+v*(line(nx)-p))*(1-w)+(s+v*(line(nx*ny+nx)-s))*w;
    }
};
struct LiquidPixel {float r=0,g=0,b=0,a=0;};
inline void liquid(water::Painter& p,int frame,float blend,float opacity,float scale,float cx,float cy,float cs,float sn){
    if(opacity<.008f)return;
    Grid g;g.decode(frame,1-blend);g.decode(frame+1,blend);
    if(g.first[0]>=g.last[0])return;
    const auto& o=p.o;const auto& c=o.camera;
    const float spread=c.hasCamera?std::max(.015f,o.depthSpread):1.f;
    const float pitch=.254f,level=.967203f,cell=.005f*scale;
    auto vectorToGrid=[&](V v){
        float back=-v.z/spread,depth=pitch*v.y+level*back;
        return V{(cs*v.x-sn*depth)/cell,(-level*v.y+pitch*back)/cell,(sn*v.x+cs*depth)/cell};
    };
    auto originToGrid=[&](V v){
        auto q=vectorToGrid({v.x-cx,v.y-cy,v.z-o.emitterZ});
        q.x+=54;q.z+=39;return q;
    };
    float x0=float(p.out.w),x1=0,y0=float(p.out.h),y1=0;bool front=false,behind=false;
    for(int i=0;i<8;++i){
        float x=float((i&1)?g.last[0]:g.first[0])-54;
        float y=float((i&2)?g.last[1]:g.first[1]);
        float z=float((i&4)?g.last[2]:g.first[2])-39;
        float deep=-sn*x+cs*z;
        float wx=cx+cell*(cs*x+sn*z),wy=cy+cell*(-level*y+pitch*deep),wz=-cell*(pitch*y+level*deep);
        if(!project(o,wx,wy,wz)){behind=true;continue;}
        front=true;x0=std::min(x0,wx);x1=std::max(x1,wx);y0=std::min(y0,wy);y1=std::max(y1,wy);
    }
    if(!front)return;
    if(behind){x0=y0=0;x1=float(p.out.w);y1=float(p.out.h);}
    auto clip=[](float v,int limit){return int(std::clamp(v,0.f,float(limit)));};
    int left=clip(std::floor(x0)-1,p.out.w),right=clip(std::ceil(x1)+2,p.out.w);
    int top=clip(std::floor(y0)-1,p.out.h),bottom=clip(std::ceil(y1)+2,p.out.h);
    if(left>=right||top>=bottom)return;
    // One ray per output pixel (Standard, Fine) so the water's outline is as sharp as the frame; Preview is coarse.
    int stride=o.quality==0?std::max(1,int(std::ceil(p.out.h/300.f))):std::max(1,int(p.out.h/(o.quality==1?1400.f:2200.f)+.5f));
    int cols=(right-left+stride-1)/stride+1,rows=(bottom-top+stride-1)/stride+1;
    std::vector<LiquidPixel> pixels(size_t(cols)*rows);
    constexpr float iso=54.f;
    for(int j=0;j<rows;++j)for(int i=0;i<cols;++i){
        float sx=left+i*stride+.5f,sy=top+j*stride+.5f;
        V from={sx,sy,o.emitterZ-3.f*scale},ray={0,0,1};
        if(c.hasCamera){
            float u=(sx-c.cx)/c.dist,v=(sy-c.cy)/c.dist;
            from={c.px,c.py,c.pz};ray={c.zx+u*c.xx+v*c.yx,c.zy+u*c.xy+v*c.yy,c.zz+u*c.xz+v*c.yz};
        }
        V q=originToGrid(from),d=unit(vectorToGrid(ray));float enter=0,leave=1.e20f;
        const float origins[]={q.x,q.y,q.z},dirs[]={d.x,d.y,d.z};
        for(int k=0;k<3;++k){
            float v=dirs[k],v0=g.first[k]-.25f-origins[k],v1=g.last[k]+.25f-origins[k];
            if(std::abs(v)<1.e-7f){if(v0>0||v1<0)leave=-1;continue;}
            float a=v0/v,b=v1/v;enter=std::max(enter,std::min(a,b));leave=std::min(leave,std::max(a,b));
        }
        if(leave<=enter)continue;
        constexpr float dt=.91f;float density=0,prev=0;bool hit=false;
        V pos=add(q,d,enter);
        for(float t=enter;t<leave;){
            int tx=int(std::clamp(pos.x,0.f,float(nx-1)))/4,ty=int(std::clamp(pos.y,0.f,float(ny-1)))/4,tz=int(std::clamp(pos.z,0.f,float(nz-1)))/4;
            float advance=dt;
            if(!g.occupied[(tz*g.tileY+ty)*g.tileX+tx]){
                auto exitAt=[](int tile,float q,float v){return std::abs(v)<1.e-6f?1.e9f:((tile+(v>0))*4.f-q)/v;};
                advance=std::max(dt,std::min({exitAt(tx,pos.x,d.x),exitAt(ty,pos.y,d.y),exitAt(tz,pos.z,d.z)})+.001f);
                prev=0;
            }else{
                density=g.sample(pos);
                if(density>=iso){pos=add(pos,d,-dt*sat((density-iso)/std::max(.001f,density-prev)));hit=true;break;}
                prev=density;
            }
            t+=advance;pos=add(pos,d,advance);
        }
        if(!hit)continue;
        // Suppress the undisturbed waterline under the moving crest. A soft
        // vertical transition keeps the optical pass usable over a dark plate.
        float weight=opacity*waterforms::smooth((pos.y-5.5f)/6.2f)*sat(o.amount);
        if(weight<.002f)continue;
        float gx=g.sample({pos.x-.72f,pos.y,pos.z})-g.sample({pos.x+.72f,pos.y,pos.z});
        float gy=g.sample({pos.x,pos.y-.72f,pos.z})-g.sample({pos.x,pos.y+.72f,pos.z});
        float gz=g.sample({pos.x,pos.y,pos.z-.72f})-g.sample({pos.x,pos.y,pos.z+.72f});
        float deep=-sn*gx+cs*gz;
        V normal=unit({cs*gx+sn*gz,-level*gy+pitch*deep,(-pitch*gy-level*deep)/spread});
        ray=unit(ray);float facing=std::clamp(-dot(normal,ray),0.f,1.f);
        V reflected=add(ray,normal,2*facing);
        // A broad overhead softbox and a narrow rear strip are reflected by
        // the water-air interface. Most directions see the black surround.
        float key=std::exp(-4.f*(reflected.x+.37f)*(reflected.x+.37f)-30.f*(reflected.y+.68f)*(reflected.y+.68f));
        float strip=std::exp(-110.f*(reflected.y+.04f+.20f*reflected.x)*(reflected.y+.04f+.20f*reflected.x));
        float fres=.0204f+.9796f*std::pow(1-facing,5.f);
        float side=std::exp(-11.f*(reflected.x-.72f)*(reflected.x-.72f)-3.f*(reflected.y+.18f)*(reflected.y+.18f));
        float sky=sat(.50f-.75f*reflected.y);
        float light=o.light*((.18f+2.40f*key+1.42f*strip+.95f*side+.56f*sky)*fres+.32f*key+.14f*strip+.12f*side+.040f*sky);
        float tint[3]={1,1,1};
        const photo::Surround* env=water::sceneLight();
        if(env){
            // Lit by the scene: the surface mirrors the plate in the reflected direction, and the studio lobes
            // become the scene's own key light (bright on a day plate, a few glints at night).
            float e[3];env->at(sx/float(p.out.w)+reflected.x*.18f,sy/float(p.out.h)-.1f+reflected.y*.3f,e);
            const float el=(.3f*e[0]+.59f*e[1]+.11f*e[2])/255.f,kl=env->key*1.25f;
            light=o.light*((.06f+1.5f*el+(2.40f*key+1.42f*strip+.95f*side)*kl)*fres+(.32f*key+.14f*strip+.12f*side)*kl*.8f+.06f*sky*el);
            const float n=std::max({e[0],e[1],e[2],1.f});for(int k=0;k<3;++k)tint[k]=.55f+.45f*e[k]/n;
        }
        // Local optical depth distinguishes a thin lip from a solid crest.
        float inside=g.sample(add(pos,d,1.3f))+.55f*g.sample(add(pos,d,3.2f));
        float thickness=inside/(104.f+inside);
        float mapped=light/(1.f+light);
        float signal=std::sqrt(mapped)*(.64f+.36f*mapped);
        float cover=sat(.028f+.085f*thickness+fres*.65f+signal*.46f);
        float r=(.003f+signal*.91f)*tint[0],gg=(.006f+.010f*thickness+signal*.95f)*tint[1],b=(.009f+.014f*thickness+signal*.97f)*tint[2];
        if(p.foam>0){
            // Thick, churned water is full of air: white foam in broken cells, lit by the scene.
            const float sc=p.out.h/1080.f;
            const float nz=.55f*water::valueNoise(sx*.05f/sc,sy*.05f/sc)+.3f*water::valueNoise(sx*.14f/sc,sy*.14f/sc)+.15f*water::valueNoise(sx*.4f/sc,sy*.4f/sc);
            // Air is trapped where the sheet folds and breaks (steep, grazing faces), not over smooth glassy water.
            const float churn=sat((1-facing)*1.6f-.35f);
            const float f=p.foam*sat((thickness-.25f)*2.f)*sat((nz-.5f)*3.5f)*churn*.75f;
            // Foam scatters light from every direction: nearly neutral, brighter where the scene is bright.
            float fl[3]={1,1,1},lv=.85f;
            if(env){
                float e[3];env->at(sx/float(p.out.w),sy/float(p.out.h),e);
                const float el=(.3f*e[0]+.59f*e[1]+.11f*e[2])/255.f;
                lv=std::clamp(.18f+.55f*env->key+1.f*el,.25f,.8f);
                const float n=std::max({e[0],e[1],e[2],1.f});
                for(int k=0;k<3;++k)fl[k]=.8f+.2f*e[k]/n;
            }
            r=r*(1-f)+lv*(.86f+.14f*nz)*fl[0]*f;gg=gg*(1-f)+lv*(.88f+.12f*nz)*fl[1]*f;b=b*(1-f)+lv*(.9f+.1f*nz)*fl[2]*f;
            cover=cover*(1-f)+f;
        }
        cover=std::max({cover,r,gg,b});
        if(!o.only&&p.plate.base){
            float du=c.hasCamera?normal.x*c.xx+normal.y*c.xy+normal.z*c.xz:normal.x;
            float dv=c.hasCamera?normal.x*c.yx+normal.y*c.yy+normal.z*c.yz:normal.y;
            float offset=cell*(1.f+5.f*thickness);
            auto bg=p.samplePlate(sx-du*offset,sy-dv*offset);float trans=1-cover;
            r+=trans*bg.r/255;gg+=trans*bg.g/255;b+=trans*bg.b/255;cover+=trans*bg.a/255;
        }
        pixels[j*cols+i]={255*r*weight,255*gg*weight,255*b*weight,weight*cover};
    }
    for(int y=top;y<bottom;++y)for(int x=left;x<right;++x){
        int i=(x-left)/stride,j=(y-top)/stride;
        auto* a=pixels.data()+j*cols+i;
        float u=float((x-left)%stride)/stride,v=float((y-top)%stride)/stride;
        auto sample=[&](float LiquidPixel::*k){
            return waterforms::mix(waterforms::mix(a[0].*k,a[1].*k,u),waterforms::mix(a[cols].*k,a[cols+1].*k,u),v);
        };
        float alpha=sample(&LiquidPixel::a);if(alpha<.001f)continue;
        auto& dst=p.out.row(y)[x];float keep=1-alpha;
        auto byte=[](float n){return static_cast<A_u_char>(std::clamp(n+.5f,0.f,255.f));};
        dst={byte(255*alpha+keep*dst.alpha),byte(sample(&LiquidPixel::r)+keep*dst.red),
             byte(sample(&LiquidPixel::g)+keep*dst.green),byte(sample(&LiquidPixel::b)+keep*dst.blue)};
    }
}
}
