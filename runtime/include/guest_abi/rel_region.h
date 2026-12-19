#pragma once

#include <cstdint>

// The recompilation's REL region: guest memory directly above the 24 MiB of MEM1 that the game is told about, where
// Translator.Cli rel-link pins every REL module (build.ps1 -Stage map passes these values; generated/rel/rel_region.inc
// repeats them and hle/lis/rel.cpp checks that both agree). The game never allocates here: the OSLink HLE copies a
// module the game loaded into its pinned slot so the translated module code finds its data at the addresses it was
// translated for.
namespace GuestRegion {
inline constexpr uint32_t kRelRegionBase = 0x81800000u;
inline constexpr uint32_t kRelRegionSize = 0x00400000u;
} // namespace GuestRegion
