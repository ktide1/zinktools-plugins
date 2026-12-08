#pragma once
#include <algorithm>
#include <string>
namespace iplib {
enum class Motion { Original, Jet, Plume, Helix, Arc, Rain, Cone, Fountain, Wave, Ribbon, Vortex, Drift, Blast, Bloom, Orbit, Fork, Branch, Dual, Swarm };
enum class Stamp { Original, Orb, Needle, Cinder, Flame, Ember, Smoke, Drop, Bubble, Ripple, Shard, Crystal, Diamond, Flake, Rock, Grain, Debris, Crescent, Feather, Seed, Leaf, Petal, Wings, Rune, Ring, Hex, Star, Chip, Confetti, Heart, Lantern, Zap, Artwork };
struct Recipe {
    const char* family;const char* name;Motion motion;Stamp stamp;unsigned dark,light;
    float radius,spread,speed,births,direction;
};
#define IP_RECIPE(f,n,m,s,a,b,r,w,v,c,d) {f,n,Motion::m,Stamp::s,a,b,r,w,float(v),c,d},
inline constexpr Recipe recipes[]={
#include "library.inc"
};
#undef IP_RECIPE
constexpr int classicCount=6,bankSize=10,count=classicCount+sizeof(recipes)/sizeof(recipes[0]);
static_assert(count==136);
inline const Recipe* recipe(int id){return id>classicCount && id<=count?&recipes[id-classicCount-1]:nullptr;}
inline const char* menu(){
    static const std::string labels=[]{
        std::string s="Arc Portal|Forge Sparks|Circuit Break|Star Shells|Nebula Current|Lens Cinders";
        for(auto& p:recipes){s+="|";s+=p.family;s+=" - ";s+=p.name;}return s;
    }();
    return labels.c_str();
}
inline constexpr const char* motionMenu="Preset|Jet|Plume|Helix|Arc|Rain|Cone|Fountain|Wave|Ribbon|Vortex|Drift|Blast|Bloom|Orbit|Fork|Branch|Dual|Swarm";
inline constexpr const char* stampMenu="Preset|Orb|Needle|Cinder|Flame|Ember|Smoke|Drop|Bubble|Ripple|Shard|Crystal|Diamond|Flake|Rock|Grain|Debris|Crescent|Feather|Seed|Leaf|Petal|Wings|Rune|Ring|Hex|Star|Chip|Confetti|Heart|Lantern|Zap|Layer artwork";
} // namespace iplib
