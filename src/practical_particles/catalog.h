#pragma once
#include <string>
#include <iterator>
namespace ztfx::practical {
enum Motion { Rain, Glass, Snow, Ice, Spray, Crown, Bubble, Current, Timber, Chips, Ember, Abrasive, Leaf, Seed, Fibre, Paper, Glint, Insect, Grains, Motes, WaterForms, Flame };
enum Framing { Open, Seam, Twin, Close, Sweep, Bank, Clusters, Pulsed, Fan, Slant };
struct Look { Motion motion; const char* name; int count; float radius,tempo,wind,width; unsigned tint; Framing framing; };
#define LOOK(m,n,c,r,t,w,b,color,frame) {m,n,c,r,t,w,b,color,frame},
inline constexpr Look looks[]={
#include "looks.inl"
};
#undef LOOK
inline constexpr int waterStart = 200;
inline constexpr int flameStart = 210;
inline constexpr int lookCount = int(std::size(looks));
static_assert(lookCount == 216 && looks[waterStart].motion == WaterForms && looks[flameStart].motion == Flame);
inline constexpr const char* shelves[]={"Rain curtains","Rain on glass","Snowfall","Bouncing ice","Spray fans","Drop impacts","Rising bubbles","Water currents","Wood fragments","Mineral chips","Rising embers","Hot metal","Leaves and petals","Windborne seeds","Fibres","Paper and foil","Specular glints","Insect flight","Surface grains","Airborne motes","Water dynamics","Flames"};
inline const char* menu(){
    static const std::string labels=[]{
        std::string s;
        for(const auto& l:looks){if(!s.empty())s+='|';s+=shelves[l.motion];s+=" / ";s+=l.name;}
        return s;
    }();
    return labels.c_str();
}
}
