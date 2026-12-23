// LiS GX HLE that the shared GX HLE does not cover (SDWP18 addresses).
//
// GXSetDrawDone (80141D20): the SDK writes BP 0x45000002 and returns; the GPU's PE "finish" interrupt later runs
// __GXFinishInterruptHandler (80142180), which sets FinishFlag (8061AE20, r13-0x40C0), calls the draw-done callback
// (8061AE24, r13-0x40BC, set by GXSetDrawDoneCallback 80142130) and wakes FinishQueue (8061AE18). GXWaitDrawDone
// (80141DD0) loops `while (FinishFlag == 0) OSSleepThread(FinishQueue)`. No PE interrupt is emulated and the BP 0x45
// write is dropped, so the translated pair would sleep forever. Hu3D::Exec (8001A0D0) calls both halves directly
// (not on the paths checked so far: title, menus, first stage). Like the OPUC/OPUA HLE, this drains the GX work and runs
// what the interrupt would, synchronously.
#include "../gx/gx_internal.h"

#include <cstdlib>

extern "C" void GX__FinishInterruptHandler_8016ed94();
extern "C" void OS_HLE_YieldToReadyPeers(CpuContext* ctx);

namespace {
const uint32_t kGxDrawDoneCallbackAddr = MKW_GADDR(8061AE24);
}

extern "C" void GXSetDrawDone_LiS(CpuContext* ctx) {
    GX_SYNC_INLINE();
    try { Memory::Write8(kGxDrawDoneFlagAddr, 0); } catch (...) {}
    GXDrawDone();
    GX__FinishInterruptHandler_8016ed94();
    uint32_t callback = 0;
    try { callback = Memory::Read32(kGxDrawDoneCallbackAddr); } catch (...) {}
    if (callback != 0) {
        InvokeIndirectCpu(callback, ctx);
    }
    // Once-per-frame preemption point (OS_HLE_YieldToReadyPeers): gives ready threads of the same priority the turn the
    // console's sound-thread interrupts would. LIS_HLE_FRAME_YIELD=0 turns it off.
    static const bool frameYield = [] { const char* e = std::getenv("LIS_HLE_FRAME_YIELD"); return !(e && e[0] == '0'); }();
    if (frameYield) OS_HLE_YieldToReadyPeers(ctx);
}
PPC_NATIVE_OVERRIDE_VOID(80141D20, GXSetDrawDone_LiS, (CpuContext* ctx), (ctx));
