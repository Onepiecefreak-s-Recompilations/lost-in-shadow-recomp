#pragma once

// LIS supports several releases of the game (one projects/<id>/recomp.yml each). The runtime sources name every
// guest address by its address in the CANONICAL release, PAL SDWP18 (projects/lis). A build for another release
// translates that release's main.dol and maps each canonical address to the release's own address through the
// release's address map (projects/<id>/address_map.tsv, emitted by the translator into generated/RuntimeConfig.h and
// published by runtime/game/runtime_config_values.cpp). The PAL build has no map: every address is itself.
//
//   MKW_GADDR(801297E0 /*mkw:801A9E84*/)       guest function or data address used by HLE code (canonical PAL)
//   MKW_GADDR_CT(801297E0 /*mkw:801A9E84*/)    the canonical PAL address as a constant expression. Only for tables
//                                              that are mapped later with GuestRegion::Map; never dereference it.
//
// The /*mkw:...*/ comment records the upstream address tools/rebind-runtime.mjs mapped it from; /*lis*/ marks an address
// that is SDWP18's own, which that tool must leave alone.
//
// Registrations (PPC_NATIVE_OVERRIDE, REGISTER_NATIVE_*) take canonical addresses too; AbiTrampoline maps them, and a
// native whose function has no counterpart in the running release is not registered (the translated code runs).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Per installation (runtime/game/runtime_config_values.cpp, from generated/RuntimeConfig.h). Constant-initialized,
// so they are valid while static registrations run.
namespace GuestRelease {
extern const char* const kGameId;                 // boot.bin game id of the translated release, e.g. "SDWP18"
extern const uint32_t kDiscRevision;              // disc header revision byte (recomp.yml project.disc_revision)
extern const uint32_t kAddressCount;              // rows of the canonical -> release map (0 for the canonical release)
extern const uint32_t* const kCanonicalAddresses; // ascending canonical (PAL) addresses
extern const uint32_t* const kReleaseAddresses;   // the release address of each row
// recomp.yml runtime.disabled_features: runtime features this release does not have (LIS_RELEASE_FEATURE). The
// translator drops the registrations of a file gated on one of them, so both sides agree on every native.
extern const uint32_t kDisabledFeatureCount;
extern const char* const* const kDisabledFeatures;
} // namespace GuestRelease

namespace GuestRegion {

struct Facts {
    const char* gameId;
    uint32_t discRevision;  // disc header byte 7 (the disc revision); releases sharing a game id differ by it
    uint32_t gameCode;
    uint32_t viTvFormat;
    uint32_t mem1ArenaLo;
    // setting.txt defaults for a new NAND
    const char* area;
    const char* model;
    const char* productCode;
    const char* video;
    const char* gameRegion;
    // DOL layout the runtime needs besides mapped addresses
    uint32_t ctorsStart;   // .ctors section (__init_cpp walks it; the runtime must not construct the DOL's statics again)
    uint32_t bssEnd;       // end of main.dol's bss (DOL header 0xD8 + 0xDC)
    uint32_t discMakerId;  // low-memory 0x80000004: boot.bin bytes 4..7 as the apploader leaves them (maker "18", disc 0)
    // SDK and game differences the HLE follows
    uint32_t titleIosVersion; // low memory 0x80003140 / 0x80003188: the IOS the disc TMD names (major << 16 | revision)
};

// The canonical release, PAL SDWP18 ("A Shadow's Tale"): game code 'SDWP' (title id 00010000-53445750, tmd.bin).
// viTvFormat is the console's video mode, which the VIInit HLE seeds into CurrTvMode 0x8061ACF0: always 5 (VI_EURGB60,
// a PAL Wii set to 60 Hz). main (80006A00) then picks the EuRGB60 render mode 0x803AFEB0 and SetTargetFps(60), so the 3D
// game (retrace wait 2) runs at 30 fps with its 60 Hz timing instead of 25 fps at PAL 50 Hz. Not user-configurable.
// .ctors is DOL data section 2; __start -> __init_user 8012D6F0 -> __init_cpp 8012D710 walks it.
// All three TMDs name IOS56 (0x0000000100000038); the revision half is not filled in, OSInit compares only the major.
// LIS_TODO: mem1ArenaLo is not measured (0 = unknown) for any release.
inline constexpr Facts kPal = {"SDWP18", 0u, 0x53445750u, 5u /* VI_EURGB60 */, 0u, "EUR", "RVL-001(EUR)", "LEH", "PAL", "EU",
                               0x802FE280u, 0x8061EF60u, 0x31380000u, 0x00380000u};
// NTSC-U SDWE18 disc revision 1 ("Lost in Shadow"): bss 0x803C1800 + 0x23B360. Only the disc header carries the
// revision; the DATA partition's boot.bin says 0, and that is what the apploader leaves in low memory.
inline constexpr Facts kUsRev1 = {"SDWE18", 1u, 0x53445745u, 0u /* VI_NTSC */, 0u, "USA", "RVL-001(USA)", "LU", "NTSC", "US",
                                  0x802FE120u, 0x805FCB60u, 0x31380000u, 0x00380000u};
// NTSC-J SDWJ18 ("Kage no Tou"): bss 0x8039FC00 + 0x23B340.
inline constexpr Facts kJp = {"SDWJ18", 0u, 0x5344574Au, 0u /* VI_NTSC */, 0u, "JPN", "RVL-001(JPN)", "LJH", "NTSC", "JP",
                              0x802FE7C0u, 0x805DAF40u, 0x31380000u, 0x00380000u};
inline constexpr const Facts* kReleases[] = {&kPal, &kUsRev1, &kJp};

// The canonical layout: the range of main.dol (code, data, bss) whose addresses differ between releases. Low memory
// (0x80000000-0x80003FFF), the arenas, MEM2 and hardware registers are the same in every release.
inline constexpr uint32_t kCanonicalDolStart = 0x80004000u;
inline constexpr uint32_t kCanonicalDolEnd = kPal.bssEnd;

[[noreturn]] inline void FatalUnknownRelease() noexcept {
    std::fprintf(stderr, "[lis] FATAL: this build was translated for release '%s' revision %u, which the runtime does not know\n",
                 GuestRelease::kGameId ? GuestRelease::kGameId : "(null)", static_cast<unsigned>(GuestRelease::kDiscRevision));
    std::fflush(stderr);
    std::abort();
}

inline const Facts& CurrentFacts() noexcept {
    static const Facts* const facts = [] {
        for (const Facts* candidate : kReleases) {
            if (GuestRelease::kGameId && std::strcmp(candidate->gameId, GuestRelease::kGameId) == 0 &&
                candidate->discRevision == GuestRelease::kDiscRevision) {
                return candidate;
            }
        }
        FatalUnknownRelease();
    }();
    return *facts;
}

inline bool IsCanonicalRelease() noexcept { return GuestRelease::kAddressCount == 0; }

// The poison returned for a canonical address with no counterpart in this release: 0xF1xxxxxx (low 24 bits of the
// canonical address) in an unmapped region, so the first access through it faults and names the address.
inline constexpr uint32_t kUnmappedPoisonBase = 0xF1000000u;
inline bool IsUnmappedPoison(uint32_t address) noexcept { return (address & 0xFF000000u) == kUnmappedPoisonBase; }

// The release's address for canonical address `pal`, or 0 when the release has no counterpart.
inline uint32_t TryMap(uint32_t pal) noexcept {
    if (IsCanonicalRelease() || pal < kCanonicalDolStart || pal >= kCanonicalDolEnd) return pal;
    const uint32_t* first = GuestRelease::kCanonicalAddresses;
    size_t count = GuestRelease::kAddressCount;
    while (count > 0) {  // lower_bound
        const size_t half = count / 2;
        if (first[half] < pal) {
            first += half + 1;
            count -= half + 1;
        } else {
            count = half;
        }
    }
    const size_t index = static_cast<size_t>(first - GuestRelease::kCanonicalAddresses);
    if (index < GuestRelease::kAddressCount && *first == pal) return GuestRelease::kReleaseAddresses[index];
    return 0;
}

// The release's address for canonical address `pal`; the poison 0xF1xxxxxx (reported once) when there is none.
inline uint32_t Map(uint32_t pal) noexcept {
    if (const uint32_t mapped = TryMap(pal)) return mapped;
    std::fprintf(stderr, "[lis] release %s has no counterpart of canonical (PAL) address 0x%08X; see address_map.tsv\n",
                 CurrentFacts().gameId, pal);
    return kUnmappedPoisonBase | (pal & 0x00FFFFFFu);
}

// The canonical (PAL) address of release address `address`, or 0. For diagnostics and tables keyed by PAL address.
inline uint32_t TryUnmap(uint32_t address) noexcept {
    if (IsCanonicalRelease()) return address;
    for (uint32_t i = 0; i < GuestRelease::kAddressCount; ++i) {
        if (GuestRelease::kReleaseAddresses[i] == address) return GuestRelease::kCanonicalAddresses[i];
    }
    return 0;
}

// The release address to register a native at, given its canonical address: 0 (do not register; the release's
// translated code runs) when the release has no counterpart or `enabled` (the registering file's LIS_NATIVE_GATE) is
// false. Only wrappers and _AS registrations may be gated: a PPC_NATIVE_OVERRIDE excludes the base translation in
// the translator, so gating one off would leave its address without code.
inline uint32_t NativeAddress(uint32_t pal, bool enabled) noexcept { return enabled ? TryMap(pal) : 0u; }

// Whether the running release has the runtime feature `name` (not listed in recomp.yml runtime.disabled_features).
// Features:
//   (none yet: every PC addition runs on all three releases)
inline bool ReleaseHasFeature(const char* name) noexcept {
    for (uint32_t i = 0; i < GuestRelease::kDisabledFeatureCount; ++i) {
        if (std::strcmp(GuestRelease::kDisabledFeatures[i], name) == 0) return false;
    }
    return true;
}

// Mapped once per address and process.
template <uint32_t Pal>
inline uint32_t MappedAddress() noexcept {
    static const uint32_t mapped = Map(Pal);
    return mapped;
}

} // namespace GuestRegion

#define MKW_GADDR(pal) (::GuestRegion::MappedAddress<0x##pal##u>())

// A runtime feature of the release (GuestRegion::ReleaseHasFeature). A file gated on one writes
//   #define LIS_NATIVE_GATE LIS_RELEASE_FEATURE(name)
// in exactly this spelling: the translator reads it to drop the file's registrations for a release without `name`.
#define LIS_RELEASE_FEATURE(name) (::GuestRegion::ReleaseHasFeature(#name))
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

