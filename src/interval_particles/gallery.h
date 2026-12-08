#pragma once
#include "AE_GeneralPlug.h"
#include "AE_EffectSuites.h"
#include "adobesdk/DrawbotSuite.h"
#include <array>

namespace interval_gallery {
#include "atlas.inc"
constexpr int width=252, height=246;

template<class T> class Suite {
    SPBasicSuite* basic;
    const char* name;
    int version;
    const T* ptr=nullptr;
public:
    Suite(SPBasicSuite* b,const char* n,int v):basic(b),name(n),version(v){
        const void* obj=nullptr;
        if(b && b->AcquireSuite(n,v,&obj)==kSPNoError)ptr=static_cast<const T*>(obj);
    }
    ~Suite(){if(ptr)basic->ReleaseSuite(name,version);}
    const T* operator->()const{return ptr;}
    explicit operator bool()const{return ptr!=nullptr;}
};
constexpr int banks=14;
inline int bankOf(int preset){return preset<=6?0:1+(preset-7)/10;}
inline int first(int bank){return bank==0?1:7+(bank-1)*10;}
inline const std::vector<unsigned char>& indices(){
    static const auto map=[]{
        std::vector<unsigned char> buf(size_t(width)*height*banks);size_t pos=0;
        for(size_t i=0;i<sizeof(runs);i+=2){std::fill_n(buf.data()+pos,runs[i],runs[i+1]);pos+=runs[i];}
        return buf;
    }();
    return map;
}
inline void event(PF_InData* in,PF_ParamDef* preset,PF_EventExtra* ev,int gallery){
    if(!ev || ev->effect_win.area!=PF_EA_CONTROL || ev->effect_win.index!=gallery)return;
    const auto r=ev->effect_win.current_frame;
    int w=std::min(width,int(r.right-r.left)),h=std::min(height,int(r.bottom-r.top));
    if(w<3 || h<2)return;
    const int bank=std::clamp(bankOf(preset->u.pd.value),0,banks-1);
    if(ev->e_type==PF_Event_DO_CLICK){
        const auto pt=ev->u.do_click.screen_point;int x=pt.h-r.left,y=pt.v-r.top;
        if(x<0 || y<0 || x>=w || y>=h)return;
        const int u=x*width/w;
        if(y>=224){
            if(u>65 && u<width-65)return;
            preset->u.pd.value=first((bank+(u<width/2?banks-1:1))%banks);
        }else{
            int tile=3*(y/56)+u/84;
            if(tile>=(bank==0?6:10))return;
            preset->u.pd.value=first(bank)+tile;
        }
        preset->uu.change_flags=PF_ChangeFlag_CHANGED_VALUE;
        ev->evt_out_flags=PF_EO_HANDLED_EVENT|PF_EO_UPDATE_NOW;
        return;
    }
    if(ev->e_type!=PF_Event_DRAW)return;
    Suite<PF_EffectCustomUISuite1> ui(in->pica_basicP,kPFEffectCustomUISuite,kPFEffectCustomUISuiteVersion1);
    Suite<DRAWBOT_DrawbotSuiteCurrent> draw(in->pica_basicP,kDRAWBOT_DrawSuite,kDRAWBOT_DrawSuite_VersionCurrent);
    Suite<DRAWBOT_SupplierSuiteCurrent> supplier(in->pica_basicP,kDRAWBOT_SupplierSuite,kDRAWBOT_SupplierSuite_VersionCurrent);
    Suite<DRAWBOT_SurfaceSuiteCurrent> surface(in->pica_basicP,kDRAWBOT_SurfaceSuite,kDRAWBOT_SurfaceSuite_VersionCurrent);
    if(!ui||!draw||!supplier||!surface)return;
    DRAWBOT_DrawRef ref{};DRAWBOT_SupplierRef src{};DRAWBOT_SurfaceRef dst{};
    if(ui->PF_GetDrawingReference(ev->contextH,&ref)||!ref||draw->GetSupplier(ref,&src)||!src||draw->GetSurface(ref,&dst)||!dst)return;
    std::vector<unsigned char> bgra(size_t(w)*h*4);const auto& map=indices();
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        const int u=x*width/w,v=y;const auto* col=&palette[3*map[(bank*height+v)*width+u]];
        auto* px=&bgra[4*(y*w+x)];px[0]=col[2];px[1]=col[1];px[2]=col[0];px[3]=255;
        if(v<224 && first(bank)+3*(v/56)+u/84==preset->u.pd.value && (v%56>=54 || u%84==0)){px[0]=245;px[1]=186;px[2]=104;}
    }
    DRAWBOT_ImageRef image{};DRAWBOT_PointF32 at={float(r.left),float(r.top)};
    if(!supplier->NewImageFromBuffer(src,w,h,w*4,kDRAWBOT_PixelLayout_32BGRA_Premul,bgra.data(),&image) && image){
        surface->DrawImage(dst,image,&at,1);supplier->ReleaseObject(reinterpret_cast<DRAWBOT_ObjectRef>(image));
        ev->evt_out_flags=PF_EO_HANDLED_EVENT;
    }
}
} // namespace interval_gallery
