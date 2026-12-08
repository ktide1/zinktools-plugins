// Runs an effect over a real frame sequence (packed ARGB8), answering its checkouts of other frames of its
// own input, and of one other layer ("layer:<param name>=file.argb,width,height").
// seq_host aex in.argb out.argb width height frames first count ["Name=value" ...]
// Renders comp frames first..first+count-1. Prints which source frames each render asked for.
#include "aehost.inc"
#include <chrono>
#include <fstream>
#include <filesystem>
#include <string>

static std::vector<std::vector<PF_Pixel>> g_frames;
static int g_w=0,g_h=0; static std::vector<int> g_asked;
static std::vector<PF_Pixel> g_other; static int g_ow=0,g_oh=0,g_otherIndex=-1;
static PF_Err checkout(PF_ProgPtr,PF_ParamIndex i,A_long when,A_long,A_u_long,PF_ParamDef* d){
    if(!d) return PF_Err_BAD_CALLBACK_PARAM;
    *d={}; d->param_type=PF_Param_LAYER;
    if(i!=0) {
        if(i==g_otherIndex && !g_other.empty()) {d->u.ld.data=g_other.data(); d->u.ld.width=g_ow; d->u.ld.height=g_oh; d->u.ld.rowbytes=g_ow*4;}
        return PF_Err_NONE;
    }
    const int index=int(when/100); g_asked.push_back(index);
    if(index<0 || index>=int(g_frames.size())) return PF_Err_NONE;          // empty layer outside the clip
    d->u.ld.data=g_frames[index].data(); d->u.ld.width=g_w; d->u.ld.height=g_h; d->u.ld.rowbytes=g_w*4;
    return PF_Err_NONE;
}
static PF_Err checkin(PF_ProgPtr,PF_ParamDef*){return PF_Err_NONE;}
int main(int argc,char** argv) {
    if(argc<9) {std::puts("aex in.argb out.argb width height frames first count [\"Name=value\" ...]");return 2;}
    g_w=std::stoi(argv[4]); g_h=std::stoi(argv[5]); const int frames=std::stoi(argv[6]),first=std::stoi(argv[7]),count=std::stoi(argv[8]);
    std::ifstream input(argv[2],std::ios::binary); std::ofstream result(argv[3],std::ios::binary);
    g_frames.resize(frames);
    for(auto& f:g_frames) {f.resize(size_t(g_w)*g_h); input.read(reinterpret_cast<char*>(f.data()),f.size()*4); if(!input) return 9;}
    std::filesystem::path bundle=std::filesystem::absolute(argv[1]);
    std::string bin=(bundle/"Contents"/"MacOS"/bundle.stem()).string();
    void* library=dlopen(bin.c_str(),RTLD_NOW|RTLD_LOCAL);
    if(!library) std::fprintf(stderr,"dlopen: %s\n",dlerror());
    auto entry=library?reinterpret_cast<EntryFn>(dlsym(library,"EntryPointFunc")):nullptr;
    if(!entry) return 3;
    PF_UtilCallbacks utils{};fillUtils(utils);
    PF_InData in{};PF_OutData out{};
    in.utils=&utils;in.inter.add_param=cbAddParam;in.inter.abort=cbAbort;in.inter.progress=cbProgress;in.effect_ref=(PF_ProgPtr)1;
    in.inter.checkout_param=checkout; in.inter.checkin_param=checkin;
    in.width=g_w;in.height=g_h;in.time_scale=2400;in.time_step=in.local_time_step=100;in.total_time=frames*100;
    in.downsample_x.num=in.downsample_y.num=in.downsample_x.den=in.downsample_y.den=1;
    if(entry(PF_Cmd_GLOBAL_SETUP,&in,&out,nullptr,nullptr,nullptr) || entry(PF_Cmd_PARAMS_SETUP,&in,&out,nullptr,nullptr,nullptr)) return 4;
    std::printf("version %d params %d\n",int(out.my_version),int(out.num_params));
    if(std::getenv("ZT_SEQ_SCHEMA")) {
        std::printf("flags %lu %lu\n",static_cast<unsigned long>(out.out_flags),static_cast<unsigned long>(out.out_flags2));
        for(const PF_ParamDef& def:g_declared) {
            std::printf("control\t%d\t%s\n",int(def.uu.id),def.PF_DEF_NAME);
            if(def.param_type==PF_Param_POPUP)
                std::printf("menu\t%d\t%d\t%s\n",int(def.uu.id),int(def.u.pd.dephault),def.u.pd.u.namesptr);
        }
    }
    std::vector<PF_ParamDef> params(1);
    params.insert(params.end(),g_declared.begin(),g_declared.end());
    applyParamDefaults(params,g_w,g_h);
    for(int i=9;i<argc;++i) {
        std::string pair=argv[i]; auto eq=pair.find('='); if(eq==std::string::npos) return 2;
        PF_ParamDef* def=nullptr; std::string name=pair.substr(0,eq);
        const bool layer=name.rfind("layer:",0)==0; if(layer) name=name.substr(6);
        for(size_t k=0;k<params.size();++k) if(name==params[k].PF_DEF_NAME) {def=&params[k]; if(layer) g_otherIndex=int(k);}
        if(layer && def) {
            char file[512]{}; if(std::sscanf(pair.c_str()+eq+1,"%511[^,],%d,%d",file,&g_ow,&g_oh)!=3) return 2;
            g_other.resize(size_t(g_ow)*g_oh); std::ifstream other(file,std::ios::binary); other.read(reinterpret_cast<char*>(g_other.data()),g_other.size()*4); if(!other) return 9;
            continue;
        }
        if(!def) {std::fprintf(stderr,"No control named %s\n",pair.substr(0,eq).c_str());return 2;}
        if(def->param_type==PF_Param_POINT) {float x=0,y=0; std::sscanf(pair.c_str()+eq+1,"%f,%f",&x,&y); def->u.td.x_value=PF_Fixed(x*65536); def->u.td.y_value=PF_Fixed(y*65536); continue;}
        if(def->param_type==PF_Param_COLOR) {int r=0,g=0,b=0; std::sscanf(pair.c_str()+eq+1,"%d,%d,%d",&r,&g,&b); def->u.cd.value.red=A_u_char(r); def->u.cd.value.green=A_u_char(g); def->u.cd.value.blue=A_u_char(b); def->u.cd.value.alpha=255; continue;}
        double v=std::stod(pair.substr(eq+1));
        if(def->param_type==PF_Param_CHECKBOX) def->u.bd.value=v!=0;
        else if(def->param_type==PF_Param_POPUP) def->u.pd.value=int(v);
        else def->u.fs_d.value=v;
    }
    std::vector<PF_ParamDef*> pp; for(auto& p:params) pp.push_back(&p);
    for(int f=first;f<first+count;++f) {
        in.current_time=f*100; g_asked.clear();
        PF_LayerDef layer{};
        if(f>=0 && f<frames) {layer.width=g_w;layer.height=g_h;layer.rowbytes=g_w*4;layer.data=g_frames[f].data();}
        params[0].u.ld=layer;
        std::vector<PF_Pixel> dst(size_t(g_w)*g_h);
        PF_LayerDef world{}; world.width=g_w;world.height=g_h;world.rowbytes=g_w*4;world.data=dst.data();
        auto start=std::chrono::steady_clock::now();
        auto err=entry(PF_Cmd_RENDER,&in,&out,pp.data(),&world,nullptr);
        if(err){std::fprintf(stderr,"Frame %d: %d %s\n",f,err,out.return_msg); return 6;}
        double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        result.write(reinterpret_cast<const char*>(dst.data()),dst.size()*4);
        std::printf("frame %d: %.0f ms asked",f,ms); for(int a:g_asked) std::printf(" %d",a); std::printf("\n");
    }
    std::puts("setdown"); std::fflush(stdout); entry(PF_Cmd_GLOBAL_SETDOWN,&in,&out,nullptr,nullptr,nullptr); std::puts("setdown done"); std::fflush(stdout);
    return 0;
}
