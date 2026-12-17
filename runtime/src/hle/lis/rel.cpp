// REL modules (milestone M4): binds a module the game links to its translated code.
//
// The game's DLL loader (main.dol 80035950) reads dll/<name>.rel into a buffer from its general heap, allocates the
// bss, calls OSLink(module, bss) at 800359d4, then calls module->prolog (header +0x34). The unloader (80035a70)
// calls module->epilog (+0x38), OSUnlink(module) at 80035adc and frees both buffers. Where the buffer lands depends
// on heap state, but translated code holds absolute addresses, so tools/rel-link.mjs links every module ahead of
// time at a pinned base in the REL region (guest_abi/rel_region.h) and the translator translates it there.
//
// These wrappers move each module there: OSLink copies the loaded image to the module's pinned base, zeroes its
// pinned bss and runs the game's own OSLink (80126150) on that copy, so the SDK relocates it exactly as on hardware;
// the linked header (prolog, epilog, section table) is then copied back over the game's buffer, which is what the
// loader reads. OSUnlink (801263a0) maps the game's buffer back to the pinned copy it stands for.
#include "abi_bridge.h"
#include "guest_function_imports.h"
#include "hle_stubs.h"
#include "memory.h"
#include "runtime_log.h"
#include "guest_abi/cpu_context.h"
#include "guest_abi/rel_region.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace {

struct RelModuleInfo {
    const char* name;
    uint32_t base;
    uint32_t imageSize;
    uint32_t bssBase;
    uint32_t bssSize;
    uint32_t prolog;
    uint32_t epilog;
    uint32_t textHash;   // FNV-1a of the code section as tools/rel-link.mjs linked it
    uint32_t textStart;
    uint32_t textSize;
    uint8_t header[0x4C];
};

#include "../../../../generated/rel/rel_region.inc"

constexpr RelModuleInfo kRelModules[] = {
#include "../../../../generated/rel/rel_modules.inc"
};

static_assert(kRelLayoutRegionBase == GuestRegion::kRelRegionBase, "generated/rel was linked for another REL region");
static_assert(kRelLayoutRegionSize == GuestRegion::kRelRegionSize, "generated/rel was linked for another REL region");
static_assert(sizeof(kRelModules) / sizeof(kRelModules[0]) == kRelLayoutModuleCount, "rel_modules.inc is incomplete");

constexpr uint32_t kOSLink = 0x80126150u;     // OSLink(info, bss) = Link(info, bss, FALSE)
constexpr uint32_t kOSUnlink = 0x801263A0u;   // OSUnlink(info)
constexpr uint32_t kHeaderSize = 0x4C;        // REL v3 OSModuleHeader

std::mutex g_relMutex;
std::unordered_map<uint32_t, const RelModuleInfo*> g_linkedByGameBuffer;  // game buffer -> pinned module

// The file's header, except the queue links (0x04..0x0B) that nothing writes before OSLink anyway.
const RelModuleInfo* IdentifyModule(const uint8_t* header) {
    for (const auto& m : kRelModules) {
        if (std::memcmp(header, m.header, 4) == 0 && std::memcmp(header + 0x0C, m.header + 0x0C, kHeaderSize - 0x0C) == 0) {
            return &m;
        }
    }
    return nullptr;
}

uint32_t Fnv1a(const uint8_t* p, uint32_t n) {
    uint32_t h = 0x811C9DC5u;
    for (uint32_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 0x01000193u;
    }
    return h;
}

} // namespace

extern "C" void OSLink_Rel_Wrapper(CpuContext* ctx)
{
    const uint32_t gameBuffer = ctx->gpr[3];
    const uint32_t gameBss = ctx->gpr[4];
    const uint8_t* header = Memory::GetPointer(gameBuffer, kHeaderSize);
    const RelModuleInfo* m = header ? IdentifyModule(header) : nullptr;
    if (!m) {
        std::fprintf(stderr, "[lis] REL: OSLink(0x%08X, 0x%08X) of a module that tools/rel-link.mjs did not link; "
                             "its code is not translated\n", gameBuffer, gameBss);
        GuestFunctions::NextTranslation(kOSLink)(ctx);
        return;
    }

    uint8_t* pinned = Memory::GetPointer(m->base, m->imageSize);
    const uint8_t* loaded = Memory::GetPointer(gameBuffer, m->imageSize);
    if (!pinned || !loaded) {
        std::fprintf(stderr, "[lis] REL: %s: buffer 0x%08X or pinned base 0x%08X not mapped\n", m->name, gameBuffer, m->base);
        ctx->gpr[3] = 0;
        return;
    }
    std::memmove(pinned, loaded, m->imageSize);
    if (m->bssSize) {
        if (uint8_t* bss = Memory::GetPointer(m->bssBase, m->bssSize)) std::memset(bss, 0, m->bssSize);
    }

    ctx->gpr[3] = m->base;
    ctx->gpr[4] = m->bssSize ? m->bssBase : gameBss;
    GuestFunctions::NextTranslation(kOSLink)(ctx);
    const uint32_t ok = ctx->gpr[3];

    // The loader reads prolog / epilog (and the section table pointer, for its module dump) from its own buffer.
    std::memcpy(Memory::GetPointer(gameBuffer, kHeaderSize), Memory::GetPointer(m->base, kHeaderSize), kHeaderSize);

    uint32_t hash = 0;
    if (const uint8_t* text = Memory::GetPointer(m->textStart, m->textSize)) hash = Fnv1a(text, m->textSize);
    {
        std::lock_guard<std::mutex> lock(g_relMutex);
        g_linkedByGameBuffer[gameBuffer] = m;
    }
    std::fprintf(stderr, "[lis] milestone rel-link %s buffer=0x%08X bss=0x%08X -> pinned 0x%08X bss 0x%08X prolog 0x%08X "
                         "ok=%u relocation %s\n",
                 m->name, gameBuffer, gameBss, m->base, m->bssBase, m->prolog, ok,
                 hash == m->textHash ? "matches rel-link" : "DIFFERS from rel-link (translated code may be wrong)");
}
REGISTER_NATIVE_WRAPPER_AS(0x80126150, OSLink_Rel_Wrapper, "OSLink_Rel_Wrapper");

extern "C" void OSUnlink_Rel_Wrapper(CpuContext* ctx)
{
    const uint32_t gameBuffer = ctx->gpr[3];
    const RelModuleInfo* m = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_relMutex);
        auto it = g_linkedByGameBuffer.find(gameBuffer);
        if (it != g_linkedByGameBuffer.end()) {
            m = it->second;
            g_linkedByGameBuffer.erase(it);
        }
    }
    if (m) ctx->gpr[3] = m->base;
    GuestFunctions::NextTranslation(kOSUnlink)(ctx);
    if (m) std::fprintf(stderr, "[lis] REL: unlinked %s (buffer 0x%08X, pinned 0x%08X) ok=%u\n", m->name, gameBuffer, m->base, ctx->gpr[3]);
}
REGISTER_NATIVE_WRAPPER_AS(0x801263A0, OSUnlink_Rel_Wrapper, "OSUnlink_Rel_Wrapper");
