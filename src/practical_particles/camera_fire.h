#pragma once
#include "fire_volume.h"

namespace ztfx::practical::spatialfire {
// The legacy renderer stores integrated emission. Two independently animated
// orthogonal emission profiles constrain a bounded 3D density reconstruction.
inline void render(Img& out,const Img& plate,const Options& o,const Look& l,unsigned salt,int style){
    if(o.light<=0)return;
    constexpr int W=320,H=192;
    std::array<std::vector<PF_Pixel>,2> maps;
    Options bake=o;bake.only=true;bake.size=1;bake.x=bake.y=0;bake.camera.hasCamera=false;
    for(int view=0;view<2;++view){
        maps[view].resize(W*H);
        Img img;img.base=maps[view].data();img.rowbytes=W*sizeof(PF_Pixel);img.w=W;img.h=H;
        unsigned seed=view?hash(salt+451):salt;
        if(view){bake.windBias=0;bake.t+=.31f;}
        if(style>=4)volume::render(img,bake,seed,style==5);
        else flame::render(img,img,bake,l,seed,style);
    }
    // Trim the integration box to nonempty texels in each profile.
    int lo[3]={W,H,W},hi[3]={0,0,0};
    std::array<float,H> rowMass{};
    std::array<float,256> opticalDepth{};
    for(int i=0;i<256;++i)opticalDepth[i]=-std::log(std::max(.002f,1.f-i/255.f));
    for(int v=0;v<2;++v)for(int y=0;y<H;++y)for(int x=0;x<W;++x){
        if(maps[v][y*W+x].alpha<2)continue;
        if(v)rowMass[y]+=maps[v][y*W+x].alpha;
        int axis=v?2:0;lo[axis]=std::min(lo[axis],x);hi[axis]=std::max(hi[axis],x+1);
        lo[1]=std::min(lo[1],y);hi[1]=std::max(hi[1],y+1);
    }
    if(hi[0]<=lo[0]||hi[2]<=lo[2])return;
    for(auto& mass:rowMass)mass=1.f/std::max(1.f,mass);
    const float base=style>=4?.79f:((style==1||style==3)?.71f:.68f);
    const float step=out.h*o.size/H;
    const float units[3]={step,step,step*std::max(.008f,o.depthSpread)*(style==1?.33f:style==3?.65f:.82f)};
    const float origin[3]={out.w*.5f+o.x-W*.5f*step,out.h*base+o.y-base*H*step,o.emitterZ-W*.5f*units[2]};
    const auto& c=o.camera;
    float left=float(out.w),right=0,top=float(out.h),bottom=0;
    bool behind=false,front=false;
    for(int i=0;i<8;++i){
        float p[3];for(int k=0;k<3;++k)p[k]=origin[k]+((i&(1<<k))?hi[k]:lo[k])*units[k];
        float x,y,d;
        if(!c.project(p[0],p[1],p[2],x,y,d)){behind=true;continue;}
        front=true;left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);
    }
    if(!front)return;
    if(behind){left=top=0;right=float(out.w);bottom=float(out.h);}
    auto edge=[](float x,int limit){return int(std::clamp(x,0.f,float(limit)));};
    int x0=edge(std::floor(left)-2,out.w),y0=edge(std::floor(top)-2,out.h);
    int x1=edge(std::ceil(right)+2,out.w),y1=edge(std::ceil(bottom)+2,out.h);
    if(x0>=x1||y0>=y1)return;
    const int pitch=std::max(1,int(std::ceil(out.h/float(o.quality==0?240:o.quality==1?720:1440))));
    int cols=(x1-x0+pitch-1)/pitch+1,rows=(y1-y0+pitch-1)/pitch+1;
    struct Light {float r=0,g=0,b=0;};
    std::vector<Light> grid(size_t(cols)*rows);
    const float eye[3]={(c.px-origin[0])/units[0],(c.py-origin[1])/units[1],(c.pz-origin[2])/units[2]};
    for(int j=0;j<rows;++j)for(int i=0;i<cols;++i){
        float u=(x0+i*pitch+.5f-c.cx)/c.dist,v=(y0+j*pitch+.5f-c.cy)/c.dist;
        float dir[3]={(c.zx+c.xx*u+c.yx*v)/units[0],(c.zy+c.xy*u+c.yy*v)/units[1],(c.zz+c.xz*u+c.yz*v)/units[2]};
        float enter=1.f,leave=1.e20f;
        for(int k=0;k<3;++k){
            if(std::abs(dir[k])<1.e-9f){if(eye[k]<lo[k]||eye[k]>=hi[k])leave=-1;continue;}
            float a=(lo[k]-eye[k])/dir[k],b=(hi[k]-eye[k])/dir[k];
            enter=std::max(enter,std::min(a,b));leave=std::min(leave,std::max(a,b));
        }
        if(leave<=enter)continue;
        int samples=std::clamp(int((leave-enter)*std::max({std::abs(dir[0]),std::abs(dir[1]),std::abs(dir[2])})*.8f)+1,2,o.quality==0?32:o.quality==1?64:96);
        float dt=(leave-enter)/samples,weight=dt*std::sqrt(1+u*u+v*v)/units[2];
        Light sum;
        for(int s=0;s<samples;++s){
            float t=enter+(s+.5f)*dt;
            int x=std::clamp(int(eye[0]+dir[0]*t),0,W-1),y=std::clamp(int(eye[1]+dir[1]*t),0,H-1);
            int z=std::clamp(int(eye[2]+dir[2]*t),0,W-1);
            auto a=maps[0][y*W+x],b=maps[1][y*W+z];
            if(!a.alpha||!b.alpha)continue;
            float w=weight*b.alpha*rowMass[y];
            sum.r+=opticalDepth[a.red]*w;sum.g+=opticalDepth[a.green]*w;sum.b+=opticalDepth[a.blue]*w;
        }
        grid[j*cols+i]={1-std::exp(-sum.r),1-std::exp(-sum.g),1-std::exp(-sum.b)};
    }
    for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
        int i=(x-x0)/pitch,j=(y-y0)/pitch;
        auto* a=grid.data()+j*cols+i;float tx=float((x-x0)%pitch)/pitch,ty=float((y-y0)%pitch)/pitch;
        auto sample=[&](float Light::*k){return flame::mix(flame::mix(a[0].*k,a[1].*k,tx),flame::mix(a[cols].*k,a[cols+1].*k,tx),ty);};
        float red=sample(&Light::r),green=sample(&Light::g),blue=sample(&Light::b),alpha=std::max({red,green,blue});
        if(alpha<.001f)continue;
        auto& dst=out.row(y)[x];PF_Pixel bg=dst;
        if(!o.only&&o.shimmer>0&&plate.base&&plate.w&&plate.h){
            float bend=o.shimmer*out.h*.028f/pitch;
            int px=edge(std::round(x+(a[1].r-a[0].r)*bend),plate.w-1),py=edge(std::round(y+(a[cols].r-a[0].r)*bend),plate.h-1);
            bg=plate.row(py)[px];
        }
        float keep=1-alpha;
        dst={A_u_char(255*alpha+bg.alpha*keep+.5f),A_u_char(255*red+bg.red*keep+.5f),
             A_u_char(255*green+bg.green*keep+.5f),A_u_char(255*blue+bg.blue*keep+.5f)};
    }
}
} // namespace ztfx::practical::spatialfire
