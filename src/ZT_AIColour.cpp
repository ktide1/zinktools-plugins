// ZT Colour - colours greyscale manga / anime art and line art with the Manga Light Colorizer network
// (sharky172, weights CC BY-NC-SA 4.0: personal, non-commercial use only; not part of the shipped ZIP).
// The network picks the colours; this effect keeps the drawing's own crisp lines and tones, evens the colour
// inside each drawn area, reshades as soft / cel / 3-tone, grades to a style and can match a reference layer.
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "zt_ai/plugin.h"
#include <fstream>
// Keep in step with Ver in gen_pipl.ps1 (524288 + BUILD_VERSION).
#define BUILD_VERSION 4

namespace {
using namespace ztai;
enum {Input, View, Quality, Detail, ShadeFrom, Even, Saturation,
      ShadeTopic, Shading, ShadowDepth, ShadowSoft, ShadowColor, ShadeEnd,
      StyleTopic, Style, StyleAmount, StyleEnd,
      RefTopic, RefLayer, RefAmount, RefEnd, AlphaMode,
      MineTopic, Mine, MineMix, MineEnd,
      PointTopic, PointReach, PointStrength, PointFirst, PointEnd=PointFirst+3*6, LookFull, Count};
enum {MineReplace=1, MineKeep, MineBlend};
constexpr int pointCount=6;
enum {Coloured=1, RawNetwork, Original};
enum {FromAuto=1, FromSource, FromNetwork};
enum {ShadeAsIs=1, ShadeSoft, ShadeCel, ShadeThree, ShadeFlat};

struct Grade {const char* name; float sat,contrast,warm; float shadow[3],light[3]; float shadowAmount,lightAmount,lift,glow;};
// Looks modelled on how each show is graded: saturation, contrast, warmth, the colour its shadows and
// highlights lean to, black level and bloom. Approximations by eye, not anyone's official colour script.
const Grade grades[]={
    {"None",1,1,0,{128,128,128},{255,255,255},0,0,0,0},
    {"Jujutsu Kaisen",.82f,1.22f,-.04f,{20,45,70},{225,235,240},.4f,.15f,-.02f,.05f},
    {"Demon Slayer",1.25f,1.22f,.02f,{15,25,70},{255,235,200},.38f,.15f,-.02f,.3f},
    {"Chainsaw Man",.68f,1.06f,.03f,{60,70,55},{240,230,205},.35f,.25f,.04f,.05f},
    {"Attack on Titan",.62f,1.2f,.04f,{55,45,30},{235,225,200},.4f,.2f,-.01f,0},
    {"My Hero Academia",1.3f,1.1f,.01f,{50,60,140},{255,250,235},.18f,.06f,.01f,0},
    {"One Piece",1.45f,1.15f,.04f,{60,30,120},{255,240,200},.22f,.1f,0,.05f},
    {"Naruto Shippuden",1.05f,1.02f,.08f,{90,65,80},{255,225,180},.25f,.25f,.03f,0},
    {"Dragon Ball Z",1.25f,1.12f,.06f,{70,40,120},{255,235,170},.3f,.22f,.02f,0},
    {"Sailor Moon",.92f,.93f,.02f,{170,110,190},{255,225,240},.3f,.3f,.07f,.1f},
    {"Cowboy Bebop",.72f,1.08f,.05f,{25,70,80},{250,225,165},.38f,.3f,.02f,0},
    {"Evangelion",1.0f,1.14f,-.01f,{70,35,130},{255,200,150},.35f,.2f,0,0},
    {"Akira",1.2f,1.22f,.03f,{10,60,80},{255,170,150},.4f,.2f,-.02f,.05f},
    {"Studio Ghibli",.95f,.95f,.05f,{60,110,90},{255,245,215},.25f,.2f,.04f,.05f},
    {"Your Name",1.3f,1.05f,-.02f,{50,60,170},{255,215,225},.3f,.3f,.03f,.45f},
    {"Violet Evergarden",.88f,.95f,.05f,{110,90,120},{255,235,205},.25f,.3f,.05f,.35f},
    {"Spy x Family",1.05f,.97f,.02f,{130,120,190},{255,245,230},.18f,.15f,.05f,.05f},
    {"Cyberpunk Edgerunners",1.5f,1.22f,-.04f,{90,0,150},{0,255,220},.42f,.2f,-.01f,.25f},
    {"Bleach TYBW",.9f,1.32f,-.05f,{5,15,45},{235,240,255},.45f,.12f,-.04f,.1f},
    {"Hunter x Hunter",1.25f,1.05f,.01f,{40,90,90},{250,255,225},.2f,.12f,.02f,0},
    {"JoJo's Bizarre Adventure",1.35f,1.25f,0,{95,20,150},{255,225,60},.42f,.28f,-.01f,0},
    {"Mob Psycho 100",1.4f,1.05f,0,{120,40,170},{255,250,215},.2f,.1f,.03f,0},
    {"Frieren",.75f,.93f,-.01f,{90,120,130},{245,245,225},.25f,.22f,.06f,.12f},
    {"Solo Leveling",.85f,1.25f,-.08f,{35,15,110},{150,190,255},.48f,.2f,-.03f,.3f},
    {"Dandadan",1.5f,1.15f,0,{150,0,130},{190,255,70},.35f,.18f,0,.05f},
    {"Vinland Saga",.65f,1.08f,.03f,{50,60,60},{235,220,190},.35f,.2f,.01f,0},
    {"Kill la Kill",1.4f,1.25f,.05f,{120,10,30},{255,235,190},.3f,.15f,0,0},
    {"Made in Abyss",1.0f,.98f,.04f,{40,80,100},{255,225,170},.32f,.3f,.03f,.2f},
    {"Oshi no Ko",1.3f,1.02f,-.01f,{140,50,170},{255,215,245},.3f,.25f,.03f,.3f},
    {"Monogatari",1.1f,1.2f,.02f,{130,20,40},{255,245,225},.3f,.1f,.02f,0},
    {"Black & White Manga Tint",0,1.1f,0,{30,40,90},{240,235,220},.6f,.5f,0,0},
};
// What else each look sets when "Look Sets Shading + Lines" is on: how the show shades (soft, 2-tone, 3-tone),
// how deep and hard its shadows are, their tint, and the colour its line work leans to. Same order as grades.
struct Manner {int shading; float depth,soft; float tint[3],ink[3]; float inkAmount;};
const Manner manners[]={
    {0,0,0,{0,0,0},{0,0,0},0.f},
    {3,55,5,{40,55,90},{10,12,18},0.3f},
    {4,50,5,{30,40,100},{15,10,25},0.6f},
    {2,40,30,{70,75,70},{40,35,35},0.5f},
    {3,55,8,{60,50,45},{15,12,10},0.7f},
    {3,35,5,{80,80,160},{20,20,30},0.3f},
    {3,35,5,{90,60,140},{20,10,10},0.4f},
    {3,35,8,{110,80,90},{30,20,15},0.4f},
    {3,45,3,{90,50,130},{25,15,10},0.5f},
    {3,25,10,{180,120,190},{110,50,90},0.6f},
    {3,45,6,{40,70,85},{30,25,20},0.5f},
    {3,45,4,{80,50,130},{20,15,30},0.4f},
    {3,50,4,{30,60,90},{40,15,15},0.5f},
    {3,25,12,{80,110,110},{90,60,40},0.7f},
    {2,35,35,{70,80,170},{70,50,70},0.5f},
    {2,30,40,{120,100,130},{110,70,55},0.7f},
    {3,25,8,{140,130,190},{80,55,60},0.5f},
    {4,55,3,{110,20,160},{30,0,60},0.6f},
    {4,60,3,{15,25,60},{0,0,0},0.f},
    {3,35,6,{60,100,100},{25,25,20},0.3f},
    {4,60,3,{100,30,150},{30,0,50},0.5f},
    {3,25,3,{130,60,170},{40,20,60},0.4f},
    {2,25,30,{100,125,135},{80,70,75},0.6f},
    {4,60,6,{45,25,120},{15,10,40},0.5f},
    {3,45,4,{150,20,130},{40,0,40},0.5f},
    {2,40,25,{60,65,65},{35,30,25},0.5f},
    {3,50,2,{130,20,40},{60,0,10},0.6f},
    {2,30,35,{50,85,100},{90,55,35},0.7f},
    {2,30,30,{150,70,170},{100,40,90},0.6f},
    {3,40,2,{140,30,50},{30,10,15},0.4f},
    {0,0,0,{0,0,0},{0,0,0},0.f},
};
static_assert(sizeof(manners)/sizeof(manners[0])==sizeof(grades)/sizeof(grades[0]),"one manner per look");
constexpr int gradeCount=int(sizeof(grades)/sizeof(grades[0]));

PF_Err setup(PF_InData* in_data,PF_OutData* out_data) {
    Panel p(in_data);
    p.menu("View",3,"Coloured|Raw Network Colour|Original",1,View);
    p.menu("Quality",2,"Best (uses guide network)|Fast",1,Quality);
    p.menu("Colour Detail",3,"512|768|1024",2,Detail);
    p.menu("Shading From",3,"Auto|The Drawing's Own Tones|The Network (for line art)",1,ShadeFrom);
    p.slider("Even Out Colour",0,100,60,Even,PF_Precision_INTEGER);
    p.slider("Saturation",0,200,100,Saturation,PF_Precision_INTEGER);
    p.topic("Shading",ShadeTopic,true);
    p.menu("Shading Style",5,"As Drawn|Soft|Regular Cel (2 tones)|3-Tone Cel|Flat Colour",1,Shading);
    p.slider("Shadow Depth",0,100,35,ShadowDepth,PF_Precision_INTEGER);
    p.slider("Shadow Edge Softness",0,100,15,ShadowSoft,PF_Precision_INTEGER);
    p.color("Shadow Tint",90,80,150,ShadowColor);
    p.end(ShadeEnd);
    p.topic("Anime Style",StyleTopic,true);
    static std::string names;
    if(names.empty()) for(int i=0;i<gradeCount;++i) {if(i) names+='|'; names+=grades[i].name;}
    p.menu("Style",gradeCount,names.c_str(),1,Style);
    p.slider("Style Amount",0,100,100,StyleAmount,PF_Precision_INTEGER);
    p.end(StyleEnd);
    p.topic("Colour Reference",RefTopic,true);
    p.begin(PF_Param_LAYER,"Reference Layer",RefLayer); p.def.u.ld.dephault=PF_LayerDefault_NONE; p.add();
    p.slider("Match Reference",0,100,80,RefAmount,PF_Precision_INTEGER);
    p.end(RefEnd);
    p.menu("Alpha",2,"Keep Layer Alpha|Fill (opaque)",1,AlphaMode);
    p.topic("Already-Coloured Art",MineTopic,true);
    p.menu("My Colours",3,"Replace (Recolour)|Keep (Add Shading + Style)|Mix Both",1,Mine);
    p.slider("Mix: My Colours %",0,100,50,MineMix,PF_Precision_INTEGER);
    p.end(MineEnd);
    p.topic("Colour Points",PointTopic,true);
    p.slider("Point Reach",0,100,65,PointReach,PF_Precision_INTEGER);
    p.slider("Point Strength",0,100,100,PointStrength,PF_Precision_INTEGER);
    static const int presets[pointCount][5]={{35,35,230,60,60},{65,35,60,120,230},{35,65,250,200,60},{65,65,70,190,90},{50,25,240,130,190},{50,75,150,90,220}};
    static char labels[pointCount][3][32];
    for(int i=0;i<pointCount;++i) {
        std::snprintf(labels[i][0],32,"Point %d On",i+1); std::snprintf(labels[i][1],32,"Point %d Position",i+1); std::snprintf(labels[i][2],32,"Point %d Colour",i+1);
        p.box(labels[i][0],false,PointFirst+i*3);
        p.begin(PF_Param_POINT,labels[i][1],PointFirst+i*3+1);
        p.def.u.td.x_value=p.def.u.td.x_dephault=PF_Fixed(presets[i][0])<<16; p.def.u.td.y_value=p.def.u.td.y_dephault=PF_Fixed(presets[i][1])<<16;
        p.def.u.td.restrict_bounds=0; p.add();
        p.color(labels[i][2],presets[i][2],presets[i][3],presets[i][4],PointFirst+i*3+2);
    }
    p.end(PointEnd);
    p.box("Look Sets Shading + Lines",true,LookFull);
    out_data->num_params=Count;
    return p.err;
}

// ---- the networks ----
struct Net {
    std::unique_ptr<Ort::Session> session; std::vector<std::string> in,out;
    void load(const std::filesystem::path& file) {
        session=std::make_unique<Ort::Session>(runtime().open(file.c_str()));
        Ort::AllocatorWithDefaultOptions allocator;
        for(size_t i=0;i<session->GetInputCount();++i) in.push_back(session->GetInputNameAllocated(i,allocator).get());
        for(size_t i=0;i<session->GetOutputCount();++i) out.push_back(session->GetOutputNameAllocated(i,allocator).get());
    }
};
Net generator, guide;
bool guideMissing=false;

// The colour models are large and may sit on another drive: ZTAIAssets first, else the folder named on the
// first line of ZTAIAssets\zt_colour_models.txt.
std::filesystem::path modelFile(const wchar_t* name) {
    const auto local=assets()/name;
    if(std::filesystem::exists(local)) return local;
    std::ifstream note(assets()/L"zt_colour_models.txt"); std::string line;
    if(note && std::getline(note,line)) {
        while(!line.empty() && (line.back()=='\r' || line.back()==' ')) line.pop_back();
        const auto other=std::filesystem::path(line)/name;
        if(std::filesystem::exists(other)) return other;
    }
    return {};
}

struct Colour {int w=0,h=0; std::vector<float> c[3];};      // network picture, 0..255
Cache<Colour> cache(6);

std::vector<float> resize(const std::vector<float>& src,int w,int h,int W,int H) {
    std::vector<float> out(size_t(W)*H);
    const double sx=double(w)/W, sy=double(h)/H;
    concurrency::parallel_for(0,H,[&](int y) {
        for(int x=0;x<W;++x) {
            if(sx<=1 && sy<=1) {out[size_t(y)*W+x]=sample(src.data(),w,h,float((x+.5)*sx),float((y+.5)*sy)); continue;}
            const int xa=int(x*sx), xb=std::min(w,std::max(xa+1,int((x+1)*sx))), ya=int(y*sy), yb=std::min(h,std::max(ya+1,int((y+1)*sy)));
            double sum=0; for(int yy=ya;yy<yb;++yy) for(int xx=xa;xx<xb;++xx) sum+=src[size_t(yy)*w+xx];
            out[size_t(y)*W+x]=float(sum/std::max(1,(xb-xa)*(yb-ya)));
        }
    });
    return out;
}

void workSize(int w,int h,int side,int& W,int& H) {
    const double scale=double(side)/std::max(w,h);
    W=std::max(64,int(std::lround(w*scale/32))*32); H=std::max(64,int(std::lround(h*scale/32))*32);
}

// How strongly each spot belongs to the drawn area a colour point sits in: distance from the point counted
// along the picture, where crossing a drawn line or a change of colour is expensive. 1 at the point, 0 outside.
std::vector<float> areaOf(int px,int py,const std::vector<float>& lead,const std::vector<float>& u,const std::vector<float>& v,int W,int H,float budget) {
    const size_t count=size_t(W)*H; std::vector<float> far(count,1e9f);
    px=std::clamp(px,0,W-1); py=std::clamp(py,0,H-1);
    // The seed's own colour and tone: the middle of a small patch, so a point dropped on a line still works.
    float su=0,sv=0,sl=0; int n=0;
    for(int y=std::max(0,py-2);y<=std::min(H-1,py+2);++y) for(int x=std::max(0,px-2);x<=std::min(W-1,px+2);++x) {const size_t j=size_t(y)*W+x; su+=u[j]; sv+=v[j]; sl=std::max(sl,lead[j]); ++n;}
    su/=n; sv/=n;
    std::vector<float> cost(count);
    for(size_t i=0;i<count;++i) cost[i]=.25f+.2f*(std::fabs(u[i]-su)+std::fabs(v[i]-sv))+.9f*std::max(0.f,sl*.55f-lead[i]);
    far[size_t(py)*W+px]=0;
    auto relax=[&](size_t i,size_t j,float step) {const float d=far[j]+(cost[i]+.5f*std::fabs(lead[i]-lead[j]))*step; if(d<far[i]) far[i]=d;};
    for(int pass=0;pass<3;++pass) {
        for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
            const size_t i=size_t(y)*W+x;
            if(x) relax(i,i-1,1); if(y) {relax(i,i-W,1); if(x) relax(i,i-W-1,1.41f); if(x<W-1) relax(i,i-W+1,1.41f);}
        }
        for(int y=H-1;y>=0;--y) for(int x=W-1;x>=0;--x) {
            const size_t i=size_t(y)*W+x;
            if(x<W-1) relax(i,i+1,1); if(y<H-1) {relax(i,i+W,1); if(x<W-1) relax(i,i+W+1,1.41f); if(x) relax(i,i+W-1,1.41f);}
        }
    }
    for(size_t i=0;i<count;++i) far[i]=1-smooth(budget*.8f,budget,far[i]);
    return far;
}

std::shared_ptr<Colour> paintWith(const std::vector<float>& grey,int w,int h,uint64_t key,int side,bool best) {
    key^=uint64_t(side)*977+(best?7919:0);
    if(auto hit=cache.find(key)) return hit;
    if(!generator.session) {
        const auto file=modelFile(L"v6_generator.onnx");
        if(file.empty()) throw std::runtime_error("ZT Colour needs v6_generator.onnx in ZTAIAssets (see ZT_AI_GUIDE.md).");
        generator.load(file);
        if(generator.in.size()!=4) throw std::runtime_error("Unexpected colour model.");
    }
    if(best && !guide.session && !guideMissing) {
        const auto file=modelFile(L"v6_sam_encoder.onnx");
        if(file.empty()) guideMissing=true; else guide.load(file);
    }
    int W,H; workSize(w,h,side,W,H);
    std::vector<float> small=resize(grey,w,h,W,H);
    for(float& v:small) v=v/127.5f-1;
    auto memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    std::vector<float> level0,level1,tags(1024,0.f);
    int64_t dims0[4]={1,256,H/16,W/16}, dims1[4]={1,256,H/32,W/32};
    if(best && guide.session) {
        std::vector<float> big=resize(grey,w,h,1024,1024), rgb(size_t(3)*1024*1024);
        for(int c=0;c<3;++c) for(size_t i=0;i<big.size();++i) rgb[size_t(c)*big.size()+i]=big[i]/255.f;
        const int64_t dims[4]={1,3,1024,1024};
        auto tensor=Ort::Value::CreateTensor<float>(memory,rgb.data(),rgb.size(),dims,4);
        const char* inName=guide.in[0].c_str(); const char* outNames[2]={guide.out[0].c_str(),guide.out[1].c_str()};
        auto result=guide.session->Run(Ort::RunOptions{nullptr},&inName,&tensor,1,outNames,2);
        for(int k=0;k<2;++k) {
            auto shape=result[k].GetTensorTypeAndShapeInfo().GetShape();
            auto& level=k?level1:level0; int64_t* dims_=k?dims1:dims0;
            for(int d=0;d<4;++d) dims_[d]=shape[d];
            const float* data=result[k].GetTensorData<float>();
            level.assign(data,data+size_t(shape[1]*shape[2]*shape[3]));
        }
    } else {
        level0.assign(size_t(256)*(H/16)*(W/16),0.f); level1.assign(size_t(256)*(H/32)*(W/32),0.f);
    }
    const int64_t greyDims[4]={1,1,H,W}, tagDims[2]={1,1024};
    Ort::Value inputs[4]={
        Ort::Value::CreateTensor<float>(memory,small.data(),small.size(),greyDims,4),
        Ort::Value::CreateTensor<float>(memory,level0.data(),level0.size(),dims0,4),
        Ort::Value::CreateTensor<float>(memory,level1.data(),level1.size(),dims1,4),
        Ort::Value::CreateTensor<float>(memory,tags.data(),tags.size(),tagDims,2)};
    const char* inNames[4]={generator.in[0].c_str(),generator.in[1].c_str(),generator.in[2].c_str(),generator.in[3].c_str()};
    const char* outName=generator.out[0].c_str();
    auto result=generator.session->Run(Ort::RunOptions{nullptr},inNames,inputs,4,&outName,1);
    auto shape=result[0].GetTensorTypeAndShapeInfo().GetShape();
    if(shape.size()!=4 || shape[1]!=3) throw std::runtime_error("Unexpected colour model output.");
    Colour colour; colour.h=int(shape[2]); colour.w=int(shape[3]);
    const float* data=result[0].GetTensorData<float>(); const size_t count=size_t(colour.w)*colour.h;
    for(int c=0;c<3;++c) {
        colour.c[c].resize(count);
        for(size_t i=0;i<count;++i) colour.c[c][i]=std::clamp((data[size_t(c)*count+i]+1)*127.5f,0.f,255.f);
    }
    return cache.put(key,std::move(colour));
}

// Edge-avoiding smoothing of `planes`, steered by `lead` (the drawing): values spread inside a drawn area
// and stop at its lines and tone steps.
void evenOut(std::vector<float>* planes,int planeCount,const std::vector<float>& lead,int w,int h,int levels,float sigma) {
    static const float kernel[5]={1/16.f,4/16.f,6/16.f,4/16.f,1/16.f};
    std::vector<std::vector<float>> out(planeCount,std::vector<float>(size_t(w)*h));
    for(int level=0;level<levels;++level) {
        const int step=1<<level; const float fall=1/(2*sigma*sigma);
        concurrency::parallel_for(0,h,[&](int y) {
            float sum[4];
            for(int x=0;x<w;++x) {
                const size_t i=size_t(y)*w+x; const float here=lead[i];
                float weightSum=0; for(int c=0;c<planeCount;++c) sum[c]=0;
                for(int ky=-2;ky<=2;++ky) {
                    const int yy=std::clamp(y+ky*step,0,h-1);
                    for(int kx=-2;kx<=2;++kx) {
                        const int xx=std::clamp(x+kx*step,0,w-1); const size_t j=size_t(yy)*w+xx;
                        const float d=lead[j]-here, weight=kernel[ky+2]*kernel[kx+2]*std::exp(-d*d*fall);
                        for(int c=0;c<planeCount;++c) sum[c]+=planes[c][j]*weight;
                        weightSum+=weight;
                    }
                }
                for(int c=0;c<planeCount;++c) out[c][i]=sum[c]/weightSum;
            }
        });
        for(int c=0;c<planeCount;++c) planes[c].swap(out[c]);
    }
}

// Average chroma of a picture per brightness band, for matching one picture's palette to another's.
struct Palette {float u[8]={},v[8]={},n[8]={}; float spread=0;};
void addTo(Palette& p,float y,float u,float v,float weight) {
    const float at=std::clamp(y/255.f*8-.5f,0.f,6.999f); const int a=int(at); const float t=at-a;
    p.u[a]+=u*weight*(1-t); p.v[a]+=v*weight*(1-t); p.n[a]+=weight*(1-t);
    p.u[a+1]+=u*weight*t; p.v[a+1]+=v*weight*t; p.n[a+1]+=weight*t;
    p.spread+=std::sqrt(u*u+v*v)*weight;
}
void finish(Palette& p) {
    float total=0,u=0,v=0; for(int i=0;i<8;++i) {total+=p.n[i]; u+=p.u[i]; v+=p.v[i];}
    if(total<1) {p=Palette(); return;}
    p.spread/=total; u/=total; v/=total;
    // A band with next to nothing in it borrows the picture's overall colour.
    for(int i=0;i<8;++i) {const float k=p.n[i]/(p.n[i]+total*.01f), n=std::max(p.n[i],1e-3f); p.u[i]=u+(p.u[i]/n-u)*k; p.v[i]=v+(p.v[i]/n-v)*k; p.n[i]=1;}
}
void look(const Palette& p,float y,float& u,float& v) {
    const float at=std::clamp(y/255.f*8-.5f,0.f,6.999f); const int a=int(at); const float t=at-a;
    u=p.u[a]+(p.u[a+1]-p.u[a])*t; v=p.v[a]+(p.v[a+1]-p.v[a])*t;
}
bool referencePalette(PF_InData* in,Palette& palette) {
    palette=Palette();
    auto take=[&](const PF_Pixel* row,int w) {
        for(int x=0;x<w;x+=2) {
            const float a=row[x].alpha/255.f; if(a<.5f) continue;
            const float y=.299f*row[x].red+.587f*row[x].green+.114f*row[x].blue;
            addTo(palette,y,row[x].blue-y,row[x].red-y,a);
        }
    };
    wchar_t test[600];
    if(GetEnvironmentVariableW(L"ZT_COLOUR_TESTREF",test,600)) {       // offline test host: "file.argb,w,h"
        int w=0,h=0; wchar_t file[520];
        if(swscanf_s(test,L"%519[^,],%d,%d",file,520,&w,&h)!=3) return false;
        std::ifstream raw(file,std::ios::binary); std::vector<PF_Pixel> pixels(size_t(w)*h);
        if(!raw.read(reinterpret_cast<char*>(pixels.data()),std::streamsize(pixels.size()*4))) return false;
        for(int y=0;y<h;y+=2) take(pixels.data()+size_t(y)*w,w);
        finish(palette); return true;
    }
    if(!in->inter.checkout_param) return false;
    PF_ParamDef ref; AEFX_CLR_STRUCT(ref);
    if(PF_CHECKOUT_PARAM(in,RefLayer,in->current_time,in->time_step,in->time_scale,&ref)!=PF_Err_NONE) return false;
    const bool have=ref.u.ld.data!=nullptr && ref.u.ld.width>0 && ref.u.ld.height>0;
    if(have) {
        Img image; image.init(&ref.u.ld);
        for(int y=0;y<image.h;y+=2) take(image.row(y),image.w);
        finish(palette);
    }
    PF_CHECKIN_PARAM(in,&ref);
    return have;
}

void render(PF_InData* in,PF_ParamDef* params[],const Img& src,const Img& dst) {
    const int w=std::min(src.w,dst.w), h=std::min(src.h,dst.h); const size_t count=size_t(w)*h;
    const int view=choice(params,View);
    if(w<16 || h<16 || view==Original) {copy(src,dst); return;}

    // The drawing as greyscale on white paper (a transparent line-art layer reads as lines on white).
    std::vector<float> grey(count); std::atomic<size_t> mid{0};
    concurrency::parallel_for(0,h,[&](int y) {
        const PF_Pixel* s=src.row(y); size_t local=0;
        for(int x=0;x<w;++x) {
            const float a=s[x].alpha/255.f, light=.299f*s[x].red+.587f*s[x].green+.114f*s[x].blue;
            const float g=light*a+255*(1-a); grey[size_t(y)*w+x]=g; local+=g>45 && g<215;
        }
        mid+=local;
    });
    static const int sides[]={512,768,1024};
    const int side=sides[std::clamp(choice(params,Detail),1,3)-1];
    Img frame=src; frame.w=w; frame.h=h;
    int W,H; workSize(w,h,side,W,H);

    // The picture's own colours, for art that is already coloured: keep them, or mix them with the network's.
    const int mineMode=choice(params,Mine);
    // Without the colouring model (it is not part of the public download) the effect still shades, styles and
    // paints colour points: it simply keeps the picture's own colours.
    const bool noNetwork=modelFile(L"v6_generator.onnx").empty();
    float keep=noNetwork||mineMode==MineKeep?1.f:mineMode==MineBlend?number(params,MineMix)*.01f:0.f;
    std::vector<float> own[2];
    if(keep>0 && (view!=RawNetwork || noNetwork)) {
        Planes rgb=toPlanes(frame,W,H); const size_t n=size_t(W)*H; own[0].resize(n); own[1].resize(n); double colourful=0;
        for(size_t i=0;i<n;++i) {
            const float r=rgb.plane(0)[i]*255, g=rgb.plane(1)[i]*255, b=rgb.plane(2)[i]*255, y=.299f*r+.587f*g+.114f*b;
            own[0][i]=b-y; own[1][i]=r-y; colourful+=std::fabs(b-y)+std::fabs(r-y);
        }
        if(colourful/double(n)<3 && !noNetwork) keep=0;                 // black and white art has no colours to keep
    } else keep=0;

    // Work at the network's size for everything soft (colour, shading layout); lines come from the full-size drawing.
    const size_t small=size_t(W)*H;
    std::vector<float> lead=resize(grey,w,h,W,H);
    std::vector<float> planes[3];                         // U (blue - light), V (red - light), light the colour belongs to
    for(auto& p:planes) p.resize(small);
    if(keep<1) {
        auto net=paintWith(grey,w,h,fingerprint(frame,0x434F4Cu),side,choice(params,Quality)==1);
        if(net->w!=W || net->h!=H) throw std::runtime_error("Unexpected colour model output size.");
        for(size_t i=0;i<small;++i) {
            const float y=.299f*net->c[0][i]+.587f*net->c[1][i]+.114f*net->c[2][i];
            planes[0][i]=net->c[2][i]-y; planes[1][i]=net->c[0][i]-y; planes[2][i]=y;
        }
    }
    int shadeFrom=choice(params,ShadeFrom);
    if(shadeFrom==FromAuto) shadeFrom=double(mid)<.12*double(count)?FromNetwork:FromSource;   // hardly any grey = line art
    if(keep>=1) shadeFrom=FromSource;
    const float even=number(params,Even)*.01f;
    if(even>0 && keep<1) evenOut(planes,2,lead,W,H,2+int(even*3.01f),6+26*(1-even));
    if(keep>0) for(size_t i=0;i<small;++i) {
        planes[0][i]+=(own[0][i]-planes[0][i])*keep; planes[1][i]+=(own[1][i]-planes[1][i])*keep;
        planes[2][i]+=(std::max(lead[i],8.f)-planes[2][i])*keep;
    }

    // Colour points: each floods the drawn area it sits in with its colour (and pulls the area's brightness
    // toward that colour's, so a dark colour on a pale area still reads as that colour).
    std::vector<float> gain;
    const float reach=number(params,PointReach)*.01f, pointStrength=number(params,PointStrength)*.01f;
    const float down=float(in->downsample_x.num)/float(std::max<A_long>(1,in->downsample_x.den));
    for(int k=0;k<pointCount && pointStrength>0;++k) {
        if(!ticked(params,PointFirst+k*3)) continue;
        const auto& at=params[PointFirst+k*3+1]->u.td; const PF_Pixel c=params[PointFirst+k*3+2]->u.cd.value;
        const float fx=float(at.x_value)/65536.f*down, fy=float(at.y_value)/65536.f*down;
        if(fx<0 || fy<0 || fx>=w || fy>=h) continue;
        const std::vector<float> area=areaOf(int(fx*W/w),int(fy*H/h),lead,planes[0],planes[1],W,H,(.04f+.9f*reach*reach)*std::max(W,H)*.75f);
        const float cl=std::max(24.f,.299f*c.red+.587f*c.green+.114f*c.blue), cu=c.blue-cl, cv=c.red-cl;
        double lightSum=0,weight=0; for(size_t i=0;i<small;++i) if(area[i]>.5f) {lightSum+=planes[2][i]; weight+=1;}
        const float want=weight>0?std::clamp(cl/std::max(float(lightSum/weight),8.f),.45f,1.8f):1.f;
        if(gain.empty()) gain.assign(small,1.f);
        for(size_t i=0;i<small;++i) {
            const float m=area[i]*pointStrength; if(m<=0) continue;
            const float scale=planes[2][i]/cl;
            planes[0][i]+=(cu*scale-planes[0][i])*m; planes[1][i]+=(cv*scale-planes[1][i])*m;
            gain[i]+=(want-gain[i])*m;
        }
    }

    // Shading layout. `plain` is the brightness as shaded with the thin drawn lines lifted out; `lit` is what
    // each spot would be out of shadow: the usual brightness of its own colour area round about (not the
    // brightest, or every hair shine would turn the hair beside it into "shadow").
    std::vector<float> tone=shadeFrom==FromNetwork?planes[2]:lead;
    const int styleIndex=std::clamp(choice(params,Style),1,gradeCount)-1;
    const Manner& manner=manners[styleIndex];
    const bool mannered=ticked(params,LookFull) && manner.shading>0 && number(params,StyleAmount)>0;
    const int shading=mannered?manner.shading:choice(params,Shading);
    const bool inked=mannered && manner.inkAmount>0;
    std::vector<float> lit,plain,band,core,closed,drawn;
    auto closing=[](std::vector<float> map,int mw,int mh,int radius) {spread(map,mw,mh,radius); spread(map,mw,mh,-radius); return map;};
    if(shading!=ShadeAsIs) {
        // Lift the drawn lines out: a line is dark with lighter paint on both sides, so growing the light
        // then shrinking it back closes lines up and leaves the edges of shadows exactly where they were.
        tone=closing(tone,W,H,shadeFrom==FromNetwork?3:2);
        plain=tone;
        if(shadeFrom!=FromNetwork) closed=closing(grey,w,h,std::max(2,w/350));
        {std::vector<float> guideTone=tone; evenOut(&tone,1,guideTone,W,H,3,shadeFrom==FromNetwork?22.f:12.f);}
        // On a coarse grid: of the neighbours that share this spot's colour and are not a different, far
        // darker or brighter thing, take the brightness four fifths of the way up.
        const int gw=std::max(16,W/4), gh=std::max(16,H/4), reach=std::max(4,gw/10);
        const std::vector<float> tg=resize(tone,W,H,gw,gh), ug=resize(planes[0],W,H,gw,gh), vg=resize(planes[1],W,H,gw,gh);
        std::vector<float> lg(size_t(gw)*gh);
        concurrency::parallel_for(0,gh,[&](int y) {
            std::vector<float> bag;
            for(int x=0;x<gw;++x) {
                const size_t i=size_t(y)*gw+x; const float t=std::max(tg[i],4.f); bag.clear();
                for(int yy=std::max(0,y-reach);yy<=std::min(gh-1,y+reach);++yy) for(int xx=std::max(0,x-reach);xx<=std::min(gw-1,x+reach);++xx) {
                    const size_t j=size_t(yy)*gw+xx;
                    if(std::fabs(ug[j]-ug[i])+std::fabs(vg[j]-vg[i])<30 && tg[j]>t*.55f && tg[j]<t*1.8f) bag.push_back(tg[j]);
                }
                const size_t at=std::min(bag.size()-1,size_t(bag.size()*.8f));
                std::nth_element(bag.begin(),bag.begin()+at,bag.end());
                lg[i]=bag[at];
            }
        });
        lit=resize(lg,gw,gh,W,H);
        evenOut(&lit,1,tone,W,H,2,18);
        band.resize(small);
        for(size_t i=0;i<small;++i) band[i]=tone[i]/std::max(lit[i],8.f);
        if(shadeFrom==FromNetwork || shading==ShadeSoft) blur(band,W,H,std::max(1,W/(shading==ShadeSoft?70:200)),2);
        // 3-tone: the heart of a large shadow goes one step darker.
        core.resize(small);
        for(size_t i=0;i<small;++i) core[i]=1-smooth(.84f,.94f,band[i]);
        blur(core,W,H,std::max(2,W/45),2);
        // Hard tone bands only belong on drawn art. A soft painted gradient (sky, glow, blurred backdrop) has
        // no edges for them to follow and breaks into blobs, so it keeps its own shading.
        if(shading==ShadeCel || shading==ShadeThree) {
            drawn.assign(small,0.f);
            for(int y=1;y<H-1;++y) for(int x=1;x<W-1;++x) {
                const size_t i=size_t(y)*W+x;
                drawn[i]=std::fabs(lead[i+1]-lead[i-1])+std::fabs(lead[i+W]-lead[i-W])>26?1.f:0.f;
            }
            blur(drawn,W,H,std::max(2,W/64),2);
            for(float& value:drawn) value=smooth(.05f,.16f,value);
        }
    }

    if(inked && closed.empty() && shadeFrom!=FromNetwork) closed=closing(grey,w,h,std::max(2,w/350));
    Palette reference, mine; const float refAmount=number(params,RefAmount)*.01f;
    const bool matching=refAmount>0 && referencePalette(in,reference);
    if(matching) {
        for(size_t i=0;i<small;i+=3) addTo(mine,tone[i],planes[0][i],planes[1][i],1);
        finish(mine);
    }
    const float spreadGain=matching?std::clamp(reference.spread/std::max(mine.spread,2.f),.4f,2.5f):1;

    const Grade& grade=grades[styleIndex];
    const float styleAmount=number(params,StyleAmount)*.01f, saturation=number(params,Saturation)*.01f;
    const float depth=(mannered?manner.depth:number(params,ShadowDepth))*.01f, softness=.02f+(mannered?manner.soft:number(params,ShadowSoft))*.0012f;
    const PF_Pixel shadowTint=params[ShadowColor]->u.cd.value;
    const float tint[3]={mannered?manner.tint[0]:float(shadowTint.red),mannered?manner.tint[1]:float(shadowTint.green),mannered?manner.tint[2]:float(shadowTint.blue)};
    const float inkAmount=inked?manner.inkAmount*styleAmount:0.f;
    const bool opaque=choice(params,AlphaMode)==2;
    const float sx=float(W)/w, sy=float(H)/h;

    concurrency::parallel_for(0,h,[&](int y) {
        const PF_Pixel* s=src.row(y); PF_Pixel* d=dst.row(y);
        for(int x=0;x<w;++x) {
            const float u_=(x+.5f)*sx, v_=(y+.5f)*sy; const float line=grey[size_t(y)*w+x];
            float U=sample(planes[0].data(),W,H,u_,v_), V=sample(planes[1].data(),W,H,u_,v_);
            const float netLight=std::max(8.f,sample(planes[2].data(),W,H,u_,v_));
            if(view==RawNetwork) {
                const float r=netLight+V, b=netLight+U, g=(netLight-.299f*r-.114f*b)/.587f;
                d[x].red=byte(r); d[x].green=byte(g); d[x].blue=byte(b); d[x].alpha=opaque?255:s[x].alpha; continue;
            }
            // Brightness: the drawing's own, or the network's with the drawing's lines laid over it.
            float light=shadeFrom==FromNetwork?netLight*(line/255.f):line;
            const float lift=gain.empty()?1.f:sample(gain.data(),W,H,u_,v_);
            float shade=0;                                   // how far into shadow, 0..1 (cel styles)
            if(shading!=ShadeAsIs) {
                const float base=sample(lit.data(),W,H,u_,v_);
                // Drawn lines stay exactly where they are; tone bands are cut from the full-size drawing where it
                // has tones of its own, so their edges are the drawn edges.
                const float flatTone=shadeFrom==FromNetwork?sample(plain.data(),W,H,u_,v_):closed[size_t(y)*w+x];
                const float lineKeep=shadeFrom==FromNetwork?(line/255.f)*std::min(1.f,netLight/std::max(flatTone,8.f)):std::min(1.f,line/std::max(flatTone,8.f));
                const float ratio=shadeFrom==FromNetwork || shading==ShadeSoft?sample(band.data(),W,H,u_,v_):flatTone/std::max(base,8.f);
                float body=base;
                if(shading==ShadeSoft) {shade=1-smooth(.6f,1.f,ratio); body=base*(1-depth*.6f*shade); shade*=.6f;}
                else if(shading==ShadeCel || shading==ShadeThree) {
                    shade=1-smooth(.9f-softness,.9f+softness,ratio);
                    body=base*(1-depth*.75f*shade);
                    body+=(base*std::min(ratio,1.5f)-body)*smooth(1.03f,1.09f,ratio);           // drawn highlights stay
                    if(shading==ShadeThree) {
                        const float deep=std::max(1-smooth(.72f-softness,.72f+softness,ratio),shade*smooth(.75f,.97f,sample(core.data(),W,H,u_,v_)));
                        body*=(1-depth*.5f*deep); shade=std::max(shade*.7f,deep);
                    } else shade*=.8f;
                }
                const float asDrawn=light; light=std::min(body,255.f)*lineKeep;
                if(!drawn.empty()) {const float k=sample(drawn.data(),W,H,u_,v_); light=asDrawn+(light-asDrawn)*k; shade*=k;}
            }
            // A colour point's brightness pull, eased off on the drawn lines so they stay dark.
            if(lift!=1) light=std::min(255.f,light*(lift>1?1+(lift-1)*smooth(40.f,140.f,light):lift));
            if(matching) {
                float mu,mv,ru,rv; look(mine,netLight,mu,mv); look(reference,netLight,ru,rv);
                U+=((U-mu)*spreadGain+ru-U)*refAmount; V+=((V-mv)*spreadGain+rv-V)*refAmount;
            }
            // Colour follows brightness, so a dark line is not left glowing with the area's colour.
            const float carry=std::clamp(light/netLight,0.f,1.6f)*saturation;
            float r=light+V*carry, b=light+U*carry, g=(light-.299f*r-.114f*b)/.587f;
            if(shade>0) {
                const float k=shade*depth*.35f, tintLight=std::max(20.f,.299f*tint[0]+.587f*tint[1]+.114f*tint[2]);
                r+=(light*tint[0]/tintLight-r)*k; g+=(light*tint[1]/tintLight-g)*k; b+=(light*tint[2]/tintLight-b)*k;
            }
            if(styleAmount>0 && &grade!=grades) {
                float R=r,G=g,B=b; const float L=.299f*R+.587f*G+.114f*B;
                R=L+(R-L)*grade.sat; G=L+(G-L)*grade.sat; B=L+(B-L)*grade.sat;
                R=(R-128)*grade.contrast+128+grade.lift*255; G=(G-128)*grade.contrast+128+grade.lift*255; B=(B-128)*grade.contrast+128+grade.lift*255;
                R*=1+grade.warm; B*=1-grade.warm;
                const float n=std::clamp(L/255.f,0.f,1.f), inShadow=(1-smooth(.15f,.6f,n))*grade.shadowAmount, inLight=smooth(.55f,.95f,n)*grade.lightAmount;
                const float sl=std::max(20.f,.299f*grade.shadow[0]+.587f*grade.shadow[1]+.114f*grade.shadow[2]);
                const float now=std::max(0.f,.299f*R+.587f*G+.114f*B);
                R+=(now*grade.shadow[0]/sl-R)*inShadow; G+=(now*grade.shadow[1]/sl-G)*inShadow; B+=(now*grade.shadow[2]/sl-B)*inShadow;
                R+=(R*grade.light[0]/255-R)*inLight; G+=(G*grade.light[1]/255-G)*inLight; B+=(B*grade.light[2]/255-B)*inLight;
                r+=(R-r)*styleAmount; g+=(G-g)*styleAmount; b+=(B-b)*styleAmount;
            }
            if(inkAmount>0) {
                // The line work takes the look's ink colour: how much of this pixel is drawn line, against the paint under it.
                const float under=shadeFrom==FromNetwork?255.f:std::max(closed[size_t(y)*w+x],8.f);
                const float k=smooth(.25f,.8f,1-std::min(1.f,line/under))*inkAmount;
                r+=(manner.ink[0]-r)*k; g+=(manner.ink[1]-g)*k; b+=(manner.ink[2]-b)*k;
            }
            d[x].red=byte(r); d[x].green=byte(g); d[x].blue=byte(b); d[x].alpha=opaque?255:s[x].alpha;
        }
    });

    // Bloom, for the looks that have it: bright areas spill a soft glow.
    const float glow=grade.glow*styleAmount;
    if(glow>0 && view!=RawNetwork) {
        const int gw=std::max(8,w/4), gh=std::max(8,h/4);
        Img result=dst; result.w=w; result.h=h;
        Planes bright=toPlanes(result,gw,gh);
        for(int c=0;c<3;++c) {
            std::vector<float> plane(bright.plane(c),bright.plane(c)+size_t(gw)*gh);
            for(float& value:plane) value=smooth(.55f,1.f,value)*value;
            blur(plane,gw,gh,std::max(2,gw/28),2);
            concurrency::parallel_for(0,h,[&](int y) {
                PF_Pixel* d=dst.row(y);
                for(int x=0;x<w;++x) {
                    A_u_char& channel=c==0?d[x].red:c==1?d[x].green:d[x].blue;
                    const float add=sample(plane.data(),gw,gh,(x+.5f)*gw/w,(y+.5f)*gh/h)*glow*255;
                    channel=byte(channel+add*(1-channel/255.f));
                }
            });
        }
    }
}
void release() {cache.clear(); generator=Net(); guide=Net(); guideMissing=false;}
const Plugin plugin{"ZT Colour","Colours greyscale manga, anime frames and line art, with cel shading, 30 anime looks, colour points and reference matching.",
                    BUILD_VERSION,0,setup,render,release,nullptr};
}
ZT_AI_ENTRY(plugin)
