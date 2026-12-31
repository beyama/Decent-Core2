#pragma once
// Throwaway comparison on the demo overview. Left/right switches layouts,
// up/down changes the synthetic supply and H toggles heating.
namespace tankPrototype {
inline bool active=false, detailed=false, heating=false;
inline int sample=1;
inline constexpr int levels[]={1550,400,150,-1};
inline constexpr const char *names[]={"1550 mL","400 mL","150 mL","unknown"};
}
