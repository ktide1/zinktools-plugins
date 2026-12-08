#pragma once
// Photographic finish for the stamped particle shelves. Stamps no longer blend straight into the 8-bit frame:
// they build a float film of reflected light (premultiplied colour + coverage) and a separate HDR film of
// emitted light. The finish then
//   - lights the reflective particles by the plate around them (a flake in shadow is dark, one against a lit
//     window is bright and takes its colour),
//   - blooms the emitted light the way a lens and sensor do (three scales of halo), and
//   - rolls emitted light off into white-hot instead of clipping each channel to a flat hue.
#include "../ZTFX_Common.h"
#include <vector>
#include <cmath>
#include <algorithm>
namespace ztfx::practical::photo {
struct Film {
    int w=0,h=0; bool emitted=false, reflected=false;
    std::vector<float> c;          // premultiplied reflected rgb (0..255) + coverage (0..1), 4 per pixel
    std::vector<float> e;          // emitted radiance rgb, 255 = white paper, unbounded, 3 per pixel
    void reset(int W,int H){
        w=W;h=H;emitted=reflected=false;
        c.assign(size_t(w)*h*4,0.f);e.assign(size_t(w)*h*3,0.f);
    }
    void over(int x,int y,float r,float g,float b,float a){
        float* p=&c[(size_t(y)*w+x)*4];const float k=1-a;
        p[0]=r*a+p[0]*k;p[1]=g*a+p[1]*k;p[2]=b*a+p[2]*k;p[3]=a+p[3]*k;reflected=true;
    }
    void glow(int x,int y,float r,float g,float b){
        float* p=&e[(size_t(y)*w+x)*3];p[0]+=r;p[1]+=g;p[2]+=b;emitted=true;
    }
};
inline Film*& active(){static thread_local Film* f=nullptr;return f;}
inline Film& scratch(){static thread_local Film f;return f;}

// Colour of a black body at T kelvin, brightest channel = 1 (fit after Tanner Helland).
inline void blackbody(float T,float rgb[3]){
    const float t=std::clamp(T,1000.f,12000.f)/100.f;
    float r,g,b;
    if(t<=66){r=255;g=99.4708f*std::log(t)-161.1196f;}
    else{r=329.6987f*std::pow(t-60,-.1332f);g=288.1222f*std::pow(t-60,-.0755f);}
    if(t>=66)b=255;else if(t<=19)b=0;else b=138.5177f*std::log(t-10)-305.0448f;
    r=std::clamp(r,0.f,255.f);g=std::clamp(g,0.f,255.f);b=std::clamp(b,0.f,255.f);
    // Below ~1900 K the fit keeps too much green for what a sensor records: embers read deep orange-red.
    if(T<1900){const float k=std::clamp((1900-T)/900,0.f,1.f);g*=1-.35f*k;b*=1-k;}
    const float m=std::max({r,g,b,1.f});rgb[0]=r/m;rgb[1]=g/m;rgb[2]=b/m;
}

// Box blur, `passes` times (three passes ~ Gaussian), on a planar float image with `ch` interleaved channels.
inline void boxBlur(std::vector<float>& v,int w,int h,int ch,int r,int passes=3){
    if(r<1||w<2||h<2)return;
    std::vector<float> line(size_t(std::max(w,h))*ch);
    const float inv=1.f/(2*r+1);
    for(int pass=0;pass<passes;++pass){
        for(int y=0;y<h;++y){
            float* row=&v[size_t(y)*w*ch];
            for(int c=0;c<ch;++c){
                float s=row[c]*(r+1);
                for(int i=1;i<=r;++i)s+=row[size_t(std::min(i,w-1))*ch+c];
                for(int x=0;x<w;++x){
                    line[size_t(x)*ch+c]=s*inv;
                    s+=row[size_t(std::min(x+r+1,w-1))*ch+c]-row[size_t(std::max(x-r,0))*ch+c];
                }
            }
            std::copy_n(line.data(),size_t(w)*ch,row);
        }
        for(int x=0;x<w;++x){
            for(int c=0;c<ch;++c){
                auto at=[&](int y)->float&{return v[(size_t(y)*w+x)*ch+c];};
                float s=at(0)*(r+1);
                for(int i=1;i<=r;++i)s+=at(std::min(i,h-1));
                for(int y=0;y<h;++y){
                    line[size_t(y)*ch+c]=s*inv;
                    s+=at(std::min(y+r+1,h-1))-at(std::max(y-r,0));
                }
            }
            for(int y=0;y<h;++y)for(int c=0;c<ch;++c)v[(size_t(y)*w+x)*ch+c]=line[size_t(y)*ch+c];
        }
    }
}
inline unsigned char to8(float x){return static_cast<unsigned char>(std::clamp(x,0.f,255.f)+.5f);}

// Light from the plate around each point: a small, very blurred copy of the plate.
struct Surround {
    int w=0,h=0;std::vector<float> rgb;float mean=.4f,key=.5f;
    void build(const Img& plate,bool use){
        if(!use||!plate.base||plate.w<2||plate.h<2){w=h=1;rgb={110,110,110};mean=.43f;key=.6f;return;}
        const int step=std::max(4,std::max(plate.w,plate.h)/96);
        w=std::max(2,plate.w/step);h=std::max(2,plate.h/step);rgb.assign(size_t(w)*h*3,0.f);
        double total=0;
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            float s[3]={0,0,0};int n=0;
            for(int j=0;j<step;j+=2)for(int i=0;i<step;i+=2){
                const int px=std::min(plate.w-1,x*step+i),py=std::min(plate.h-1,y*step+j);
                const PF_Pixel& p=plate.row(py)[px];s[0]+=p.red;s[1]+=p.green;s[2]+=p.blue;++n;
            }
            for(int c=0;c<3;++c)rgb[(size_t(y)*w+x)*3+c]=s[c]/n;
            total+=(.3*s[0]+.59*s[1]+.11*s[2])/n;
        }
        mean=float(total/(double(w)*h)/255.0);
        // The key light: about the 90th percentile of the plate's brightness (the sky, the lamp, the window).
        std::vector<float> lums(size_t(w)*h);
        for(size_t i=0;i<lums.size();++i)lums[i]=(.3f*rgb[i*3]+.59f*rgb[i*3+1]+.11f*rgb[i*3+2])/255.f;
        const size_t at=size_t(.9*(lums.size()-1));std::nth_element(lums.begin(),lums.begin()+at,lums.end());key=lums[at];
        boxBlur(rgb,w,h,3,std::max(1,w/48),2);
    }
    void at(float fx,float fy,float out[3])const{          // fx, fy in 0..1 of the frame
        const float x=std::clamp(fx*w-.5f,0.f,float(w-1)),y=std::clamp(fy*h-.5f,0.f,float(h-1));
        const int x0=int(x),y0=int(y),x1=std::min(x0+1,w-1),y1=std::min(y0+1,h-1);const float u=x-x0,v=y-y0;
        for(int c=0;c<3;++c){
            const float a=rgb[(size_t(y0)*w+x0)*3+c],b=rgb[(size_t(y0)*w+x1)*3+c];
            const float d=rgb[(size_t(y1)*w+x0)*3+c],e=rgb[(size_t(y1)*w+x1)*3+c];
            out[c]=(a+(b-a)*u)+((d+(e-d)*u)-(a+(b-a)*u))*v;
        }
    }
};

// The plate's own grain/noise, per channel (std-dev in 8-bit levels), and whether it is coarser than a pixel.
// Robust: the median absolute high-pass residual ignores edges and texture, which are a minority of pixels.
struct Grain {float sigma[3]={0,0,0};bool coarse=false;
    void measure(const Img& plate){
        if(!plate.base||plate.w<16||plate.h<16)return;
        const int step=std::max(3,int(std::sqrt(double(plate.w)*plate.h/40000.0)));
        std::vector<float> r1[3],r2[3];
        for(int y=4;y<plate.h-4;y+=step)for(int x=4;x<plate.w-4;x+=step){
            auto px=[&](int xx,int yy)->const PF_Pixel&{return plate.row(yy)[xx];};
            const PF_Pixel &c=px(x,y);
            const PF_Pixel *n1[4]={&px(x-1,y),&px(x+1,y),&px(x,y-1),&px(x,y+1)},*n2[4]={&px(x-2,y),&px(x+2,y),&px(x,y-2),&px(x,y+2)};
            const float cc[3]={float(c.red),float(c.green),float(c.blue)};
            if(cc[0]+cc[1]+cc[2]<6||cc[0]>250||cc[1]>250||cc[2]>250)continue;   // clipped areas carry no grain
            for(int k=0;k<3;++k){
                auto ch=[&](const PF_Pixel* p){return float(k==0?p->red:k==1?p->green:p->blue);};
                r1[k].push_back(std::abs(cc[k]-.25f*(ch(n1[0])+ch(n1[1])+ch(n1[2])+ch(n1[3]))));
                r2[k].push_back(std::abs(cc[k]-.25f*(ch(n2[0])+ch(n2[1])+ch(n2[2])+ch(n2[3]))));
            }
        }
        if(r1[0].size()<200)return;
        auto median=[](std::vector<float>& v){const size_t m=v.size()/2;std::nth_element(v.begin(),v.begin()+m,v.end());return v[m];};
        float ratio=0;
        for(int k=0;k<3;++k){
            const float a=median(r1[k])/.6745f/1.118f,b=median(r2[k])/.6745f/1.118f;  // white noise: residual sd = 1.118 sd
            sigma[k]=std::min(12.f,std::max(a,b));ratio+=b/std::max(.05f,a);
        }
        coarse=ratio/3>1.25f;
    }
};
inline float grainNoise(uint32_t x,uint32_t y,uint32_t seed){      // ~unit gaussian from a hash
    auto h=[](uint32_t v){v^=v>>16;v*=0x7feb352dU;v^=v>>15;v*=0x846ca68bU;v^=v>>16;return v;};
    const uint32_t a=h(x*1973u+y*9277u+seed*26699u),b=h(a+0x9E3779B9u),c=h(b+0x85EBCA6Bu);
    return 2.f*((a&0xffff)+(b&0xffff)+(c&0xffff))/65535.f-3.f;     // sum of 3 uniforms: sd .5, so x2 - 3
}
struct FinishOptions {float ambient=1.f;float bloom=1.f;bool only=false;float light=1.f;float scatter=.15f;float reflect=1.f;uint32_t seed=0;float grain=1.f;bool ownColour=false;};
// Composite the films over dst (which already holds the plate, or is clear in particles-only mode).
inline void finish(Img& dst,const Img& plate,const Film& f,const FinishOptions& fo){
    const int w=std::min(dst.w,f.w),h=std::min(dst.h,f.h);
    Surround env;env.build(plate,!fo.only);
    Grain grain;if(!fo.only&&fo.grain>0)grain.measure(plate);
    const bool addGrain=grain.sigma[0]+grain.sigma[1]+grain.sigma[2]>.3f;
    // Halo of emitted light at three sizes, worked at half size.
    std::vector<float> halo;int hw=0,hh=0;
    if(f.emitted&&fo.bloom>0){
        hw=std::max(2,w/2);hh=std::max(2,h/2);
        std::vector<float> half(size_t(hw)*hh*3,0.f);
        for(int y=0;y<hh;++y)for(int x=0;x<hw;++x)for(int c=0;c<3;++c){
            const int x0=std::min(w-1,2*x),y0=std::min(h-1,2*y),x1=std::min(w-1,x0+1),y1=std::min(h-1,y0+1);
            half[(size_t(y)*hw+x)*3+c]=.25f*(f.e[(size_t(y0)*f.w+x0)*3+c]+f.e[(size_t(y0)*f.w+x1)*3+c]+
                                             f.e[(size_t(y1)*f.w+x0)*3+c]+f.e[(size_t(y1)*f.w+x1)*3+c]);
        }
        const float s=float(h)/1080.f;
        std::vector<float> a=half,b=half,c=half;
        boxBlur(a,hw,hh,3,std::max(1,int(2*s+.5f)));
        boxBlur(b,hw,hh,3,std::max(2,int(7*s+.5f)));
        boxBlur(c,hw,hh,3,std::max(3,int(24*s+.5f)));
        halo.resize(half.size());
        for(size_t i=0;i<halo.size();++i)halo[i]=fo.bloom*(.55f*a[i]+.32f*b[i]+.20f*c[i]);
    }
    auto haloAt=[&](int x,int y,int ch)->float{
        if(halo.empty())return 0.f;
        const float fx=std::clamp((x+.5f)*.5f-.5f,0.f,float(hw-1)),fy=std::clamp((y+.5f)*.5f-.5f,0.f,float(hh-1));
        const int x0=int(fx),y0=int(fy),x1=std::min(x0+1,hw-1),y1=std::min(y0+1,hh-1);const float u=fx-x0,v=fy-y0;
        auto g=[&](int xx,int yy){return halo[(size_t(yy)*hw+xx)*3+ch];};
        return (g(x0,y0)*(1-u)+g(x1,y0)*u)*(1-v)+(g(x0,y1)*(1-u)+g(x1,y1)*u)*v;
    };
    #pragma omp parallel for schedule(dynamic,8)
    for(int y=0;y<h;++y){
        PF_Pixel* row=dst.row(y);
        for(int x=0;x<w;++x){
            const size_t i=size_t(y)*f.w+x;const float* c=&f.c[i*4];const float* e=&f.e[i*3];
            float halo3[3]={haloAt(x,y,0),haloAt(x,y,1),haloAt(x,y,2)};
            const bool lit=c[3]>0, glows=f.emitted&&(e[0]+e[1]+e[2]+halo3[0]+halo3[1]+halo3[2])>.05f;
            if(!lit&&!glows)continue;
            PF_Pixel& d=row[x];
            float o[3]={float(d.red),float(d.green),float(d.blue)};float alpha=d.alpha/255.f;
            if(lit){
                // Reflected light scales with the light around the particle, and picks up some of its colour.
                float s[3];env.at((x+.5f)/w,(y+.5f)/h,s);
                const float lum=(.3f*s[0]+.59f*s[1]+.11f*s[2])/255.f;
                // Mostly the light of the whole scene, a little of the spot just behind (the particle is in front of it).
                // A white particle comes out a little under the scene's key light: grey against a bright
                // overcast sky, dim in a night street, never brighter than what lights it.
                const float level=fo.only?1.f:std::clamp(.22f+.62f*env.key+.35f*std::sqrt(.7f*env.mean+.3f*lum),.4f,1.2f)*fo.ambient+(1-fo.ambient);
                const float sl=std::max(1.f,.3f*s[0]+.59f*s[1]+.11f*s[2]);
                // Forward scattering: drops, flakes and dust light up in front of a light source (a lamp, a
                // window, the sun) and all but vanish against the dark. Only light brighter than the scene's
                // average counts, so an evenly lit day plate is not lifted.
                const float hot=fo.only?0.f:std::max(0.f,lum-.85f*env.mean)/std::max(.15f,1.f-.85f*env.mean);
                const float glowBack=fo.scatter*hot*hot*2.4f*fo.light;
                for(int k=0;k<3;++k){
                    const float tint=fo.only?1.f:1.f+.32f*fo.ambient*(std::clamp(s[k]/sl,.4f,1.8f)-1.f);
                    // Thin leaves and paper pass light through in their own colour (a backlit leaf glows yellow-green).
                    const float through=fo.ownColour?std::pow(c[k]/std::max({c[0],c[1],c[2],1e-4f}),1.6f)*sl:s[k];
                    o[k]=c[k]*level*tint*fo.reflect+c[3]*glowBack*through+o[k]*(1-c[3]);
                }
                alpha=c[3]+alpha*(1-c[3]);
                // The particle covers the plate's grain: give it the same grain back, so it sits in the shot.
                if(addGrain){
                    const uint32_t gx=grain.coarse?uint32_t(x)/2:uint32_t(x),gy=grain.coarse?uint32_t(y)/2:uint32_t(y);
                    const float shared=grainNoise(gx,gy,fo.seed);       // luminance grain, common to all channels
                    for(int k=0;k<3;++k){
                        const float own=grainNoise(gx,gy,fo.seed*7u+101u*(k+1));
                        o[k]+=c[3]*fo.grain*grain.sigma[k]*(.6f*shared+.8f*own);
                    }
                }
            }
            if(glows){
                float add[3];for(int k=0;k<3;++k)add[k]=e[k]+halo3[k];
                // Past white, an emitter's own light spills into the other channels: hot cores go white, not
                // flat orange. Measured on the emitted light alone, so a bright background does not bleach it.
                const float peak=std::max({add[0],add[1],add[2]});
                if(peak>215.f){const float spill=(peak-215.f)*.42f;for(float& v:add)v+=spill;}
                for(int k=0;k<3;++k)o[k]+=add[k];
                for(float& v:o)v=v<205.f?v:205.f+50.f*(1.f-std::exp(-(v-205.f)/50.f));
                if(fo.only)alpha=std::max(alpha,std::min(1.f,std::max({o[0],o[1],o[2]})/255.f));
            }
            d.red=to8(o[0]);d.green=to8(o[1]);d.blue=to8(o[2]);d.alpha=to8(alpha*255.f);
        }
    }
}
}
