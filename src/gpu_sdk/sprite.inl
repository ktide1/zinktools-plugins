ZT_SPRITE_CODE(
struct Sprite {
    float x,y,ax,ay,radius,tail,r,g,b,gain;
};
float unit(float x) {return min(1.0f,max(0.0f,x));}
float coverage(Sprite s,float x,float y,float glow) {
    float dx=x-s.x,dy=y-s.y,along=dx*s.ax+dy*s.ay,across=dy*s.ax-dx*s.ay;
    float tip=along-min(0.0f,max(-s.tail,along));
    float rr=(across*across+tip*tip)/(s.radius*s.radius);
    float core=unit(1-rr),halo=unit(1-rr*.095f);
    return s.gain*(core*core+glow*.10f*halo*halo*halo)*(1-.53f*unit(-along/max(.1f,s.tail)));
}
)
