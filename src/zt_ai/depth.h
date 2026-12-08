#pragma once
// Monocular depth for a frame with Depth Anything V2 Small (Apache-2.0). Used by ZT AI Depth and ZT AI Parallax.
#include "plugin.h"

namespace ztai {
struct DepthMap {int w=0,h=0; std::vector<float> v;};   // 0 = far, 1 = near

class Depth {
    Model model;
    Cache<DepthMap> cache{16};
public:
    void reset() {cache.clear(); model=Model();}
    // detail: length of the long side the network sees (rounded to its 14-pixel patches).
    std::shared_ptr<DepthMap> get(const Img& image,int detail) {
        const uint64_t key=fingerprint(image,uint64_t(detail));
        if(auto hit=cache.find(key)) return hit;
        if(!model) model.load(runtime(),L"depth_anything_v2_small.onnx");
        const double scale=double(detail)/std::max(image.w,image.h);
        auto patches=[&](int n){return std::max(14,int(std::lround(n*scale/14.0))*14);};
        static const float mean[]={.485f,.456f,.406f}, sd[]={.229f,.224f,.225f};
        Planes out=model.run(toPlanes(image,patches(image.w),patches(image.h),mean,sd));
        DepthMap map; map.w=out.w; map.h=out.h; map.v.assign(out.plane(0),out.plane(0)+size_t(out.w)*out.h);
        // Stretch to 0..1 between the 0.5 % and 99.5 % levels so a few stray values cannot flatten the map.
        std::vector<float> sorted;
        const size_t stride=std::max<size_t>(1,map.v.size()/20000);
        for(size_t i=0;i<map.v.size();i+=stride) sorted.push_back(map.v[i]);
        std::sort(sorted.begin(),sorted.end());
        float lo=sorted[size_t((sorted.size()-1)*.005)], hi=sorted[size_t((sorted.size()-1)*.995)];
        float k=hi>lo?1.f/(hi-lo):0.f;
        for(float& d:map.v) d=std::clamp((d-lo)*k,0.f,1.f);
        return cache.put(key,std::move(map));
    }
};
// The map resampled to w x h, optionally softened by `soften` output pixels.
inline std::vector<float> fit(const DepthMap& map,int w,int h,float soften=0) {
    const DepthMap* source=&map; DepthMap soft;
    int radius=int(soften*map.w/float(std::max(1,w))+.5f);
    if(radius>0) {soft=map; blur(soft.v,soft.w,soft.h,radius); source=&soft;}
    std::vector<float> out(size_t(w)*h);
    const float sx=float(source->w)/w, sy=float(source->h)/h;
    concurrency::parallel_for(0,h,[&](int y) {
        float* row=out.data()+size_t(y)*w;
        for(int x=0;x<w;++x) row[x]=sample(source->v.data(),source->w,source->h,(x+.5f)*sx,(y+.5f)*sy);
    });
    return out;
}
}
