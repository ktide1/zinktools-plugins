R"HLSL(
struct Light{uint r,g,b;};
RWStructuredBuffer<Light> lights:register(u0);
void splat(Sprite s,uint width,uint height,float glow){
    float2 head=float2(s.x,s.y),tail=head-float2(s.ax,s.ay)*s.tail;
    float ext=s.radius*(glow>0?3.25:1);
    int2 lo=max(int2(0,0),(int2)floor(min(head,tail)-ext));
    int2 hi=min(int2(width-1,height-1),(int2)(max(head,tail)+ext));
    for(int y=lo.y;y<=hi.y;y++)for(int x=lo.x;x<=hi.x;x++){
        float w=coverage(s,x+.5,y+.5,glow)*4096;
        if(w<1)continue;
        uint k=y*width+x;
        InterlockedAdd(lights[k].r,(uint)(w*s.r));InterlockedAdd(lights[k].g,(uint)(w*s.g));InterlockedAdd(lights[k].b,(uint)(w*s.b));
    }
}
)HLSL"
