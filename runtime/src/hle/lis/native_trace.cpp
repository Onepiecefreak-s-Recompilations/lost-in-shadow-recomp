// Native-call site histogram (port of the OPUC recompilations' milestones.cpp): LIS_TRACE_NATIVE=1 counts every call into
// native HLE by its guest call site (LR) and prints the five hottest sites once per second. Racy by design: diagnostics only.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {
constexpr uint32_t kSites = 4096;
uint32_t g_siteLr[kSites];
uint32_t g_siteHits[kSites];

void PrintHotSites() {
    uint32_t lr[kSites], hits[kSites];
    for (uint32_t i = 0; i < kSites; ++i) { lr[i] = g_siteLr[i]; hits[i] = g_siteHits[i]; g_siteHits[i] = 0; }
    for (int k = 0; k < 5; ++k) {
        uint32_t best = 0;
        for (uint32_t i = 1; i < kSites; ++i) if (hits[i] > hits[best]) best = i;
        if (hits[best] == 0) break;
        std::fprintf(stderr, "[lis]   native site lr=0x%08X calls=%u\n", lr[best], hits[best]);
        hits[best] = 0;
    }
}

bool StartTrace() {
    const char* trace = std::getenv("LIS_TRACE_NATIVE");
    if (!trace || trace[0] != '1') return false;
    std::thread([] {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            PrintHotSites();
            std::fflush(stderr);
        }
    }).detach();
    return true;
}
} // namespace

extern "C" bool g_lisTraceNative = StartTrace();

extern "C" void LisNativeHit(uint32_t lr) {
    const uint32_t i = (lr >> 2) & (kSites - 1);
    g_siteLr[i] = lr;
    ++g_siteHits[i];
}
