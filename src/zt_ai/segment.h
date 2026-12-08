#pragma once
// Click-to-select for a frame with MobileSAM (MIT; ONNX export by Acly). One encoder pass per frame,
// then a cheap decoder pass per set of clicks. Used by ZT Click Matte and ZT Erase.
#include "plugin.h"

namespace ztai {
struct Pick {float x=0,y=0; bool keep=true;};          // position as 0..1 of the frame
struct Mask {int w=0,h=0; std::vector<float> v;};      // 0 = outside, 1 = picked

class Segmenter {
    std::unique_ptr<Ort::Session> encoder,decoder;
    struct Embedding {int w=0,h=0; std::vector<float> v;};
    Cache<Embedding> embeddings{6};
    Cache<Mask> masks{24};
public:
    void reset() {embeddings.clear(); masks.clear(); encoder.reset(); decoder.reset();}
    // size: 0 = automatic, 1 = small part, 2 = medium, 3 = whole thing.
    std::shared_ptr<Mask> get(const Img& src,const std::vector<Pick>& picks,int size) {
        const uint64_t frame=fingerprint(src,0x53414Du);
        uint64_t key=frame^(uint64_t(size)*0x9E3779B97F4A7C15ull);
        for(const Pick& p:picks) {
            uint32_t bits[2]; std::memcpy(bits,&p.x,8);
            key=(key^bits[0]^(uint64_t(bits[1])<<32)^uint64_t(p.keep))*0x100000001B3ull;
        }
        if(auto hit=masks.find(key)) return hit;
        if(!encoder) encoder=std::make_unique<Ort::Session>(runtime().open(L"zt_select_encoder.onnx"));
        if(!decoder) decoder=std::make_unique<Ort::Session>(runtime().open(L"zt_select_decoder.onnx"));
        auto memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        auto embedding=embeddings.find(frame);
        if(!embedding) {
            const double scale=1024.0/std::max(src.w,src.h);
            Embedding e; e.w=std::clamp(int(std::lround(src.w*scale)),1,1024); e.h=std::clamp(int(std::lround(src.h*scale)),1,1024);
            Planes rgb=toPlanes(src,e.w,e.h);
            const size_t count=size_t(e.w)*e.h;
            std::vector<float> packed(count*3);
            concurrency::parallel_for(0,e.h,[&](int y) {
                const size_t first=size_t(y)*e.w;
                const float* r=rgb.plane(0)+first; const float* g=rgb.plane(1)+first; const float* b=rgb.plane(2)+first;
                float* row=packed.data()+first*3;
                for(int x=0;x<e.w;++x) {
                    row[x*3]=r[x]*255.f; row[x*3+1]=g[x]*255.f; row[x*3+2]=b[x]*255.f;
                }
            });
            const int64_t dims[]={e.h,e.w,3};
            auto tensor=Ort::Value::CreateTensor<float>(memory,packed.data(),packed.size(),dims,3);
            const char* in="input_image"; const char* out="image_embeddings";
            auto result=encoder->Run(Ort::RunOptions{nullptr},&in,&tensor,1,&out,1);
            const float* data=result[0].GetTensorData<float>();
            e.v.assign(data,data+size_t(256)*64*64);
            embedding=embeddings.put(frame,std::move(e));
        }
        const int w=embedding->w, h=embedding->h;
        std::vector<float> coords,labels;
        for(const Pick& p:picks) {coords.push_back(p.x*w); coords.push_back(p.y*h); labels.push_back(p.keep?1.f:0.f);}
        std::vector<float> previous(size_t(256)*256,0.f); float hasPrevious=0, original[2]={float(h),float(w)};
        const char* names[]={"image_embeddings","point_coords","point_labels","mask_input","has_mask_input","orig_im_size"};
        const char* outputs[]={"masks","iou_predictions"};
        // box: x0,y0,x1,y1 in network pixels, or null for clicks only.
        auto decode=[&](const float* box) {
            std::vector<float> c=coords,l=labels;
            if(box) {c.insert(c.end(),box,box+4); l.push_back(2); l.push_back(3);}
            else {c.push_back(0); c.push_back(0); l.push_back(-1);}      // "no box" marker the decoder expects
            const int64_t count=int64_t(l.size());
            const int64_t dEmbedding[]={1,256,64,64}, dCoords[]={1,count,2}, dLabels[]={1,count}, dPrevious[]={1,1,256,256}, dOne[]={1}, dTwo[]={2};
            std::array<Ort::Value,6> inputs{
                Ort::Value::CreateTensor<float>(memory,const_cast<float*>(embedding->v.data()),embedding->v.size(),dEmbedding,4),
                Ort::Value::CreateTensor<float>(memory,c.data(),c.size(),dCoords,3),
                Ort::Value::CreateTensor<float>(memory,l.data(),l.size(),dLabels,2),
                Ort::Value::CreateTensor<float>(memory,previous.data(),previous.size(),dPrevious,4),
                Ort::Value::CreateTensor<float>(memory,&hasPrevious,1,dOne,1),
                Ort::Value::CreateTensor<float>(memory,original,2,dTwo,1)};
            auto result=decoder->Run(Ort::RunOptions{nullptr},names,inputs.data(),6,outputs,2);
            auto shape=result[0].GetTensorTypeAndShapeInfo().GetShape();
            if(shape.size()!=4 || shape[1]<4 || shape[2]!=h || shape[3]!=w) throw std::runtime_error("Unexpected selection size.");
            return result;
        };
        auto result=decode(nullptr);
        const float* scores=result[1].GetTensorData<float>();
        int pick=0, keeps=0;
        for(const Pick& p:picks) keeps+=p.keep;
        if(size>=1 && size<=3) pick=size;
        // The decoder offers a part, a bigger part and the whole thing. Automatic: with one click take the
        // offer it trusts most; with several clicks its combined answer is the reliable one.
        else if(keeps<=1 && picks.size()<=1) {pick=1; for(int i=2;i<4;++i) if(scores[i]>scores[pick]) pick=i;}
        if(size==3) {
            // "Whole thing" from a click or two comes back faint. Its outline is right though, so ask again
            // with a box drawn round it: that answer is solid.
            const float* rough=result[0].GetTensorData<float>()+size_t(3)*w*h;
            int x0=w,y0=h,x1=-1,y1=-1;
            for(int y=0;y<h;++y) for(int x=0;x<w;++x) if(rough[size_t(y)*w+x]>0) {x0=std::min(x0,x); x1=std::max(x1,x); y0=std::min(y0,y); y1=std::max(y1,y);}
            if(x1>x0 && y1>y0) {
                const float box[4]={float(x0),float(y0),float(x1+1),float(y1+1)};
                result=decode(box); pick=0;
            }
        }
        const float* logits=result[0].GetTensorData<float>()+size_t(pick)*w*h;
        Mask mask; mask.w=w; mask.h=h; mask.v.resize(size_t(w)*h);
        concurrency::parallel_for(0,h,[&](int y) {
            const size_t end=size_t(y+1)*w;
            for(size_t i=size_t(y)*w;i<end;++i)
                mask.v[i]=1.f/(1.f+std::exp(-std::clamp(logits[i],-30.f,30.f)));
        });
        return masks.put(key,std::move(mask));
    }
};

// Pulls a soft selection onto the picture's own drawn edges (guided filter), so the cut follows the line art.
inline void snapToEdges(Mask& mask,const Img& src,float strength=1) {
    const int w=mask.w,h=mask.h; const size_t count=size_t(w)*h;
    Planes rgb=toPlanes(src,w,h);
    std::vector<float> I(count),P(count),II(count),IP(count),light(count);
    for(size_t i=0;i<count;++i) {
        light[i]=I[i]=.299f*rgb.plane(0)[i]+.587f*rgb.plane(1)[i]+.114f*rgb.plane(2)[i];
        P[i]=mask.v[i]; II[i]=I[i]*I[i]; IP[i]=I[i]*P[i];
    }
    const int radius=std::max(2,int(std::max(w,h)/220*strength));
    blur(I,w,h,radius,1); blur(P,w,h,radius,1); blur(II,w,h,radius,1); blur(IP,w,h,radius,1);
    std::vector<float> A(count),B(count);
    for(size_t i=0;i<count;++i) {A[i]=(IP[i]-I[i]*P[i])/(II[i]-I[i]*I[i]+1e-3f); B[i]=P[i]-A[i]*I[i];}
    blur(A,w,h,radius,1); blur(B,w,h,radius,1);
    // Only the border band is redrawn: well inside and well outside, the selection stays as the network gave it.
    std::vector<float> band(count);
    for(size_t i=0;i<count;++i) {const float hard=smooth(.4f,.6f,mask.v[i]); band[i]=1-std::fabs(2*hard-1); mask.v[i]=hard;}
    spread(band,w,h,radius); blur(band,w,h,radius,1);
    for(size_t i=0;i<count;++i) {
        const float k=std::clamp(band[i]*2.5f,0.f,1.f);
        mask.v[i]+=(smooth(.3f,.7f,A[i]*light[i]+B[i])-mask.v[i])*k;
    }
}
}
