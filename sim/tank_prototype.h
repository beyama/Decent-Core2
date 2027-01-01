#pragma once
// Throwaway status icon comparison. Left/right changes shape, up/down
// changes supply, H toggles heating, 0 and 2 select native and double size.
namespace tankPrototype {
inline bool active=false, heating=false;
inline int shape=1, sample=0;
inline constexpr const char *shapes[]={"A  Original","B  Wave","C  Taper","D  Round"};
inline constexpr int levels[]={1550,400,150,-1};
inline constexpr const char *names[]={"1550 mL","400 mL","150 mL","unknown"};
}
