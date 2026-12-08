#pragma once
namespace ztinterval {
inline const PF_Pixel* scanline(const PF_LayerDef& image,int y){
    return reinterpret_cast<const PF_Pixel*>(reinterpret_cast<const char*>(image.data)+ptrdiff_t(y)*image.rowbytes);
}
// Equal-mass sampling at source resolution keeps thin ink and curved silhouettes away from the vector grid.
inline bool sampleAlpha(const PF_LayerDef& image,std::vector<SceneCell>& cells,bool target){
    uint64_t mass=0;
    for(int y=0;y<image.height;y++){auto row=scanline(image,y);for(int x=0;x<image.width;x++)mass+=row[x].alpha;}
    if(!mass)return false;
    size_t index=0;uint64_t cumulative=0;
    auto threshold=[&](size_t i){return (double(i)+.05+.9*noise01(uint(i),983))*double(mass)/cells.size();};
    double next=threshold(0);
    for(int y=0;y<image.height && index<cells.size();y++){
        auto row=scanline(image,y);
        for(int x=0;x<image.width && index<cells.size();x++){
            cumulative+=row[x].alpha;
            while(index<cells.size() && next<cumulative){
                auto& cell=cells[index];
                float u=(x+noise01(uint(index),71))/image.width,v=(y+noise01(uint(index),72))/image.height;
                if(target){cell.targetX=u;cell.targetY=v;}else{cell.sourceX=u;cell.sourceY=v;}
                next=threshold(++index);
            }
        }
    }
    return true;
}
inline bool readGrid(const PF_LayerDef* image,std::vector<SceneCell>& cells,int channel){
    if(!image || !image->data || image->width<=0 || image->height<=0)return false;
    if(channel)return sampleAlpha(*image,cells,channel==2);
    // For small maps, replicate source texels. For larger maps, average all texels in the footprint.
    for(int y=0;y<64;y++)for(int x=0;x<64;x++){
        int x0=int(int64_t(x)*image->width/64),y0=int(int64_t(y)*image->height/64);
        int x1=std::max(x0+1,int(int64_t(x+1)*image->width/64));
        int y1=std::max(y0+1,int(int64_t(y+1)*image->height/64));
        double vx=0,vy=0;
        for(int j=y0;j<y1;j++){const auto row=scanline(*image,j);for(int i=x0;i<x1;i++){
            auto q=row[i];vx+=255.*q.red-128.*q.alpha;vy+=255.*q.green-128.*q.alpha;
        }}
        const double norm=255.*127.*(x1-x0)*(y1-y0);
        auto& c=cells[y*64+x];c.vx=float(vx/norm);c.vy=float(vy/norm);
    }
    return true;
}
}