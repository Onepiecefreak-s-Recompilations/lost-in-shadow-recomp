#pragma once

#include <cstdint>

// The REL modules of the user's disc as Translator.Cli rel-link pinned them in the REL region (guest_abi/rel_region.h).
// The table holds bytes of the user's own REL files (their headers), so it is defined in runtime/game/rel_modules.cpp,
// compiled per installation from generated/rel, and never in the precompiled runtime archive.
namespace LisRel {

inline constexpr uint32_t kHeaderSize = 0x4C;  // REL v3 OSModuleHeader

struct ModuleInfo {
    const char* name;
    uint32_t base;
    uint32_t imageSize;
    uint32_t bssBase;
    uint32_t bssSize;
    uint32_t prolog;
    uint32_t epilog;
    uint32_t textHash;   // FNV-1a of the first code section as rel-link linked it
    uint32_t textStart;
    uint32_t textSize;
    uint8_t header[kHeaderSize];
};

extern const ModuleInfo kModules[];
extern const uint32_t kModuleCount;

} // namespace LisRel
