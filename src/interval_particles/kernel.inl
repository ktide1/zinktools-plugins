// This block is compiled as C++ and embedded as HLSL. Keep scalar math identical.
IP_CODE(
struct Config {
    uint width, height, perBurst, total;
    int batch; uint preset, seed, preRoll;
    float phase, interval, window, life;
    float originX, originY, scaleX, scaleY;
    float speed, spread, gravity, drag;
    float curl, size, streak, glow;
    uint rhythm;float volumeDepth,focus,aperture;
    float yaw,edgeFade;uint golden,padding;
    uint sceneFlags;float flow,morph,scenePad;
    uint motion;float heading,style,stampSize;
};
uint hash32(uint n) {
    n ^= n >> 16; n *= 0x7feb352du; n ^= n >> 15;
    n *= 0x846ca68bu; return n ^ (n >> 16);
}
float noise01(uint key,uint salt) { return float(hash32(key+salt) >> 8)*(1.0f/16777216.0f); }
float velocityAt(float px,float py,bool vertical IP_SCENE_PARAM){
    float x=min(63.0f,max(0.0f,px*64-.5f)),y=min(63.0f,max(0.0f,py*64-.5f));
    uint ix=uint(x),iy=uint(y),jx=min(ix+1u,63u),jy=min(iy+1u,63u);
    SceneCell a=IP_CELL(iy*64+ix),b=IP_CELL(iy*64+jx),c=IP_CELL(jy*64+ix),d=IP_CELL(jy*64+jx);
    float fx=x-float(ix),fy=y-float(iy);
    float top=vertical?a.vy+(b.vy-a.vy)*fx:a.vx+(b.vx-a.vx)*fx;
    float bottom=vertical?c.vy+(d.vy-c.vy)*fx:c.vx+(d.vx-c.vx)*fx;
    return top+(bottom-top)*fy;
}
Sprite particle(Config p,uint id IP_SCENE_PARAM) {
    Sprite s; s.gain=0; s.x=0;s.y=0;s.ax=1;s.ay=0;s.radius=1;s.tail=0;s.r=1;s.g=1;s.b=1;
    uint back=id/p.perBurst;
    int pulse=p.batch-int(back);
    if(pulse<0 && p.preRoll==0)return s;
    uint key=hash32(uint(pulse)*2654435761u + p.seed*3266489917u + id%p.perBurst);
    float u=noise01(key,1),v=noise01(key,2),z=noise01(key,3),h=noise01(key,4);
    float delay=noise01(key,5)*p.window*p.interval;
    int beat=(pulse%4+4)%4;
    if(p.rhythm==2u)delay+=.85f*p.interval*noise01(uint(pulse)^p.seed,73);
    if(p.rhythm==3u)delay+=.20f*float(beat*(4-beat))*p.interval;
    if(p.rhythm==4u)delay-=.20f*float(beat*(4-beat))*p.interval;
    if(p.rhythm==5u)delay+=float((id%p.perBurst)%3u)*p.interval/3.0f;
    float t=p.phase+float(back)*p.interval-delay, life=p.life*(.52f+.48f*h);
    if(t<0 || t>=life)return s;
    float age=t/life,a=6.2831853f*u, ca=cos(a),sa=sin(a);
    float d=max(0.0f,p.drag),dt=d*t;
    float travel=t*(1-dt*.5f+dt*dt/6),accel=t*t*(.5f-dt/6+dt*dt/24);
    if(dt>.025f){travel=(1-exp(-dt))/d;accel=(t-travel)/d;}
    float x=0,y=0,vx=0,vy=0,red=1,green=.55f,blue=.12f;
    float size=.85f+2.1f*z*z*z,tail=1,heat=.22f+1.7f*h*h;
    float speed=p.speed*(.3f+.7f*v);
    if(p.motion!=0u) {
        float extent=p.spread,rate=p.speed*t, phase=noise01(uint(pulse)^p.seed,45)*6.2831853f;
        float lane=float((id%p.perBurst)%5u)-2, drift=(u-.5f)*2, r=extent*sqrt(v);
        float wave=sin(5*rate+a)*p.curl;
        float flight=rate*(.55f+.75f*v), rad=extent*(.05f+.9f*flight);
        // Local X points along the artist's direction. The gesture is rotated once below.
        if(p.motion==1u){ // Jet: narrow core and a widening vapour trail
            x=flight*640-210;y=drift*(12+85*age)+12*wave;vx=640;vy=drift*70;
        }else if(p.motion==2u){ // Buoyant plume
            x=flight*400-180;y=drift*extent*(.18f+.48f*age)+wave*(12+35*age);vx=400;vy=p.curl*45*cos(5*rate+a);
        }else if(p.motion==3u){ // Moving helical strands
            float theta=8*rate+lane*1.2566f+drift*.32f;
            x=flight*550-230;y=cos(theta)*extent*(.16f+.21f*age);vx=550;vy=-sin(theta)*extent*2;
            heat*=.6f+.5f*(1+sin(theta));
        }else if(p.motion==4u){ // Swept crescent with a shedding tip
            float theta=-2.4f+u*2.7f+rate*.86f, rr=extent*(.62f+.09f*z+.14f*age*drift);
            x=cos(theta)*rr;y=sin(theta)*rr+extent*.32f;vx=-sin(theta)*rr;vy=cos(theta)*rr;
        }else if(p.motion==5u){ // Falling sheet, born across the frame
            x=-(v-.5f)*extent*2.85f+rate*34+wave*9;y=(h-.5f)*extent*1.6f+rate*350-90;vx=34;vy=350;
        }else if(p.motion==6u){ // Fan launched from one tip
            float theta=drift*(.19f+.37f*p.style);
            x=cos(theta)*flight*640-200;y=sin(theta)*flight*640+wave*8;vx=cos(theta)*640;vy=sin(theta)*640;
        }else if(p.motion==7u){ // Fountain with a ballistic return
            x=flight*760-330*rate*rate-120;y=drift*flight*extent*.95f;vx=760*(.55f+.75f*v)-660*rate;vy=drift*extent;
        }else if(p.motion==8u){ // Expanding front
            float rr=extent*(.11f+.72f*rate)*(.90f+.12f*z);
            x=ca*rr;y=sa*rr*.74f;vx=ca*extent;vy=sa*extent*.74f;
        }else if(p.motion==9u){ // Wavy ribbons with narrow lanes
            x=(u-.5f)*2*extent+rate*100;y=(sin(2.2f*x/max(extent,1.f)+rate*3+lane*.26f)*.21f+lane*.036f)*extent*p.curl;
            vx=160;vy=cos(2.2f*x/max(extent,1.f)+rate*3+lane*.26f)*extent*.63f;
        }else if(p.motion==10u){ // Spiral arms winding into a vortex
            float theta=lane*1.2566f+v*5+rate*(1+2*(1-v))+drift*.31f;
            x=cos(theta)*r;y=sin(theta)*r*.69f;vx=-sin(theta)*r;vy=cos(theta)*r*.69f;
        }else if(p.motion==11u){ // Broad drifting cloud
            x=(u-.5f)*extent*2.7f+rate*120;y=(h-.5f)*extent*1.22f+wave*32;vx=120;vy=cos(5*rate+a)*140*p.curl;
        }else if(p.motion==12u){ // Ballistic radial burst
            x=ca*rad;y=sa*rad;vx=ca*extent;vy=sa*extent;
        }else if(p.motion==13u){ // Rosette with a pulsing petal envelope
            float petals=5+floor(3*p.style), rr=extent*(.20f+.55f*abs(cos(a*petals*.5f)))*(.2f+.8f*v)*(.82f+.25f*rate);
            x=ca*rr;y=sa*rr;vx=ca*rr;vy=sa*rr;
        }else if(p.motion==14u){ // Inclined revolving bands
            float theta=a+rate*1.6f,rr=extent*(.72f+.038f*lane+.015f*z);
            x=cos(theta)*rr;y=sin(theta)*rr*(.38f+.36f*p.style)+lane*5;vx=-sin(theta)*rr;vy=cos(theta)*rr*.6f;
        }else if(p.motion==15u){ // Angular discharge; forks depart along a common trunk
            float l=u*1.7f-.85f,k=l*8+phase,cell=floor(k),mix=k-cell;
            float j=noise01(uint(int(cell)+20)^uint(pulse),43),next=noise01(uint(int(cell)+21)^uint(pulse),43);
            x=l*extent;y=(j+(next-j)*mix-.5f)*extent*.23f+lane*max(0.f,l+.25f)*extent*.18f+drift*2;
            vx=extent;vy=(next-j)*extent*.9f;
        }else if(p.motion==16u){ // Stem and alternating leaf or crystal branches
            float row=floor(u*9),f=u*9-row,side=row-2*floor(row*.5f)>.1f?1.f:-1.f;
            x=(row/9-.5f)*extent*1.5f+f*extent*.27f*age;y=side*f*(.3f+.7f*z)*extent*.43f;
            vx=extent*.27f;vy=side*extent*.43f;
        }else if(p.motion==17u){ // Pair of counter-rotating sources
            float side=(id%2u)==0u?-1.f:1.f,theta=a+side*rate*2.4f;
            x=side*extent*.48f+cos(theta)*r*.47f;y=sin(theta)*r*.40f+side*extent*.14f;
            vx=-side*sin(theta)*r;vy=side*cos(theta)*r;
        }else{ // Independent figure-eight paths in a loose swarm
            x=(u-.5f)*extent*1.9f+cos(rate*2.4f+phase+z*6)*95*p.curl;
            y=(v-.5f)*extent*.9f+sin(rate*4.8f+z*6)*47*p.curl;
            vx=-sin(rate*2.4f+phase+z*6)*220;vy=cos(rate*4.8f+z*6)*220;
        }
        float cs=cos(p.heading),sn=sin(p.heading),xx=x,dx=vx;
        x=xx*cs-y*sn;y=xx*sn+y*cs;vx=(dx*cs-vy*sn)*p.speed;vy=(dx*sn+vy*cs)*p.speed;
        red=1;green=.8f;blue=.5f;size=p.stampSize*(.38f+.72f*z*z);heat=.58f+.45f*h;
    }else if(p.preset==1u) {
        // A travelling emission head feeds two interlaced filaments, with a loose shedding edge.
        float sweep=float(pulse%32)*.981748f+delay*2.8f;
        float ang=sweep+(u-.5f)*(v>.30f?1.9f:6.28f)+p.speed*t*(.45f+.27f*z);
        float strand=sin(ang*5+4*t+(id%2)*3.14159f);
        float core=z>.55f?1.0f:0.0f;
        float scatter=core>.5f?.009f:.095f;
        float rad=p.spread*(.86f+.055f*strand+scatter*(h-.5f)+age*age*(v-.25f)*(.62f-.59f*core));
        float wiggle=p.curl*.025f*age*sin(ang*11+z*6);
        x=(rad+wiggle)*cos(ang); y=(rad+wiggle)*sin(ang)*.84f;
        vx=-sin(ang)*p.spread*p.speed;vy=cos(ang)*p.spread*p.speed*.84f;
        red=.15f+.50f*z*z;green=.14f+.57f*v;blue=1;heat*=1.25f+2.8f*core;tail=.38f;size*=1.38f;
    } else if(p.preset==2u || p.preset==3u) {
        bool electric=p.preset==3u;
        float dir=electric ? -.40f+(floor(u*5)-2)*.19f+(z-.5f)*.18f : -1.570796f+(u-.5f)*1.65f;
        float launch=speed*(electric?780:660);
        vx=cos(dir)*launch;vy=sin(dir)*launch;
        x=(h-.5f)*p.spread*.18f+vx*travel; y=vy*travel;
        float flutter=p.curl*age*sin(t*6+a);x+=flutter*9;vx+=p.curl*8*cos(t*6+a);
        if(electric){y+=sin(9*t+a)*age*p.curl*12;red=.19f+.55f*h;green=.65f+.30f*v;blue=1;tail=1.6f;}
        else {green=.23f+.66f*h*(1-age);blue=.035f+.35f*h*h;tail=1.05f;}
    } else if(p.preset==4u) {
        uint ray=hash32(uint(pulse)*37u+id%47u+p.seed);
        float az=6.2831853f*noise01(ray,31)+(u-.5f)*.046f;
        float zz=2*noise01(ray,32)-1;
        if(p.golden!=0u){
            float slot=float((id%p.perBurst)%47u);
            az=slot*2.39996323f+noise01(uint(pulse)^p.seed,29)*6.2831853f+(u-.5f)*.046f;
            zz=(slot+.5f)*(2.0f/47.0f)-1;
        }
        float plane=sqrt(max(0.0f,1-zz*zz)),launch=(180+365*z)*p.speed;
        vx=cos(az)*plane*launch;vy=sin(az)*plane*launch;
        float bx=(noise01(uint(pulse)+p.seed,24)-.5f)*p.spread;
        float by=(noise01(uint(pulse)+p.seed,25)-.5f)*p.spread*.58f;
        x=bx+vx*travel;y=by+vy*travel;
        red=1;green=.25f+.63f*z;blue=.075f+.58f*(1-z);size*=1.05f;tail=1.15f;heat*=2;
    } else if(p.preset==5u) {
        float ang=a*.34f+float(id%3u)*2.0944f+t*p.speed*(.72f+v*.27f);
        float rad=p.spread*(.12f+.9f*v),braid=ang*2.8f+t+u;
        ang+=1.85f*v+.16f*sin(8*v+t*2)+.045f*(z-.5f);
        x=cos(ang)*rad*(1+.12f*cos(braid));y=sin(ang)*rad*.48f+p.curl*sin(braid)*19;
        x+=age*age*(z-.5f)*p.spread*.55f;y+=age*age*(h-.5f)*p.spread*.3f;
        vx=-sin(ang)*rad*p.speed;vy=cos(ang)*rad*.48f*p.speed;
        red=.065f+.40f*z*z;green=.42f+.56f*h;blue=.58f+.41f*v;heat*=1.6f;size*=1.24f;
    } else {
        float depth=.2f+.8f*z*z;
        vx=(35+45*sa)*speed*depth;vy=-(40+60*v)*speed*depth;
        x=(u-.5f)*p.spread*2.6f+vx*travel+sin(a+t*2)*age*p.curl*17;
        y=(h-.5f)*p.spread*1.18f+vy*travel;
        red=1;green=.26f+.47f*v;blue=.065f+.27f*v*v;
        size=(1.3f+14.8f*z*z*z*z);heat*=.65f;tail=.09f;
        if(p.edgeFade>0){
            float e=1-(2*u-1)*(2*u-1)-(2*h-1)*(2*h-1);
            float f=unit(e/max(.02f,p.edgeFade*.8f));
            heat*=1-p.edgeFade+p.edgeFade*f*f*(3-2*f);
        }
    }
    y+=p.gravity*accel;vy+=p.gravity*travel;
    if(p.volumeDepth>0){
        float depth=(noise01(key,59)-.5f)*800*p.volumeDepth;
        if(p.preset==5u)depth+=p.volumeDepth*170*sin(a+t*.8f+3*v);
        float cy=cos(p.yaw),sy=sin(p.yaw);
        float rotatedX=x*cy+depth*sy,rotatedZ=depth*cy-x*sy;
        float perspective=1200/max(160.0f,1200+rotatedZ);
        float blur=min(14.0f,p.aperture*abs(rotatedZ-p.focus)/180.0f);
        float sharp=max(.1f,size*perspective);
        size=sqrt(sharp*sharp+blur*blur);heat*=sharp*sharp/(size*size);
        x=rotatedX*perspective;y*=perspective;
        vx*=cy*perspective;vy*=perspective;
    }
    float xs=vx*p.scaleX,ys=vy*p.scaleY,len=sqrt(xs*xs+ys*ys);
    s.x=p.originX+x*p.scaleX;s.y=p.originY+y*p.scaleY;
    if(p.sceneFlags!=0u){
        float seedX=p.originX,seedY=p.originY;
        uint rank=hash32(key+91u)&4095u;
        if((p.sceneFlags&8u)!=0u)return s;
        if((p.sceneFlags&1u)!=0u){
            SceneCell birth=IP_CELL(rank);
            seedX=birth.sourceX*p.width;seedY=birth.sourceY*p.height;
            s.x+=seedX-p.originX;s.y+=seedY-p.originY;
        }
        if((p.sceneFlags&2u)!=0u){
            float ox=0,oy=0,step=t*.125f*p.flow*p.scaleY;
            for(int iter=0;iter<8;iter++){
                float ustep=(float(iter)+.5f)*.125f;
                float px=(seedX+(s.x-seedX)*ustep+ox)/p.width;
                float py=(seedY+(s.y-seedY)*ustep+oy)/p.height;
                ox+=step*velocityAt(px,py,false IP_SCENE_ARGS);oy+=step*velocityAt(px,py,true IP_SCENE_ARGS);
            }
            s.x+=ox;s.y+=oy;
            xs+=p.flow*p.scaleY*velocityAt(s.x/p.width,s.y/p.height,false IP_SCENE_ARGS);
            ys+=p.flow*p.scaleY*velocityAt(s.x/p.width,s.y/p.height,true IP_SCENE_ARGS);
            len=sqrt(xs*xs+ys*ys);
        }
        if((p.sceneFlags&4u)!=0u){
            SceneCell dest=IP_CELL(rank);
            s.x+=(dest.targetX*p.width-s.x)*p.morph;s.y+=(dest.targetY*p.height-s.y)*p.morph;
        }
    }
    s.ax=xs/max(.001f,len);s.ay=ys/max(.001f,len);
    if(len<.001f){s.ax=1;s.ay=0;}
    s.radius=max(.53f,min(p.motion?112.f:24.f,size*p.size*sqrt(p.scaleX*p.scaleY)));
    s.tail=min(45.0f,len*.025f*tail*p.streak);
    s.r=red;s.g=green;s.b=blue;
    s.gain=heat*unit(t/.035f+.12f)*unit((1-age)*3.8f);return s;
}

)
