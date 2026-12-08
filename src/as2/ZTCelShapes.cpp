#include "ZTCelShapes.h"
#include <array>
#include <unordered_map>
#include <numeric>
namespace zt {
namespace {
struct P {float x,y;};
float dist2(P a,P b){float x=a.x-b.x,y=a.y-b.y;return x*x+y*y;}
float lineDistance(P p,P a,P b){float dx=b.x-a.x,dy=b.y-a.y,t=clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/std::max(1e-12f,dx*dx+dy*dy));return dist2(p,{a.x+t*dx,a.y+t*dy});}
std::vector<P> reduce(const std::vector<P>& polygon,float epsilon){if(polygon.size()<5||epsilon<=0)return polygon;
 size_t split=1;for(size_t i=2;i<polygon.size();++i)if(dist2(polygon[0],polygon[i])>dist2(polygon[0],polygon[split]))split=i;
 std::vector<P> p=polygon;p.push_back(p[0]);std::vector<char> keep(p.size());keep[0]=keep[split]=keep.back()=1;std::vector<std::pair<int,int>> stack{{0,int(split)},{int(split),int(p.size()-1)}};
 while(!stack.empty()){auto [a,b]=stack.back();stack.pop_back();float greatest=epsilon*epsilon;int index=-1;for(int i=a+1;i<b;++i){float d=lineDistance(p[i],p[a],p[b]);if(d>greatest){greatest=d;index=i;}}if(index>=0){keep[index]=1;stack.push_back({a,index});stack.push_back({index,b});}}
 std::vector<P> result;for(size_t i=0;i+1<p.size();++i)if(keep[i])result.push_back(p[i]);return result.size()>=3?result:polygon;
}
std::vector<std::vector<P>> contours(const Image& field,float threshold,float minArea,float epsilon){int w=field.w,h=field.h;struct Vertex{P p;std::vector<int> next;};std::vector<Vertex> vertices;std::unordered_map<int,int> ids;
 auto value=[&](int x,int y){return x<-1||y<-1||x>w||y>h?threshold-1:field.at(x,y).rgb.x;};
 auto edge=[&](int x,int y,int direction){int key=((y+2)*(w+4)+(x+2))*2+direction;auto it=ids.find(key);if(it!=ids.end())return it->second;float a=value(x,y),b=value(x+(direction==0),y+(direction==1));float t=clamp((threshold-a)/(b-a));P p={x+(direction==0?t:0),y+(direction==1?t:0)};int index=int(vertices.size());ids[key]=index;vertices.push_back({p,{}});return index;};
 for(int y=-2;y<h+1;++y)for(int x=-2;x<w+1;++x){float v[4]={value(x,y),value(x+1,y),value(x+1,y+1),value(x,y+1)};int edges[4],count=0;
 for(int e=0;e<4;++e)if((v[e]>=threshold)!=(v[(e+1)%4]>=threshold))edges[count++]=e;
 auto id=[&](int e){return e==0?edge(x,y,0):e==1?edge(x+1,y,1):e==2?edge(x,y+1,0):edge(x,y,1);};
 auto link=[&](int a,int b){a=id(a);b=id(b);vertices[a].next.push_back(b);vertices[b].next.push_back(a);};
 if(count==2)link(edges[0],edges[1]);else if(count==4){bool center=(v[0]+v[1]+v[2]+v[3])*.25f>=threshold;if(center==(v[0]>=threshold)){link(0,1);link(2,3);}else{link(0,3);link(1,2);}}
 }
 std::vector<char> visited(vertices.size());std::vector<std::vector<P>> result;
 for(int start=0;start<int(vertices.size());++start){if(visited[start])continue;std::vector<P> path;int previous=-1,current=start;bool closed=false;
 for(size_t steps=0;steps<=vertices.size();++steps){if(visited[current]){closed=current==start;break;}visited[current]=1;path.push_back(vertices[current].p);auto& next=vertices[current].next;if(next.size()!=2)break;int target=next[0]==previous?next[1]:next[0];previous=current;current=target;}
 if(!closed||path.size()<3)continue;double area=0;for(size_t i=0;i<path.size();++i){P a=path[i],b=path[(i+1)%path.size()];area+=a.x*b.y-a.y*b.x;}if(std::abs(area)*.5<minArea)continue;if(epsilon>0&&path.size()>4){auto polished=path;float radius=clamp(epsilon*.6f,.5f,2.f),maximum=std::min(.35f,epsilon*.2f);for(size_t k=0;k<path.size();++k){P current=path[k],previous=path[(k+path.size()-1)%path.size()],after=path[(k+1)%path.size()];V ta=unit({current.x-previous.x,current.y-previous.y,0}),tb=unit({after.x-current.x,after.y-current.y,0});if(dot(ta,tb)<.65f)continue;V sum{current.x,current.y,0};float weight=1;for(int direction:{-1,1}){float distance=0;P last=current;for(size_t step=1;step<std::min<size_t>(path.size(),32);++step){P q=path[(k+path.size()+direction*int(step))%path.size()];distance+=std::sqrt(dist2(last,q));if(distance>radius)break;float wt=1-distance/radius;sum=sum+V{q.x,q.y,0}*wt;weight+=wt;last=q;}}V delta=sum*(1/weight)-V{current.x,current.y,0};float length=std::sqrt(dot(delta,delta));if(length>maximum)delta=delta*(maximum/length);polished[k]={current.x+delta.x,current.y+delta.y};}path=std::move(polished);}result.push_back(reduce(path,epsilon));
 }return result;
}
Image raster(const std::vector<std::vector<P>>& polygons,int w,int h){Image out{w,h};out.px.resize(size_t(w)*h);std::vector<std::vector<std::pair<P,P>>> rows(h);
 for(auto& poly:polygons)for(size_t i=0;i<poly.size();++i){P a=poly[i],b=poly[(i+1)%poly.size()];if(a.y==b.y)continue;int lo=std::max(0,int(std::floor(std::min(a.y,b.y)+.5f))),hi=std::min(h-1,int(std::floor(std::max(a.y,b.y)+.5f)));for(int y=lo;y<=hi;++y)rows[y].push_back({a,b});}
 constexpr int samples=32;
 parallelRows(h,[&](int y){std::vector<float> intersections;for(int j=0;j<samples;++j){float yy=y+(j+.5f)/samples-.5f;intersections.clear();for(auto [a,b]:rows[y]){if(yy<std::min(a.y,b.y)||yy>=std::max(a.y,b.y))continue;intersections.push_back(a.x+(yy-a.y)*(b.x-a.x)/(b.y-a.y));}std::sort(intersections.begin(),intersections.end());
  for(size_t e=0;e+1<intersections.size();e+=2){float left=intersections[e],right=intersections[e+1];int lo=std::max(0,int(std::floor(left+.5f))),hi=std::min(w-1,int(std::floor(right+.5f)));for(int x=lo;x<=hi;++x)out.px[size_t(y)*w+x].rgb.x+=std::max(0.f,std::min(right,x+.5f)-std::max(left,x-.5f))/samples;}
 }});for(auto& p:out.px){p.rgb={clamp(p.rgb.x),clamp(p.rgb.x),clamp(p.rgb.x)};p.a=1;}return out;
}
Image median(const Image& input,const Image& coverage,const Image& depth){Image out=input;parallelRows(input.h,[&](int y){for(int x=0;x<input.w;++x){size_t k=size_t(y)*input.w+x;float values[9];int i=0;float base=input.px[k].rgb.x,z=luma(depth.px[k].rgb);for(int j=-1;j<=1;++j)for(int a=-1;a<=1;++a){bool valid=coverage.at(x+a,y+j).a>.01f&&std::abs(luma(depth.at(x+a,y+j).rgb)-z)<.035f;values[i++]=valid?input.at(x+a,y+j).rgb.x:base;}std::nth_element(values,values+4,values+9);out.px[k].rgb.x=values[4];}});return out;}
Image fitPlanes(Image field,const Image& coverage,const Image& depth,float size){if(size<=.001)return field;float radius=size*.5f;int reach=int(std::ceil(radius));float partial=radius-std::floor(radius);
 for(int pass=0;pass<3;++pass)for(int axis=0;axis<2;++axis){Image next=field;int lines=axis==0?field.h:field.w,length=axis==0?field.w:field.h;
 parallelRows(lines,[&](int line){auto index=[&](int pos){return axis==0?size_t(line)*field.w+pos:size_t(pos)*field.w+line;};int start=0;
 while(start<length){if(coverage.px[index(start)].a<=1.e-6f){++start;continue;}int end=start+1;while(end<length&&coverage.px[index(end)].a>1.e-6f&&std::abs(luma(depth.px[index(end)].rgb)-luma(depth.px[index(end-1)].rgb))<.035f)++end;
  for(int pos=start;pos<end;++pos){double sw=0,sx=0,sy=0,sxx=0,sxy=0;for(int q=std::max(start,pos-reach);q<std::min(end,pos+reach+1);++q){double weight=coverage.px[index(q)].a;if(partial>1.e-6f&&std::abs(q-pos)==reach)weight*=partial;double x=q-pos,y=field.px[index(q)].rgb.x;sw+=weight;sx+=weight*x;sy+=weight*y;sxx+=weight*x*x;sxy+=weight*x*y;}if(sw>1.e-9){double denominator=sxx-sx*sx/sw;double slope=std::abs(denominator)>1.e-9?(sxy-sx*sy/sw)/denominator:0;next.px[index(pos)].rgb.x=float((sy-sx*slope)/sw);}}
  start=end;
 }
 });field=std::move(next);}return field;}
}
Image celShapes(const Image& energy,const Image& coverage,const Image& depth,const Settings& s){Image field=median(median(energy,coverage,depth),coverage,depth);Image original=field;field=fitPlanes(std::move(field),coverage,depth,s.planeSmooth);
 for(size_t i=0;i<field.px.size();++i){float factor=smooth(.06f,.25f,std::abs(original.px[i].rgb.x-field.px[i].rgb.x))*s.detailProtect;field.px[i].rgb.x=field.px[i].rgb.x*(1-factor)+original.px[i].rgb.x*factor;}
 // Extend the field through transparent space before tracing. Alpha clips the
 // result later; transparent pixels must not create a second shadow outline.
 std::vector<int> queue;queue.reserve(field.px.size());std::vector<char> filled(field.px.size());
 for(size_t i=0;i<field.px.size();++i)if(coverage.px[i].a>1.e-6f){filled[i]=1;queue.push_back(int(i));}
 for(size_t head=0;head<queue.size();++head){int k=queue[head],x=k%field.w,y=k/field.w;int neighbors[4]={k-1,k+1,k-field.w,k+field.w};for(int d=0;d<4;++d){if((d==0&&x==0)||(d==1&&x==field.w-1)||(d==2&&y==0)||(d==3&&y==field.h-1))continue;int q=neighbors[d];if(!filled[q]){filled[q]=1;field.px[q].rgb.x=field.px[k].rgb.x;queue.push_back(q);}}}
 Image mask=raster(contours(field,s.threshold,s.minRegion,s.lineSimplify),field.w,field.h);
 if(s.tones==3){Image high=raster(contours(field,s.highlightThreshold,s.minRegion,s.lineSimplify),field.w,field.h);for(size_t i=0;i<mask.px.size();++i)mask.px[i].rgb.y=high.px[i].rgb.x;}
 else for(auto& p:mask.px)p.rgb.y=0;return mask;
}
}
