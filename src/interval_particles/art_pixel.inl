ART_CODE(
struct Instance {float x,y,c,s,invX,invY,r,g,b,alpha;};
struct Tile {uint start,count;};
struct Frame {uint w,h,tilesX,texW;uint texH,additive,pad0,pad1;};
Color mixColor(Color a,Color b,float f){
    Color o;o.r=a.r+(b.r-a.r)*f;o.g=a.g+(b.g-a.g)*f;o.b=a.b+(b.b-a.b)*f;o.a=a.a+(b.a-a.a)*f;return o;
}
Color drawPixel(Frame frame,uint x,uint y ART_PARAMS){
    Color result;result.r=0;result.g=0;result.b=0;result.a=0;
    Tile bin=ART_TILES[(y/16)*frame.tilesX+x/16];
    for(uint j=0;j<bin.count;j++){
        Instance s=ART_SPRITES[ART_IDS[bin.start+j]];float dx=float(x)+.5f-s.x,dy=float(y)+.5f-s.y;
        float u=(dx*s.c+dy*s.s)*s.invX,v=(dy*s.c-dx*s.s)*s.invY;
        if(abs(u)>=1 || abs(v)>=1)continue;
        float tx=min(float(frame.texW-1),max(0.f,(u*.5f+.5f)*frame.texW-.5f));
        float ty=min(float(frame.texH-1),max(0.f,(v*.5f+.5f)*frame.texH-.5f));
        uint i=uint(tx),k=uint(ty),ni=min(i+1u,frame.texW-1),nk=min(k+1u,frame.texH-1);
        Color upper=mixColor(ART_TEXTURE[k*frame.texW+i],ART_TEXTURE[k*frame.texW+ni],tx-i);
        Color lower=mixColor(ART_TEXTURE[nk*frame.texW+i],ART_TEXTURE[nk*frame.texW+ni],tx-i);
        Color ink=mixColor(upper,lower,ty-k);
        float a=ink.a*s.alpha,keep=frame.additive!=0u?1.f:1.f-a;
        result.r=result.r*keep+ink.r*s.r*s.alpha;
        result.g=result.g*keep+ink.g*s.g*s.alpha;
        result.b=result.b*keep+ink.b*s.b*s.alpha;
        result.a=a+(1-a)*result.a;
    }
    return result;
}
)