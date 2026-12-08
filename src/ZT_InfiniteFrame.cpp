#include "ZTFX_InfiniteFrame.h"
#include "ZTFX_DrawingDesk.h"
#include <memory>
#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION 0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 6
namespace {
using namespace ztfx::infiniteframe;
enum {Input,Mode,Left,Right,Top,Bottom,Guide,Lines,Guard,Seam,View,Score,RefX,RefY,Overlap,PreparedOverlap,End};
DD_SETUP {
    PF_ParamDef def;
    DD_POP("Extension Engine",Mode,7,1,"Hybrid Auto|Smart Edge|Temporal Recovery|Anime Extend|Reference Extend|AI Extend (baked)|Hybrid Ultra (baked)");
    DD_FLOAT("Left Padding (%)",Left,0,200,10);
    DD_FLOAT("Right Padding (%)",Right,0,200,10);
    DD_FLOAT("Top Padding (%)",Top,0,200,15);
    DD_FLOAT("Bottom Padding (%)",Bottom,0,200,15);
    DD_LAYER("Reference or Baked Canvas",Guide);
    DD_FLOAT("Line Continuation (%)",Lines,0,100,100);
    DD_FLOAT("Occlusion Protection (%)",Guard,0,100,75);
    DD_FLOAT("Gradient Continuation (%)",Seam,0,100,70);
    DD_POP("View",View,3,1,"Reconstruction|Confidence|Pixel Source");
    DD_LAYER("Baked Confidence",Score);
    DD_INT("Reference Origin X (-1 auto)",RefX,-1,30000,-1);
    DD_INT("Reference Origin Y (-1 auto)",RefY,-1,30000,-1);
    DD_INT("Source Seam Overlap (px)",Overlap,0,96,12);
    DD_INT("Baked Seam Overlap (-1 unknown)",PreparedOverlap,-1,96,-1);
    out_data->num_params=End;return PF_Err_NONE;
}
struct Frame {
    Params p;int left=0,top=0,right=0,bottom=0,w=0,h=0;
    bool neighbor[2]{},ref=false,score=false;int rx=0,ry=0;PF_LRect tile{};
    void controls(PF_ParamDef** v,int width,int height,PF_InData* in){
        w=width;h=height;p.mode=v[Mode]->u.pd.value;p.view=v[View]->u.pd.value;
        auto pad=[&](int id,int size){return int(std::ceil(size*v[id]->u.fs_d.value*.01-1e-8));};
        left=pad(Left,w);right=pad(Right,w);top=pad(Top,h);bottom=pad(Bottom,h);
        auto widthAt=[&](PF_RationalScale scale){return int(std::ceil(double(v[Overlap]->u.sd.value)*scale.num/std::max<A_long>(1,scale.den)));};
        int horizontal=widthAt(in->downsample_x),vertical=widthAt(in->downsample_y);
        p.overlap={left?horizontal:0,right?horizontal:0,top?vertical:0,bottom?vertical:0};
        p.prepared=p.mode>=6&&v[Overlap]->u.sd.value==v[PreparedOverlap]->u.sd.value;
        rx=v[RefX]->u.sd.value<0?left:int(std::round(double(v[RefX]->u.sd.value)*in->downsample_x.num/std::max<A_long>(1,in->downsample_x.den)));
        ry=v[RefY]->u.sd.value<0?top:int(std::round(double(v[RefY]->u.sd.value)*in->downsample_y.num/std::max<A_long>(1,in->downsample_y.den)));
        p.lines=float(v[Lines]->u.fs_d.value*.01);p.guard=float(v[Guard]->u.fs_d.value*.01);p.seam=float(v[Seam]->u.fs_d.value*.01);
    }
};
int scaled(int size,PF_RationalScale a){return int(std::ceil(double(size)*a.num/std::max<A_long>(1,a.den)));}
PF_Err prepare(PF_InData* in_data,PF_PreRenderExtra* e){
    auto f=std::make_unique<Frame>();PF_RenderRequest req=e->input->output_request;
    req.rect={-100000,-100000,100000,100000};req.channel_mask=PF_ChannelMask_ARGB;req.preserve_rgb_of_zero_alpha=TRUE;
    auto get=[&](int id,int ticket,int time,PF_CheckoutResult& result){
        return e->cb->checkout_layer(in_data->effect_ref,id,ticket,&req,time,in_data->time_step,in_data->time_scale,&result);};
    PF_CheckoutResult source{};PF_Err err=get(Input,0,in_data->current_time,source);if(err)return err;
    PF_ParamDef local[End]{};PF_ParamDef* p[End]{};
    for(int id=1;id<End;++id)if(id!=Guide&&id!=Score){
        err=PF_CHECKOUT_PARAM(in_data,id,in_data->current_time,in_data->time_step,in_data->time_scale,&local[id]);
        if(err)return err;
        PF_ParamDef copy=local[id];err=PF_CHECKIN_PARAM(in_data,&local[id]);if(err)return err;
        local[id]=copy;p[id]=&local[id];
    }
    f->controls(p,scaled(source.ref_width,in_data->downsample_x),scaled(source.ref_height,in_data->downsample_y),in_data);
    PF_LRect region={-f->left,-f->top,f->w+f->right,f->h+f->bottom};
    region.left=std::min(region.left,source.max_result_rect.left);region.top=std::min(region.top,source.max_result_rect.top);
    region.right=std::max(region.right,source.max_result_rect.right);region.bottom=std::max(region.bottom,source.max_result_rect.bottom);
    f->ref=f->p.mode==1||f->p.mode>=5;
    if(f->ref){PF_CheckoutResult ref{};err=get(Guide,1,in_data->current_time,ref);if(err)return err;
        f->ref=ref.result_rect.right>ref.result_rect.left&&ref.result_rect.bottom>ref.result_rect.top;}
    if(f->ref&&f->p.view!=1){PF_CheckoutResult sc{};err=get(Score,4,in_data->current_time,sc);if(err)return err;
        f->score=sc.result_rect.right>sc.result_rect.left&&sc.result_rect.bottom>sc.result_rect.top;}
    if(f->p.mode==1||f->p.mode==3)for(int i=0;i<2;++i){
        int time=in_data->current_time+(i?1:-1)*in_data->time_step;
        if(time<0||(in_data->total_time>0&&time>=in_data->total_time))continue;
        PF_CheckoutResult other{};err=get(Input,2+i,time,other);if(err)return err;
        f->neighbor[i]=other.result_rect.right>other.result_rect.left&&other.result_rect.bottom>other.result_rect.top;
    }
    auto want=e->input->output_request.rect;
    f->tile={std::max(region.left,want.left),std::max(region.top,want.top),std::min(region.right,want.right),std::min(region.bottom,want.bottom)};
    if(f->tile.right<=f->tile.left||f->tile.bottom<=f->tile.top)f->tile={};
    e->output->result_rect=f->tile;e->output->max_result_rect=region;
    e->output->delete_pre_render_data_func=[](void* data){delete static_cast<Frame*>(data);};
    e->output->pre_render_data=f.release();return PF_Err_NONE;
}
struct Borrow {
    PF_InData* in;PF_SmartRenderExtra* e;std::vector<int> ids;
    PF_Err get(int id,Surface& s){
        PF_EffectWorld* w=nullptr;auto err=e->cb->checkout_layer_pixels(in->effect_ref,id,&w);
        if(!err){ids.push_back(id);if(w&&w->data)s={w,e->input->bitdepth,w->origin_x,w->origin_y};}return err;
    }
    ~Borrow(){for(int id:ids)e->cb->checkin_layer_pixels(in->effect_ref,id);}
};
PF_Err smart(PF_InData* in,PF_SmartRenderExtra* e){
    auto f=static_cast<Frame*>(e->input->pre_render_data);if(!f)return PF_Err_INTERNAL_STRUCT_DAMAGED;
    Surface s,ref,score;std::array<Surface,2> n{};Borrow b{in,e,{}};
    PF_Err err=b.get(0,s);if(err)return err;
    if(f->ref&&(err=b.get(1,ref)))return err;
    if(f->score&&(err=b.get(4,score)))return err;
    for(int i=0;i<2;++i)if(f->neighbor[i]&&(err=b.get(2+i,n[i])))return err;
    PF_EffectWorld* dst=nullptr;err=e->cb->checkout_output(in->effect_ref,&dst);if(err||!dst||!dst->data)return err;
    int x=dst->width==f->tile.right-f->tile.left?f->tile.left:dst->origin_x;
    int y=dst->height==f->tile.bottom-f->tile.top?f->tile.top:dst->origin_y;
    return render(s,{dst,e->input->bitdepth,x,y},ref,n,f->rx,f->ry,f->w,f->h,f->p,in,score);
}
}
extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd,PF_InData* in_data,PF_OutData* out_data,PF_ParamDef* v[],PF_LayerDef* output,void* extra){
    ZTFX_LICENSE_GATE();
    try{
        switch(cmd){
        case PF_Cmd_ABOUT:PF_SPRINTF(out_data->return_msg,"ZT Infinite Frame v1.0");break;
        case PF_Cmd_GLOBAL_SETUP:
            out_data->my_version=PF_VERSION(1,0,0,PF_Stage_DEVELOP,BUILD_VERSION);
            out_data->out_flags=PF_OutFlag_DEEP_COLOR_AWARE|PF_OutFlag_I_EXPAND_BUFFER|PF_OutFlag_WIDE_TIME_INPUT;
            out_data->out_flags2=PF_OutFlag2_FLOAT_COLOR_AWARE|PF_OutFlag2_SUPPORTS_SMART_RENDER|PF_OutFlag2_SUPPORTS_THREADED_RENDERING;break;
        case PF_Cmd_PARAMS_SETUP:return setup(in_data,out_data);
        case PF_Cmd_SMART_PRE_RENDER:return prepare(in_data,static_cast<PF_PreRenderExtra*>(extra));
        case PF_Cmd_SMART_RENDER:return smart(in_data,static_cast<PF_SmartRenderExtra*>(extra));
        case PF_Cmd_FRAME_SETUP:case PF_Cmd_RENDER:{
            auto* src=&v[0]->u.ld;Frame f;
            int w=in_data->width>0?scaled(in_data->width,in_data->downsample_x):src->width;
            int h=in_data->height>0?scaled(in_data->height,in_data->downsample_y):src->height;
            f.controls(v,w,h,in_data);
            int sx=-in_data->pre_effect_source_origin_x,sy=-in_data->pre_effect_source_origin_y;
            int xmin=std::min(-f.left,sx),ymin=std::min(-f.top,sy);
            if(cmd==PF_Cmd_FRAME_SETUP){
                out_data->width=std::max(f.w+f.right,sx+src->width)-xmin;
                out_data->height=std::max(f.h+f.bottom,sy+src->height)-ymin;
                out_data->origin.h=A_short(std::min(32767,sx-xmin));out_data->origin.v=A_short(std::min(32767,sy-ymin));break;
            }
            int depth=PF_WORLD_IS_DEEP(output)?16:8;
            Surface dst{output,depth,sx-in_data->output_origin_x,sy-in_data->output_origin_y};
            return render({src,depth,sx,sy},dst,{&v[Guide]->u.ld,depth,0,0},{},f.rx,f.ry,w,h,f.p,in_data,{&v[Score]->u.ld,depth,0,0});
        }
        default:break;
        }
        return PF_Err_NONE;
    }catch(const std::bad_alloc&){return PF_Err_OUT_OF_MEMORY;}catch(...){return PF_Err_INTERNAL_STRUCT_DAMAGED;}
}
