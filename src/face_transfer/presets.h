#pragma once
// 40 procedural motion presets for ZT Face Transfer. Each one is a function of time (seconds,
// 0..length) that fills a Pose in panel units: sliders -100..100, head angles in degrees.
#include <algorithm>
#include <cmath>

namespace ztfx::transfer {
struct Pose {
    float lids=0,lidL=0,lidR=0,gazeX=0,gazeY=0;
    float brows=0,browL=0,browR=0,furrow=0;
    float smile=0,open=0,wide=0,pucker=0,upper=0,lower=0;
    float turn=0,nod=0,tilt=0,neck=0;
};
namespace motion {
constexpr float tau=6.2831853f;
inline float ramp(float t,float a,float b){float s=std::clamp((t-a)/(b-a),0.f,1.f);return s*s*(3-2*s);}
inline float bump(float t,float a,float b){float s=std::clamp((t-a)/(b-a),0.f,1.f);float v=std::sin(3.14159265f*s);return v*v;}
// Rise a..b, stay, fall c..d.
inline float hold(float t,float a,float b,float c,float d){return ramp(t,a,b)*(1-ramp(t,c,d));}
inline float wave(float t,float hz,float phase=0){return std::sin(tau*hz*t+phase);}
inline float pulse(float t,float hz){return .5f-.5f*std::cos(tau*hz*t);}
}
struct Preset {const char* name; float length; void (*apply)(float t,Pose& p);};

inline const Preset* presets(int& count) {
    using namespace motion;
    static const Preset table[]={
    // Eyes
    {"Blink",.5f,[](float t,Pose& p){p.lids=-100*bump(t,.05f,.38f);}},
    {"Double Blink",1.f,[](float t,Pose& p){p.lids=-100*(bump(t,.05f,.35f)+bump(t,.42f,.75f));}},
    {"Slow Blink",1.6f,[](float t,Pose& p){p.lids=-100*hold(t,.1f,.6f,.8f,1.4f);}},
    {"Wink Left",.9f,[](float t,Pose& p){float h=hold(t,.05f,.25f,.5f,.8f);p.lidL=-100*h;p.smile=20*h;p.tilt=-3*h;}},
    {"Wink Right",.9f,[](float t,Pose& p){float h=hold(t,.05f,.25f,.5f,.8f);p.lidR=-100*h;p.smile=20*h;p.tilt=3*h;}},
    {"Look Around",4.f,[](float t,Pose& p){p.gazeX=70*wave(t,.25f);p.gazeY=25*wave(t,.5f);}},
    {"Eye Roll",2.f,[](float t,Pose& p){float a=tau*ramp(t,.2f,1.7f),h=hold(t,0,.25f,1.7f,2.f);
        p.gazeX=65*std::sin(a);p.gazeY=70*(.5f-.5f*std::cos(a));p.brows=30*h;}},
    {"Shifty Eyes",2.f,[](float t,Pose& p){p.gazeX=80*(hold(t,.1f,.25f,.7f,.85f)-hold(t,1.1f,1.25f,1.7f,1.85f));p.lids=-15*hold(t,.05f,.2f,1.75f,1.95f);}},
    // Brows
    {"Brow Flash",.8f,[](float t,Pose& p){float h=bump(t,.05f,.7f);p.brows=90*h;p.lids=15*h;}},
    {"Brow Wiggle",1.6f,[](float t,Pose& p){float h=hold(t,0,.1f,1.5f,1.6f),w=wave(t,1.25f);
        p.browL=80*h*std::max(0.f,w);p.browR=80*h*std::max(0.f,-w);}},
    {"Skeptical",2.5f,[](float t,Pose& p){float h=hold(t,.1f,.5f,1.9f,2.4f);p.browL=80*h;p.browR=-30*h;p.lidR=-25*h;p.tilt=4*h;}},
    {"Frown",2.5f,[](float t,Pose& p){float h=hold(t,.1f,.5f,1.9f,2.4f);p.furrow=90*h;p.lower=20*h;p.smile=-30*h;}},
    // Mouth
    {"Smile",2.5f,[](float t,Pose& p){float h=hold(t,.1f,.7f,1.8f,2.4f);p.smile=75*h;p.lids=-12*h;}},
    {"Big Grin",2.5f,[](float t,Pose& p){float h=hold(t,.1f,.6f,1.8f,2.4f);p.smile=100*h;p.wide=30*h;p.brows=20*h;p.lids=-18*h;}},
    {"Laugh",3.f,[](float t,Pose& p){float h=hold(t,.1f,.5f,2.4f,2.9f),beat=pulse(t,5);
        p.smile=85*h;p.open=h*(25+35*beat);p.lids=-45*h;p.nod=h*(4+3*wave(t,5));}},
    {"Talking",4.f,[](float t,Pose& p){float a=pulse(t,3.25f),b=.5f+.5f*wave(t,2.f,1.3f),c=.5f+.5f*wave(t,1.25f,.5f);
        p.open=55*a*b;p.wide=35*b*(1-a);p.pucker=40*c*(1-b);p.nod=1.5f*wave(t,.75f);}},
    {"Fast Talk",2.f,[](float t,Pose& p){float a=pulse(t,6),b=.5f+.5f*wave(t,4,1.3f),c=.5f+.5f*wave(t,2.5f,.5f);
        p.open=65*a*b;p.wide=45*b*(1-a);p.pucker=45*c*(1-b);p.nod=2*wave(t,1.5f);p.brows=12*c;}},
    {"Chew",2.4f,[](float t,Pose& p){float hz=5/2.4f;p.open=20*pulse(t,hz);p.pucker=10;p.lower=15*wave(t,hz);p.tilt=1.5f*wave(t,hz*.5f);}},
    {"Kiss",1.6f,[](float t,Pose& p){float h=hold(t,.1f,.5f,.9f,1.4f);p.pucker=100*h;p.lids=-60*h;p.brows=15*h;p.nod=-2*h;}},
    {"Yawn",4.f,[](float t,Pose& p){float h=hold(t,.2f,1.4f,2.8f,3.8f);p.open=110*h;p.lids=-80*hold(t,.6f,1.6f,2.8f,3.6f);p.brows=35*h;p.nod=6*h;}},
    // Head
    {"Nod Yes",1.8f,[](float t,Pose& p){float h=hold(t,0,.15f,1.5f,1.8f),s=std::sin(tau*.8333f*t);p.nod=-9*h*s*s;}},
    {"Shake No",1.8f,[](float t,Pose& p){p.turn=14*hold(t,0,.15f,1.5f,1.8f)*wave(t,1.6667f);}},
    {"Head Tilt",2.5f,[](float t,Pose& p){float h=hold(t,.1f,.6f,1.8f,2.4f);p.tilt=10*h;p.brows=15*h;}},
    {"Look Up",3.f,[](float t,Pose& p){float h=hold(t,.2f,1.f,2.f,2.8f);p.nod=14*h;p.gazeY=40*h;p.brows=20*h;}},
    {"Look Away",3.f,[](float t,Pose& p){float h=hold(t,.2f,.9f,2.f,2.8f);p.turn=18*h;p.gazeX=45*hold(t,.1f,.6f,1.9f,2.6f);}},
    {"Double Take",2.2f,[](float t,Pose& p){float a=hold(t,.1f,.35f,.55f,.8f),b=hold(t,1.05f,1.2f,1.7f,2.1f);
        p.turn=18*a+22*b;p.brows=60*b;p.lids=30*b;}},
    {"Head Bob",2.f,[](float t,Pose& p){p.nod=-5*pulse(t,2);p.tilt=2*wave(t,1);}},
    {"Idle Sway",6.f,[](float t,Pose& p){p.turn=3*wave(t,1/6.f);p.tilt=1.5f*wave(t,1/3.f,1);p.nod=1.5f*wave(t,.5f,.5f);}},
    // Emotion
    {"Surprise",2.2f,[](float t,Pose& p){float h=hold(t,.05f,.25f,1.5f,2.1f);p.brows=100*h;p.lids=60*h;p.open=35*h;p.nod=3*h;}},
    {"Shock",2.5f,[](float t,Pose& p){float h=hold(t,.05f,.2f,1.8f,2.4f);p.brows=100*h;p.lids=100*h;p.open=80*h;p.nod=-2*h;}},
    {"Angry",3.f,[](float t,Pose& p){float h=hold(t,.1f,.6f,2.2f,2.9f);p.furrow=100*h;p.lids=-25*h;p.smile=-40*h;p.upper=25*h;p.nod=-4*h;}},
    {"Sad",3.5f,[](float t,Pose& p){float h=hold(t,.2f,1.f,2.6f,3.4f);p.brows=20*h;p.furrow=40*h;p.smile=-70*h;p.lids=-30*h;p.nod=-8*h;p.gazeY=-30*h;}},
    {"Sleepy",5.f,[](float t,Pose& p){float d=hold(t,.5f,2.5f,3.2f,3.6f);p.lids=-85*d;p.nod=-10*d;p.brows=40*bump(t,3.3f,4.2f);}},
    {"Suspicious",3.f,[](float t,Pose& p){float h=hold(t,.1f,.5f,2.4f,2.9f);p.lids=-45*h;p.furrow=40*h;p.gazeX=60*h*wave(t,1/3.f);p.turn=-6*h;}},
    {"Flirty",3.f,[](float t,Pose& p){float h=hold(t,.1f,.6f,2.3f,2.9f);p.smile=50*h;p.browL=50*h;p.tilt=7*h;p.lidR=-100*bump(t,1.3f,1.8f);p.gazeY=-10*h;}},
    {"Thinking",4.f,[](float t,Pose& p){float h=hold(t,.2f,.9f,3.f,3.8f);p.gazeX=55*h;p.gazeY=45*h;p.pucker=30*h;p.tilt=6*h;p.furrow=25*h;}},
    {"Confused",3.f,[](float t,Pose& p){float h=hold(t,.1f,.6f,2.3f,2.9f);p.browL=70*h;p.browR=-35*h;p.furrow=30*h;p.tilt=-8*h;p.pucker=15*h;}},
    {"Sigh",3.5f,[](float t,Pose& p){float in=hold(t,.1f,1.1f,1.3f,1.6f),out=hold(t,1.4f,1.9f,2.8f,3.4f);
        p.nod=5*in-6*out;p.neck=30*in;p.brows=20*in;p.open=25*out;p.pucker=30*out;p.lids=-35*out;}},
    // Life
    {"Breathing",4.f,[](float t,Pose& p){float b=pulse(t,.25f);p.neck=18*b;p.nod=1.2f*b;p.open=4*b;}},
    {"Alive",8.f,[](float t,Pose& p){p.turn=2.5f*wave(t,.125f);p.tilt=1.2f*wave(t,.25f,1);p.nod=wave(t,.375f);
        p.neck=12*pulse(t,.25f);p.lids=-100*(bump(t,1.1f,1.45f)+bump(t,4.6f,4.9f)+bump(t,5.f,5.35f));
        p.gazeX=12*wave(t,.125f,2);p.brows=10*bump(t,2.5f,3.6f);p.smile=8*pulse(t,.125f);}},
    };
    count=int(sizeof table/sizeof table[0]);
    return table;
}
}
