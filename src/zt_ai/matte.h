#pragma once
// Character matte for a frame with the ISNet anime segmentation network (SkyTNT anime-segmentation,
// Apache-2.0). Used by ZT AI Matte and, for exact silhouettes, by ZT AI Parallax.
#include "plugin.h"

namespace ztai {
struct MatteMap {int w=0,h=0; std::vector<float> v; float coverage=0;};   // 0 = background, 1 = character

class Character {
    Model model;
    Cache<MatteMap> cache{16};
public:
    void reset() {cache.clear(); model=Model();}
    std::shared_ptr<MatteMap> get(const Img& src) {
        const uint64_t key=fingerprint(src,0x4D415454u);
        if(auto hit=cache.find(key)) return hit;
        if(!model) model.load(runtime(),L"isnetis.onnx");
        // The network wants 1024 x 1024: fit the frame inside, centred, black bars around it.
        constexpr int side=1024;
        const double scale=double(side)/std::max(src.w,src.h);
        const int w=std::clamp(int(std::lround(src.w*scale)),1,side), h=std::clamp(int(std::lround(src.h*scale)),1,side);
        const int left=(side-w)/2, top=(side-h)/2;
        Planes fitted=toPlanes(src,w,h), input(3,side,side);
        for(int c=0;c<3;++c) for(int y=0;y<h;++y)
            std::memcpy(input.plane(c)+size_t(y+top)*side+left,fitted.plane(c)+size_t(y)*w,size_t(w)*sizeof(float));
        Planes out=model.run(input);
        if(out.w!=side || out.h!=side) throw std::runtime_error("Unexpected matte size.");
        MatteMap matte; matte.w=w; matte.h=h; matte.v.resize(size_t(w)*h);
        double total=0;
        for(int y=0;y<h;++y) for(int x=0;x<w;++x)
            total+=matte.v[size_t(y)*w+x]=std::clamp(out.plane(0)[size_t(y+top)*side+x+left],0.f,1.f);
        matte.coverage=float(total/double(matte.v.size()));
        return cache.put(key,std::move(matte));
    }
};
}
