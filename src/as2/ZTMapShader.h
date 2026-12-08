#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <exception>
namespace zt {
inline float clamp(float x,float a=0,float b=1){return std::clamp(x,a,b);}
struct V {float x=0,y=0,z=0;V operator+(V b)const{return{x+b.x,y+b.y,z+b.z};}V operator-(V b)const{return{x-b.x,y-b.y,z-b.z};}V operator*(float b)const{return{x*b,y*b,z*b};}V operator*(V b)const{return{x*b.x,y*b.y,z*b.z};}};
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V unit(V v){return v*(1/std::sqrt(std::max(dot(v,v),1.e-12f)));}
inline V limit(V v){return{clamp(v.x),clamp(v.y),clamp(v.z)};}
inline float luma(V v){return v.x*.2126f+v.y*.7152f+v.z*.0722f;}
inline V mix(V a,V b,float t){return a*(1-t)+b*t;}
inline float smooth(float lo,float hi,float x){float t=clamp((x-lo)/std::max(hi-lo,1.e-7f));return t*t*(3-2*t);}
struct Pixel {V rgb;float a=0;};
struct Image {int w=0,h=0;std::vector<Pixel> px;bool valid()const{return w>0&&h>0&&px.size()==size_t(w)*h;}Pixel at(int x,int y)const{return px[size_t(std::clamp(y,0,h-1))*w+std::clamp(x,0,w-1)];}
 Pixel sample(float x,float y)const{if(!valid())return{};x=clamp(x,0,float(w-1));y=clamp(y,0,float(h-1));int ix=int(x),iy=int(y);float tx=x-ix,ty=y-iy;Pixel a=at(ix,iy),b=at(ix+1,iy),c=at(ix,iy+1),d=at(ix+1,iy+1);return{mix(mix(a.rgb,b.rgb,tx),mix(c.rgb,d.rgb,tx),ty),(a.a*(1-tx)+b.a*tx)*(1-ty)+(c.a*(1-tx)+d.a*tx)*ty};}
 Pixel data(float x,float y,Pixel fallback={{.5f,.5f,1},0})const{if(!valid())return fallback;x=clamp(x,0,float(w-1));y=clamp(y,0,float(h-1));int ix=int(x),iy=int(y);float tx=x-ix,ty=y-iy;V sum{};float weight=0;for(int j=0;j<2;++j)for(int i=0;i<2;++i){Pixel p=at(ix+i,iy+j);float a=p.a*(i?tx:1-tx)*(j?ty:1-ty);sum=sum+p.rgb*a;weight+=a;}return weight>1.e-6f?Pixel{sum*(1/weight),weight}:fallback;}
};
struct Settings {
 bool cel=false,flipX=false,flipY=false,invertAO=false,invertDepth=false,point=false,smoothLighting=true;
 float normalStrength=.27f,normalCleanup=4.9f,aoStrength=1;
 V light={1440,378,800},lightColor={1,1,1},shadowColor={87.f/255,97.f/255,140.f/255};
 float intensity=1,ambient=.25f,shadowStrength=.85f,shadowFloor=.55f,gamma=1;
 float threshold=.48f,feather=.01f,highlightThreshold=.82f,highlightGain=.12f,planeSmooth=8,detailProtect=.7f,minRegion=6;
 float lineSimplify=2.5f;
 int tones=2,samples=8,view=1;bool graphic=true;
 float specular=0,roughness=.3f,linePreserve=0,lineThreshold=.1f;
 float depthStrength=200,depthShadows=0,shadowBias=1,shadowSoftness=8,traceLength=250;
 int shadowSteps=32;
};
struct Prepared {Image normal,ao,depth;};
// Row-parallel helper. A Pool lives only for one render call (PoolScope on the
// calling thread), so the plug-in keeps no global state between renders.
// Every body writes only its own row, so results are identical to the serial loops.
class Pool {
 std::vector<std::thread> threads;std::mutex m;std::condition_variable wake,done;
 const std::function<void()>* job=nullptr;unsigned generation=0;int active=0;bool stop=false;
public:
 bool busy=false;
 explicit Pool(unsigned count){try{for(unsigned i=0;i<count;++i)threads.emplace_back([this]{unsigned seen=0;for(;;){const std::function<void()>* j;{std::unique_lock<std::mutex> l(m);wake.wait(l,[&]{return stop||generation!=seen;});if(stop)return;seen=generation;j=job;}(*j)();{std::lock_guard<std::mutex> l(m);if(--active==0)done.notify_all();}}});}catch(...){}}
 ~Pool(){{std::lock_guard<std::mutex> l(m);stop=true;}wake.notify_all();for(auto& t:threads)t.join();}
 Pool(const Pool&)=delete;Pool& operator=(const Pool&)=delete;
 // Runs j on every worker and on the caller; returns when all have finished.
 void run(const std::function<void()>& j){{std::lock_guard<std::mutex> l(m);job=&j;active=int(threads.size());++generation;}busy=true;wake.notify_all();j();{std::unique_lock<std::mutex> l(m);done.wait(l,[&]{return active==0;});}busy=false;}
};
inline thread_local Pool* tlsPool=nullptr;
struct PoolScope {Pool pool;Pool* previous;PoolScope():pool(std::max(1u,std::thread::hardware_concurrency())-1),previous(tlsPool){tlsPool=&pool;}~PoolScope(){tlsPool=previous;}};
// abort is only ever called on the calling thread (AE callbacks are not thread-safe).
template<class F> bool parallelRows(int count,F&& body,const std::function<bool()>& abort={},int grain=8){
 if(count<=0)return true;Pool* pool=tlsPool;
 if(!pool||pool->busy||count<=grain){for(int i=0;i<count;++i){if(abort&&(i%grain)==0&&abort())return false;body(i);}return true;}
 std::atomic<int> next{0};std::atomic<bool> cancelled{false};std::exception_ptr error;std::mutex errorLock;const auto caller=std::this_thread::get_id();
 const std::function<void()> job=[&]{const bool isCaller=std::this_thread::get_id()==caller;
  try{for(;;){if(cancelled.load(std::memory_order_relaxed))break;int begin=next.fetch_add(grain);if(begin>=count)break;if(isCaller&&abort&&abort()){cancelled=true;break;}int end=std::min(count,begin+grain);for(int i=begin;i<end;++i)body(i);}}
  catch(...){std::lock_guard<std::mutex> l(errorLock);if(!error)error=std::current_exception();cancelled=true;}};
 pool->run(job);if(error)std::rethrow_exception(error);return !cancelled;
}
Image mapToFrame(const Image&,int,int,Pixel);
Prepared prepare(const Image& source,const Image& normals,const Image& ao,const Image& depth,const Settings&);
bool render(const Image& source,const Prepared&,const Settings&,Image& out,const std::function<bool()>& abort={});
}
