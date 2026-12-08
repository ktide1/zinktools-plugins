#pragma once

#include "ZTFX_Common.h"

namespace ztfx::breakup {

struct Params {
    int mode = 1, view = 1, seed = 17;
    float progress = 0, grain = 3.8f, travel = 1.75f, direction = 138;
    float turbulence = 0.7f, gravity = 0.08f, drag = 0.55f, spread = 0.45f;
    float originX = 0.5f, originY = 0.5f;
};

inline void over(PF_Pixel& dst, PF_Pixel src, float amount) {
    const float remainder = 1 - src.alpha * (amount / 255.f);
    dst.alpha = static_cast<A_u_char>(src.alpha * amount + dst.alpha * remainder + .5f);
    dst.red   = static_cast<A_u_char>(src.red   * amount + dst.red   * remainder + .5f);
    dst.green = static_cast<A_u_char>(src.green * amount + dst.green * remainder + .5f);
    dst.blue  = static_cast<A_u_char>(src.blue  * amount + dst.blue  * remainder + .5f);
}

inline void dust(const Img& dst, float x, float y, float radius, float opacity, PF_Pixel color) {
    const float extent = radius + .65f;
    if (x+extent<0 || y+extent<0 || x-extent>=dst.w || y-extent>=dst.h) return;
    const int x0=std::max(0,static_cast<int>(std::floor(x-extent)));
    const int y0=std::max(0,static_cast<int>(std::floor(y-extent)));
    const int x1=std::min(dst.w-1,static_cast<int>(std::ceil(x+extent)));
    const int y1=std::min(dst.h-1,static_cast<int>(std::ceil(y+extent)));
    // A sub-pixel fleck distributes fractional coverage over neighboring samples.
    const float inner=std::max(0.f,radius-.55f);
    const float edgeScale=1.f/std::max(.001f,extent*extent-inner*inner);
    const float energy=opacity*std::min(1.f, radius*radius*2.6f);
    for(int py=y0;py<=y1;++py) {
        PF_Pixel* row=dst.row(py);
        const float dy=py+.5f-y;
        for(int px=x0;px<=x1;++px) {
            const float dx=px+.5f-x;
            const float coverage=saturate((extent*extent-dx*dx-dy*dy)*edgeScale);
            if(coverage>0) over(row[px],color,coverage*energy);
        }
    }
}

inline void render(const Img& src, const Img& dst, const Params& p) {
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h);
    if(w<=0 || h<=0) return;
    const float progress=saturate(p.progress);
    for(int y=0;y<dst.h;++y) {
        std::memset(dst.row(y),0,dst.w*sizeof(PF_Pixel));
        if(progress==0 && p.view<=2 && y<h) std::memcpy(dst.row(y),src.row(y),w*sizeof(PF_Pixel));
    }
    if(progress==0 || progress==1) return;
    // The grid lives in composition-height units so seeds persist at Half/Quarter.
    const float spacing=std::max(h/1080.f, h*clampf(p.grain,1.8f,32.f)/1080.f);
    const int columns=static_cast<int>(std::ceil(w/spacing)), rows=static_cast<int>(std::ceil(h/spacing));
    const float angle=p.direction*kPI/180.f, windX=std::cos(angle),windY=std::sin(angle);
    const float span=std::abs(windX)*w + std::abs(windY)*h;
    // Intact material is written before any dust, preserving overlap and premultiplied alpha.
    struct Site {int col,row; float age; uint32_t id;};
    std::vector<Site> active;
    if(p.view==1 || p.view==3) active.reserve(static_cast<size_t>(columns)*rows/5);
    int left=w,top=h,right=0,bottom=0;
    for(int y=0;y<h;++y) {
        const auto* scan=src.row(y);
        int first=0;while(first<w && !scan[first].alpha) ++first;
        if(first==w) continue;
        int last=w-1;while(last>first && !scan[last].alpha) --last;
        left=std::min(left,first);right=std::max(right,last+1);top=std::min(top,y);bottom=y+1;
    }
    if(right<=left) return;
    const float clock=progress*1.62f;
    const int firstCol=std::max(0,static_cast<int>(left/spacing)-1);
    const int lastCol=std::min(columns,static_cast<int>(right/spacing)+2);
    const int firstRow=std::max(0,static_cast<int>(top/spacing)-1);
    const int lastRow=std::min(rows,static_cast<int>(bottom/spacing)+2);
    for(int j=firstRow;j<lastRow;++j) {
        const int y0=std::min(h,static_cast<int>(std::ceil(j*spacing-.5f)));
        const int y1=std::min(h,static_cast<int>(std::ceil((j+1)*spacing-.5f)));
        const float cy=(j+.5f)*spacing,ny=cy/h;
        for(int i=firstCol;i<lastCol;++i) {
            const int x0=std::min(w,static_cast<int>(std::ceil(i*spacing-.5f)));
            const int x1=std::min(w,static_cast<int>(std::ceil((i+1)*spacing-.5f)));
            const float cx=(i+.5f)*spacing,nx=cx/h;
            const uint32_t id=uint32_t(i)*73856093u ^ uint32_t(j)*19349663u ^ uint32_t(p.seed)*83492791u;
            float order=.5f-((cx-w*.5f)*windX+(cy-h*.5f)*windY)/span;
            if(p.mode==2) {
                const float dx=(cx-p.originX*w)/w,dy=(cy-p.originY*h)/h;
                order=std::sqrt(dx*dx+dy*dy)*1.32f;
            } else if(p.mode==3) {
                order=.35f+.40f*vnoise2(nx*3,ny*3,p.seed+71);
            }
            const float front=.18f*(vnoise2(nx*5,ny*5,p.seed)-.5f) +
                .11f*(vnoise2(nx*15,ny*15,p.seed+25)-.5f) + .10f*(hash1(id)-.5f);
            const float release=clampf(.055f+.87f*order+front,.008f,.94f);
            const float age=clock-release;
            if(age<0 && (p.view==1 || p.view==2)) {
                for(int y=y0;y<y1;++y) std::memcpy(dst.row(y)+x0,src.row(y)+x0,(x1-x0)*sizeof(PF_Pixel));
            } else if(p.view==4 && std::abs(age)<.024f) {
                for(int y=y0;y<y1;++y) for(int x=x0;x<x1;++x) {
                    const A_u_char a=src.row(y)[x].alpha;
                    dst.row(y)[x]={a,a,a,a};
                }
            }
            if(age>=0 && age<.67f && (p.view==1 || p.view==3))
                active.push_back({i,j,age,id});
        }
    }
    for(const Site& s:active) {
        const float cx=(s.col+.12f+.76f*hash1(s.id+1))*spacing;
        const float cy=(s.row+.12f+.76f*hash1(s.id+2))*spacing;
        const PF_Pixel color=src.row(std::min(h-1,int(cy)))[std::min(w-1,int(cx))];
        if(!color.alpha) continue;
        const float life=.43f+.24f*hash1(s.id+3);
        const float t=s.age/life;
        if(t>=1.f) continue;
        const float size=hash1(s.id+4), speed=.50f+.80f*hash1(s.id+5);
        float dx=windX,dy=windY;
        if(p.mode==2) {
            const float rx=cx-p.originX*w,ry=cy-p.originY*h;
            const float inv=1.f/std::sqrt(std::max(.01f,rx*rx+ry*ry));
            dx=rx*inv;dy=ry*inv;
        }
        const float along=h*p.travel*s.age*speed/(1.f+4*p.drag*s.age);
        const float field=vnoise2(cx/h*4.f,cy/h*4.f,p.seed+43);
        const float swirl=std::sin(9.f*field+9.f*s.age+cx/h)*.72f +
                          std::sin(14.f*cy/h-7.f*s.age+3.f*field)*.28f;
        const float lateral=along*(p.turbulence*swirl+(hash1(s.id+6)-.5f)*p.spread*1.7f);
        const float x=cx+dx*along-dy*lateral;
        const float y=cy+dy*along+dx*lateral+h*p.gravity*2.f*s.age*s.age;
        const float radius=spacing*(.38f+.74f*size*size)*(1.f-.37f*t);
        const float opacity=1.f-smoothstepf(.61f,1.f,t);
        dust(dst,x,y,radius,opacity,color);
        // Fine fragments drift at a different speed and curl around each filament.
        const float slip=(hash1(s.id+7)-.5f)*along*.52f;
        const float cross=(hash1(s.id+8)-.5f)*along*.32f;
        dust(dst,x+dx*slip-dy*cross,y+dy*slip+dx*cross,radius*.62f,opacity*.84f,color);
    }
}
} // namespace ztfx::breakup
