#pragma once
// zt.face::GridSample3D - trilinear grid sampling on NCDHW volumes (zero padding, align_corners=0).
// DirectML cannot run ONNX GridSample on 5-D input, so warping_spade_zt.onnx (see
// tools/patch_generator.py) routes those two nodes here and everything else stays on the GPU.
#include <ppl.h>

namespace ztfx::transfer {
struct GridSample3DKernel {
    GridSample3DKernel(const OrtApi&,const OrtKernelInfo*) {}
    void Compute(OrtKernelContext* raw) {
        Ort::KernelContext context(raw);
        auto input=context.GetInput(0), grid=context.GetInput(1);
        auto shape=input.GetTensorTypeAndShapeInfo().GetShape();
        auto gridShape=grid.GetTensorTypeAndShapeInfo().GetShape();
        if(shape.size()!=5 || gridShape.size()!=5 || gridShape[4]!=3 || gridShape[0]!=shape[0])
            throw std::runtime_error("GridSample3D: unexpected tensor shapes.");
        const int64_t N=shape[0],C=shape[1],D=shape[2],H=shape[3],W=shape[4];
        const int64_t Do=gridShape[1],Ho=gridShape[2],Wo=gridShape[3];
        const int64_t dims[]={N,C,Do,Ho,Wo};
        auto output=context.GetOutput(0,dims,5);
        const float* src=input.GetTensorData<float>();
        const float* g=grid.GetTensorData<float>();
        float* dst=output.GetTensorMutableData<float>();
        const int64_t inPlane=H*W,inVolume=D*inPlane,outPlane=Ho*Wo,outVolume=Do*outPlane;
        concurrency::parallel_for(int64_t(0),N*Do,[&](int64_t job) {
            const int64_t n=job/Do,z=job%Do;
            const float* volume=src+n*C*inVolume;
            const float* coords=g+(n*outVolume+z*outPlane)*3;
            float* out=dst+n*C*outVolume+z*outPlane;
            for(int64_t i=0;i<outPlane;++i,coords+=3) {
                float x=((coords[0]+1)*W-1)*.5f,y=((coords[1]+1)*H-1)*.5f,d=((coords[2]+1)*D-1)*.5f;
                float fx=std::floor(x),fy=std::floor(y),fd=std::floor(d);
                int64_t offsets[8]; float weights[8]; int taps=0;
                if(x>-1 && y>-1 && d>-1 && x<W && y<H && d<D) {   // also rejects NaN
                    const int64_t x0=int64_t(fx),y0=int64_t(fy),d0=int64_t(fd);
                    const float tx=x-fx,ty=y-fy,td=d-fd;
                    for(int corner=0;corner<8;++corner) {
                        const int64_t xi=x0+(corner&1),yi=y0+((corner>>1)&1),di=d0+(corner>>2);
                        if(xi<0 || yi<0 || di<0 || xi>=W || yi>=H || di>=D) continue;
                        const float w=((corner&1)?tx:1-tx)*((corner&2)?ty:1-ty)*((corner&4)?td:1-td);
                        if(w==0) continue;
                        offsets[taps]=di*inPlane+yi*W+xi; weights[taps++]=w;
                    }
                }
                for(int64_t c=0;c<C;++c) {
                    const float* channel=volume+c*inVolume;
                    float value=0;
                    for(int t=0;t<taps;++t) value+=channel[offsets[t]]*weights[t];
                    out[c*outVolume+i]=value;
                }
            }
        });
    }
};
struct GridSample3DOp : Ort::CustomOpBase<GridSample3DOp,GridSample3DKernel> {
    void* CreateKernel(const OrtApi& api,const OrtKernelInfo* info) const {return new GridSample3DKernel(api,info);}
    const char* GetName() const {return "GridSample3D";}
    size_t GetInputTypeCount() const {return 2;}
    ONNXTensorElementDataType GetInputType(size_t) const {return ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;}
    size_t GetOutputTypeCount() const {return 1;}
    ONNXTensorElementDataType GetOutputType(size_t) const {return ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;}
};
}
