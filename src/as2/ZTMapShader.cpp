#include "ZTMapShader.h"
#include "ZTCelShapes.h"
#include <thread>
#include <atomic>
namespace zt {
Image mapToFrame(const Image& src,int w,int h,Pixel fallback){Image result{w,h};result.px.resize(size_t(w)*h);const bool usable=src.valid();parallelRows(h,[&](int y){for(int x=0;x<w;++x){Pixel p=fallback;if(usable){p=src.sample((x+.5f)*src.w/w-.5f,(y+.5f)*src.h/h-.5f);if(p.a>1.e-6f)p.rgb=limit(p.rgb*(1/p.a));else p={fallback.rgb,0};}result.px[size_t(y)*w+x]=p;}});return result;}
static V decode(V v,const Settings& s){v=v*2-V{1,1,1};v.x*=s.normalStrength*(s.flipX?-1:1);v.y*=s.normalStrength*(s.flipY?-1:1);v.z=std::max(v.z,.001f);return unit(v);}
Prepared prepare(const Image& src,const Image& normals,const Image& ao,const Image& depth,const Settings& s){Prepared p;
 p.normal=mapToFrame(normals,src.w,src.h,{{.5f,.5f,1},1});p.ao=mapToFrame(ao,ao.valid()?ao.w:src.w,ao.valid()?ao.h:src.h,{{1,1,1},1});p.depth=mapToFrame(depth,src.w,src.h,{{0,0,0},1});
 for(size_t k=0;k<src.px.size();++k)p.normal.px[k].a=std::min(src.px[k].a,std::min(p.normal.px[k].a,p.depth.px[k].a));
 if(s.cel&&s.normalCleanup>.001f){
  // Filter surface directions, retaining normal discontinuities and transparent boundaries.
  for(int axis=0;axis<2;++axis){Image next=p.normal;parallelRows(src.h,[&](int y){for(int x=0;x<src.w;++x){size_t k=size_t(y)*src.w+x;if(src.px[k].a<=1.e-6f)continue;V center=unit(p.normal.px[k].rgb*2-V{1,1,1}),total{};float weights=0;
   for(int j=-2;j<=2;++j){float offset=j*s.normalCleanup*.5f;Pixel q=p.normal.data(x+(axis==0?offset:0),y+(axis==1?offset:0));V n=unit(q.rgb*2-V{1,1,1});float a=q.a;float depthDelta=std::abs(luma(p.depth.data(x+(axis==0?offset:0),y+(axis==1?offset:0),{{0,0,0},0}).rgb)-luma(p.depth.px[k].rgb));float weight=std::exp(-float(j*j)*.5f-(1-clamp(dot(center,n),-1,1))*16.f-depthDelta*50.f)*a;total=total+n*weight;weights+=weight;}
   if(weights>1.e-7f)next.px[k].rgb=unit(total)*.5f+V{.5f,.5f,.5f};}});p.normal=std::move(next);}
 }
 return p;
}
static float shadow(const Prepared& p,const Settings& s,float x,float y,V light){if(s.depthShadows<=0)return 0;float z=luma(p.depth.sample(x,y).rgb);if(s.invertDepth)z=1-z;z*=s.depthStrength;
 float lateral=std::sqrt(light.x*light.x+light.y*light.y);if(lateral<1.e-6f||light.z<=0)return 0;
 float occ=0;for(int i=1;i<=s.shadowSteps;++i){float t=s.traceLength*i/s.shadowSteps;float u=x+light.x/lateral*t,v=y-light.y/lateral*t;if(u<0||v<0||u>=p.depth.w||v>=p.depth.h)break;
  float d=luma(p.depth.sample(u,v).rgb);if(s.invertDepth)d=1-d;float excess=d*s.depthStrength-z-light.z/lateral*t-s.shadowBias;occ=std::max(occ,smooth(0,std::max(.01f,s.shadowSoftness),excess));}return occ*s.depthShadows;
}
static V gamma(V c,float g){float inv=1/std::max(g,.05f);return limit({std::pow(std::max(c.x,0.f),inv),std::pow(std::max(c.y,0.f),inv),std::pow(std::max(c.z,0.f),inv)});}
static V lightVector(const Settings& s,const Prepared& p,float x,float y){float z=luma(p.depth.sample(x,y).rgb);if(s.invertDepth)z=1-z;return unit(s.point?V{s.light.x-x,s.light.y*-1+y,s.light.z-z*s.depthStrength}:V{s.light.x-p.normal.w*.5f,p.normal.h*.5f-s.light.y,std::abs(s.light.z)<1?(s.light.z<0?-1.f:1.f):s.light.z});}
static V surface(V color,V normal,float ao,V light,float cast,const Settings& s){float ndl=clamp(dot(normal,light));float mask=clamp(std::max(cast,1-ndl)*s.shadowStrength);V direct=V{s.ambient,s.ambient,s.ambient}+s.lightColor*(ndl*s.intensity*(1-cast));V floor=(V{.45f,.45f,.45f}+s.shadowColor*.55f)*std::max(.02f,s.shadowFloor);
 V result=color*(direct*(1-mask)+floor*mask)*ao;
 if(s.specular>0){V halfway=unit(light+V{0,0,1});float exponent=4+124*(1-s.roughness)*(1-s.roughness);result=result+s.lightColor*(std::pow(clamp(dot(normal,halfway)),exponent)*s.specular*(1-mask));}
 return gamma(result,s.gamma);
}
static V cel(V color,float energy,const Settings& s,float overrideLit=-1,float overrideHigh=0){float lit=smooth(s.threshold-s.feather,s.threshold+s.feather,energy);float high=s.tones==3?smooth(s.highlightThreshold-s.feather,s.highlightThreshold+s.feather,energy):0;
 if(overrideLit>=0){lit=overrideLit;high=overrideHigh;}
 V bright=color*(V{s.ambient,s.ambient,s.ambient}+s.lightColor*s.intensity);
 V shade=color*(V{s.ambient,s.ambient,s.ambient}+s.lightColor*(s.intensity*s.shadowFloor))*(V{.45f,.45f,.45f}+s.shadowColor*.55f);
 shade=mix(bright,shade,s.shadowStrength);
 return gamma(mix(shade,bright,lit)+bright*(high*s.highlightGain),s.gamma);
}
bool render(const Image& src,const Prepared& p,const Settings& s,Image& out,const std::function<bool()>& abort){out={src.w,src.h};out.px.resize(src.px.size());Image shapes;
 if(s.cel&&s.graphic&&(s.view==1||s.view==8)){Image energy{src.w,src.h};energy.px.resize(src.px.size());if(!parallelRows(src.h,[&](int y){for(int x=0;x<src.w;++x){size_t k=size_t(y)*src.w+x;V n=decode(p.normal.px[k].rgb,s),l=lightVector(s,p,float(x),float(y));float ao=luma(p.ao.data((x+.5f)*p.ao.w/src.w-.5f,(y+.5f)*p.ao.h/src.h-.5f,{{1,1,1},0}).rgb);if(s.invertAO)ao=1-ao;ao=1+(clamp(ao)-1)*s.aoStrength;float cast=shadow(p,s,float(x),float(y),l);energy.px[k]={{(s.ambient+clamp(dot(n,l))*s.intensity*(1-cast))*ao,0,0},1};}},abort,16))return false;shapes=celShapes(energy,p.normal,p.depth,s);if(abort&&abort())return false;}
 // AE callbacks stay on the calling thread; workers only access this render's buffers.
 return parallelRows(src.h,[&](int y){for(int x=0;x<src.w;++x){size_t k=size_t(y)*src.w+x;Pixel a=src.px[k];if(a.a<=1.e-6f)continue;V color=limit(a.rgb*(1/a.a));V result{};
  int grid=(s.smoothLighting&&s.view==1&&!shapes.valid())?std::clamp(s.samples,1,8):1;
  for(int j=0;j<grid;++j)for(int i=0;i<grid;++i){float u=x+(i+.5f)/grid-.5f,v=y+(j+.5f)/grid-.5f;V raw=p.normal.data(u,v).rgb,n=decode(raw,s),l=lightVector(s,p,u,v);float open=luma(p.ao.data((u+.5f)*p.ao.w/src.w-.5f,(v+.5f)*p.ao.h/src.h-.5f,{{1,1,1},0}).rgb);if(s.invertAO)open=1-open;float ao=1+(clamp(open)-1)*s.aoStrength;float cast=shadow(p,s,u,v,l),ndl=clamp(dot(n,l));V c;
   switch(s.view){case 2:c=raw;break;case 3:c=n*.5f+V{.5f,.5f,.5f};break;case 4:c={ao,ao,ao};break;case 5:{float d=luma(p.depth.sample(u,v).rgb);if(s.invertDepth)d=1-d;c={d,d,d};break;}case 6:c={ndl,ndl,ndl};break;case 7:c={cast,cast,cast};break;case 8:{float m=shapes.valid()?1-shapes.px[k].rgb.x:1-smooth(s.threshold-s.feather,s.threshold+s.feather,(s.ambient+ndl*s.intensity*(1-cast))*ao);c={m,m,m};break;}case 9:{float e=clamp((s.ambient+ndl*s.intensity*(1-cast))*ao);c={e,e,e};break;}default:c=s.cel?cel(color,(s.ambient+ndl*s.intensity*(1-cast))*ao,s,shapes.valid()?shapes.px[k].rgb.x:-1,shapes.valid()?shapes.px[k].rgb.y:0):surface(color,n,ao,l,cast,s);break;}
   result=result+c*(1.f/(grid*grid));
  }
  if(s.view==1&&s.linePreserve>0){float ink=1-smooth(s.lineThreshold-.03f,s.lineThreshold+.03f,luma(color));result=mix(result,color,ink*s.linePreserve);}
  out.px[k]={result*a.a,a.a};
 }},abort,8);
}
}
