#pragma once
#include "bow_surface.h"

namespace ztfx::practical::bow {
#include "bow_field.inl"

inline void render(water::Painter& p,unsigned seed){
    using namespace waterforms;
    const auto& o=p.o;
    const float H=float(p.out.h),scale=H*2.64f*std::sqrt(o.size);
    const float time=o.t*o.speed*p.l.tempo*.32f+.15f+.13f*rnd(seed);
    // Overlap the dying wake with the next impact. Seekability and particle IDs
    // come from the baked solver positions, including during a reverse scrub.
    constexpr float interval=.47f;
    const float cycle=std::floor(time/interval);
    const float local=time-cycle*interval;
    for(int previous=1;previous>=0;--previous){
        const float age=local+interval*previous,sample=age*96.f;
        if(sample>=80.f)continue;
        int frame=int(sample);float blend=sample-frame;
        unsigned shot=hash(seed+unsigned(int(std::fmod(cycle-previous,65536.f))));
        float angle=.43f+.40f*(rnd(shot)-.5f),cs=std::cos(angle),sn=std::sin(angle);
        float opacity=smooth(age/.07f)*smooth((.77f-age)/.19f);
        if(opacity<.001f)continue;
        float cx=p.out.w*.5f+o.x+scale*(.024f*(rnd(shot+9)-.5f)-.095f);
        float cy=H*.68f+o.y;
        float exposure=std::min(.65f,o.shutter*o.frame*o.speed*p.l.tempo*.32f*96*.5f);
        liquid(p,frame,blend,opacity,scale,cx,cy,cs,sn);
        for(int i=0;i<count;++i){
            auto a=decode(frames[frame],i),b=decode(frames[frame+1],i);
            float x=mix(a.x,b.x,blend),y=mix(a.y,b.y,blend),z=mix(a.z,b.z,blend);
            float lift=smooth((y-.027f)/.035f);
            if(lift<=0)continue;
            float neighbors=mix(a.neighbors,b.neighbors,blend);
            float connected=smooth((neighbors-.15f)/2.50f);
            unsigned id=hash(shot+i*257u);float variety=rnd(id);
            float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
            float airy=1-connected;
            x+=o.windBias*.085f*age*age*airy;
            float lateral=cs*x+sn*z,depth=cs*z-sn*x;
            float sx=cx+scale*lateral,sy=cy+scale*(-.967f*y+.254f*depth);
            float sz=scale*(.967f*depth+.254f*y);
            if(airy>.02f){
                float alpha=opacity*sat(o.amount)*lift*airy*airy*(.12f+.48f*variety)*std::min(1.f,o.breakup);
                float vx=scale*exposure*(cs*dx+sn*dz),vd=cs*dz-sn*dx;
                float vy=scale*exposure*(-.967f*dy+.254f*vd);
                float vz=-scale*exposure*(.967f*vd+.254f*dy);
                // A droplet has a short curved specular highlight. Long uniform
                // rain streaks turn fine spray into rows of dashes on black.
                float rad=scale*lift*(.00040f+.00165f*variety*variety*variety);
                float travel=std::sqrt(vx*vx+vy*vy+vz*vz);
                float exposureFrac=std::min(1.f,.8f*rad/std::max(.001f,travel));
                float glint=alpha*(.25f+.75f*variety)*std::min(1.f,(rad+.2f)/(.24f*travel+.2f));
                p.strand(sx-vx*exposureFrac,sy-vy*exposureFrac,sx+vx*exposureFrac,sy+vy*exposureFrac,
                         rad*.76f,rad,glint,-sz-vz*exposureFrac,-sz+vz*exposureFrac);
                // Sub-grid spray separates from a stretching parcel and keeps
                // its bulk velocity, with a small spread in exit directions.
                float separation=airy*lift*std::min(.24f,age)*scale*o.breakup;
                for(int k=0;k<3;++k){
                    unsigned sub=id+709u*k;
                    float xx=sx+separation*(rnd(sub+21)-.5f)*.16f;
                    float yy=sy-separation*rnd(sub+14)*.14f;
                    float zz=-sz+separation*(rnd(sub+9)-.5f)*.18f;
                    float micro=scale*(.00023f+.00060f*rnd(sub+3));
                    p.strand(xx,yy,xx+.25f*vx*exposureFrac,yy+.25f*vy*exposureFrac,micro,micro*.83f,
                             alpha*(.25f+.62f*rnd(sub+5)),zz,zz+.25f*vz*exposureFrac);
                }
            }
        }
    }
}
}
