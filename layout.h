#pragma once
#include <windows.h>
struct Layout {
    DWORD stamp,tick,playerIndex,players,peds,vehicles,skinPlugin,activeCam,cameras,view,area;
};
// Same PE identities as ILUtils. FindPlayerPed, pool loops and the RenderWare
// hierarchy getter differ between builds. Entity offsets and strides are shared.
inline constexpr Layout jpLayout{0x40758bc6,0xa0a8a8,0xa0db0b,0x947d30,0x97c2b4,0xa0cdf4,0x7870bc,0x7e1706,0x7e1818,0x7e1eb0,0x975818};
inline constexpr Layout intlLayout{0x504d6947,0xa0d898,0xa10afb,0x94ad28,0x97f2ac,0xa0fde4,0x78a0b4,0x7e46fe,0x7e4810,0x7e4ea8,0x978810};
constexpr const Layout* layoutFor(DWORD stamp){
    return stamp==jpLayout.stamp ? &jpLayout : stamp==intlLayout.stamp ? &intlLayout : nullptr;
}
