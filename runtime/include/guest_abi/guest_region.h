#pragma once

// A Shadow's Recompilation is a single-region (PAL, SDWP18) build: a guest address is the address in main.dol.
//
//   MKW_GADDR(801297E0 /*mkw:801A9E84*/)       guest function or data address used by HLE code
//   MKW_GADDR_CT(801297E0 /*mkw:801A9E84*/)    same; spelled separately where a constant expression is needed
//
// The /*mkw:...*/ comment records the upstream address tools/rebind-runtime.mjs mapped it from.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace GuestRegion {

struct Facts {
    const char* gameId;
    uint32_t gameCode;
    uint32_t viTvFormat;
    uint32_t mem1ArenaLo;
    // setting.txt defaults for a new NAND
    const char* area;
    const char* model;
    const char* productCode;
    const char* video;
    const char* gameRegion;
};

// Lost in Shadow PAL ("A Shadow's Tale"): game id SDWP18 (boot.bin 0x00), game code 'SDWP' (title id
// 00010000-53445750, tmd.bin). viTvFormat is the console's video mode, which the VIInit HLE seeds into CurrTvMode
// 0x8061ACF0: always 5 (VI_EURGB60, a PAL Wii set to 60 Hz). main (80006A00) then picks the EuRGB60 render mode
// 0x803AFEB0 and SetTargetFps(60), so the 3D game (retrace wait 2) runs at 30 fps with its 60 Hz timing instead of
// 25 fps at PAL 50 Hz. Not user-configurable.
// LIS_TODO: mem1ArenaLo is not measured yet. It must come from SDWP18's OSInit (the BI2 / __ArenaLo branch) or a
// retail boot in Dolphin, never from another game. 0 = unknown; the low-memory seeds in system_bridge.cpp are wrong
// until it is filled in (STATUS.md M3).
inline constexpr Facts kFacts = {"SDWP18", 0x53445750u, 5u /* VI_EURGB60 */, 0x00000000u /* LIS_TODO */, "EUR", "RVL-001(EUR)", "LEH", "PAL", "EU"};

inline const Facts& CurrentFacts() noexcept { return kFacts; }

} // namespace GuestRegion

#define MKW_GADDR(pal) (0x##pal##u)
#define MKW_GADDR_CT(pal) (0x##pal##u)

// Port markers written by tools/rebind-runtime.mjs.
// LIS_UNBOUND: an upstream MKWii HLE registration with no SDWP18 counterpart yet. Compiles to nothing, so the
// translated SDK code at the game's address runs instead. The translator's registration regex does not match it.
#ifndef LIS_UNBOUND
#define LIS_UNBOUND(...)
#endif
// LIS_TODO: an upstream MKWii guest address with no SDWP18 counterpart yet. Many sites are namespace-scope
// constants that are evaluated during static initialization, so the marker cannot be fatal on evaluation. It
// yields a poison guest address 0xF0xxxxxx (low 24 bits of the MKWii address) in an unmapped region: the first
// load/store/call through it faults, and a crash naming 0xF0xxxxxx means "unported MKWii 0x80xxxxxx".
namespace LisTodo {
[[noreturn]] inline void Fatal(const char* what, uint32_t mkwAddress) noexcept {
    std::fprintf(stderr, "[lis] FATAL: runtime reached an unported MKWii %s 0x%08X (see projects/lis/rebind_report.md)\n",
                 what, mkwAddress);
    std::fflush(stderr);
    std::abort();
}
inline constexpr uint32_t kPoisonBase = 0xF0000000u;
template <uint32_t Mkw> constexpr uint32_t Address() noexcept { return kPoisonBase | (Mkw & 0x00FFFFFFu); }
inline bool IsPoison(uint32_t address) noexcept { return (address & 0xFF000000u) == kPoisonBase; }
}
#define LIS_TODO(kind, mkw) LIS_TODO_##kind(mkw)
#define LIS_TODO_MKW_GADDR(mkw) (::LisTodo::Address<0x##mkw##u>())
#define LIS_TODO_MKW_GADDR_CT(mkw) (::LisTodo::Address<0x##mkw##u>())

