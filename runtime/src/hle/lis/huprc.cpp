// Hudson HuPrc cooperative processes (main.dol 8000F700-80010238) on host fibers.
//
// The game runs most of its logic as HuPrc processes: objman::Main (80031790), which starts every overlay, and the
// processes the REL modules create (ChildCreate / VSleep / End). On hardware HuPrc::Call (8000FFB0), called once per
// frame by main, does gcsetjmp(&HuPrcSchedulerJmpBuf 803F1950) and enters a process with gclongjmp(&prc->jmp) onto
// the process's own guest stack; a process yields with gcsetjmp(&prc->jmp) + gclongjmp(&scheduler, 1) (VSleep,
// Sleep, ChildWatch) or ends with gclongjmp(&scheduler, 2) (End). Translated code cannot jump back into a live
// C++ frame, so each process here runs on its own host context and those jumps become context switches:
//   - HuPrc::Call is ported natively below, statement for statement, over the guest's own HuPrcProcess structs and
//     list (vault entities/rel-modules, "How an overlay starts at boot"; Ghidra lost_in_shadow, 2026-12-16);
//   - VSleep / Sleep / ChildWatch save the process's registers and switch to the scheduler; a process resumed
//     after Kill (execMode 3) runs End, as the guest's Call does by setting jmp.lr = End before the longjmp;
//   - End stays translated (ChildKill, destructor, list unlink); only its final gclongjmp(&scheduler, 2) is caught
//     by the gclongjmp wrapper. Create and gcsetjmp stay translated (Create only snapshots the creator's registers
//     into the new process's buffer and sets jmp.lr = func, jmp.sp = pBaseSp).
// Nothing outside these functions uses gcsetjmp / gclongjmp, in main.dol or any REL module.
#include "abi_bridge.h"
#include "guest_function_imports.h"
#include "hle_stubs.h"
#include "memory.h"
#include "fiber_manager.h"
#include "host_context.h"
#include "guest_abi/cpu_context.h"
#include "guest_abi/dispatch.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace {

// main.dol addresses (r13 = 0x8061EEE0)
const uint32_t kHuPrcList = MKW_GADDR(8061A35C);          // r13-0x4B84, run list sorted by priority
const uint32_t kHuPrcCurrent = MKW_GADDR(8061A358);       // r13-0x4B88, current process / scheduler cursor
const uint32_t kHuPrcCurFunc = MKW_GADDR(8061A350);       // r13-0x4B90, Call stores jmp.lr here
const uint32_t kSchedulerJmpBuf = MKW_GADDR(803F1950);    // HuPrcSchedulerJmpBuf
const uint32_t kHuPrcEnd = MKW_GADDR(8000FE00);           // HuPrc::End
const uint32_t kHuMemDirectFree = MKW_GADDR(8000DEB0);    // HuMem::DirectFree(ptr)
const uint32_t kGcLongJmp = MKW_GADDR(8000DBF0);

// HuPrcProcess fields
constexpr uint32_t kNext = 0x00, kChild = 0x08, kHeap = 0x18, kExecMode = 0x1C, kStat = 0x1E, kSleepTime = 0x24;
constexpr uint32_t kJmpLr = 0x30, kJmpSp = 0x38;
enum : uint16_t { kModeNormal = 0, kModeSleep = 1, kModeChildWatch = 2, kModeKilled = 3 };

constexpr size_t kProcessHostStack = 1024 * 1024;

struct ProcessFiber {
    HostContext::Handle fiber = nullptr;
    uint32_t entry = 0;     // jmp.lr when the process first ran (its function, or End if killed before running)
    CpuContext regs{};      // the process's guest registers while it is not running
};

std::unordered_map<uint32_t, ProcessFiber> g_processes;
HostContext::Handle g_schedulerFiber = nullptr;   // host context running HuPrc::Call
CpuContext* g_registerFile = nullptr;             // the guest thread's register file Call runs on
uint32_t g_running = 0;                           // process whose fiber runs now (0: scheduler)
uint32_t g_yieldCode = 0;                         // what the process passed back: 1 yielded, 2 ended

void ProcessFiberEntry(void* arg) {
    const uint32_t process = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(arg));
    CpuContext* ctx = g_registerFile;
    g_currentCpuContext = ctx;
    MkwApplyHostNiMode(ctx->fpscr);
    const uint32_t entry = g_processes[process].entry;
    for (;;) {
        // gclongjmp enters with r3 = 1. A process body that returns lands on its own entry again (its prologue
        // saved LR = func in the frame at pBaseSp + 4), so the process restarts from the top.
        ctx->gpr[3] = 1;
        InvokeIndirectCpu(entry, ctx);
    }
}

// Process side: hand control back to HuPrc::Call with `code`; returns when Call runs this process again.
void YieldToScheduler(CpuContext* ctx, uint32_t code) {
    auto it = g_processes.find(g_running);
    if (it == g_processes.end() || !g_schedulerFiber) {
        std::fprintf(stderr, "[lis] HuPrc: yield (%u) outside a process (current 0x%08X)\n", code, g_running);
        std::abort();
    }
    it->second.regs = *ctx;
    g_yieldCode = code;
    Fiber::GuestFiberManager::SwitchToEngineCoroutine(g_schedulerFiber);
    // Resumed: RunProcess loaded this process's registers into the register file before switching here.
}

// After a yield returns: the guest's Call enters a killed process at End instead of returning from the yield.
void RunEndIfKilled(CpuContext* ctx, uint32_t process) {
    if (Memory::Read16(process + kExecMode) == kModeKilled) {
        InvokeIndirectCpu(kHuPrcEnd, ctx);   // End never returns: its gclongjmp(&scheduler, 2) switches away
        std::fprintf(stderr, "[lis] HuPrc: End returned for process 0x%08X\n", process);
        std::abort();
    }
}

// Scheduler side of `gclongjmp(&p->jmp, 1)`: run the process until it yields (1) or ends (2).
uint32_t RunProcess(CpuContext* ctx, uint32_t process) {
    ProcessFiber& pf = g_processes[process];
    if (!pf.fiber) {
        pf.entry = Memory::Read32(process + kJmpLr);
        pf.regs = *ctx;                                    // Create snapshotted the creator's r2 / r13-r31 anyway
        pf.regs.gpr[1] = Memory::Read32(process + kJmpSp); // pBaseSp = stack top - 8
        pf.fiber = HostContext::Create(kProcessHostStack, ProcessFiberEntry,
                                       reinterpret_cast<void*>(static_cast<uintptr_t>(process)));
        if (!pf.fiber) {
            std::fprintf(stderr, "[lis] HuPrc: could not create a host context for process 0x%08X\n", process);
            std::abort();
        }
    }
    const CpuContext schedulerRegs = *ctx;
    const uint32_t previous = g_running;
    g_schedulerFiber = HostContext::Current();
    g_registerFile = ctx;
    g_running = process;
    g_yieldCode = 0;
    *ctx = pf.regs;
    Fiber::GuestFiberManager::SwitchToEngineCoroutine(pf.fiber);
    *ctx = schedulerRegs;
    g_running = previous;
    const uint32_t code = g_yieldCode;
    if (code == 2) {
        HostContext::Destroy(pf.fiber);
        g_processes.erase(process);
    }
    return code;
}

} // namespace

// HuPrc::Call(int ticks), 8000FFB0 (once per frame from main).
extern "C" void HuPrc_Call_HLE(CpuContext* ctx)
{
    const int32_t ticks = static_cast<int32_t>(ctx->gpr[3]);
    uint32_t current = Memory::Read32(kHuPrcList);
    Memory::Write32(kHuPrcCurrent, current);
    uint32_t ret = 0;   // gcsetjmp(&HuPrcSchedulerJmpBuf): 0 on the first pass
    for (;;) {
        if (ret == 2) {
            ctx->gpr[3] = Memory::Read32(current + kHeap);
            InvokeIndirectCpu(kHuMemDirectFree, ctx);
        }
        if (ret == 1 || ret == 2) {
            const uint32_t heap = Memory::Read32(current + kHeap);
            if (Memory::Read8(heap + 4) != 0xA5) {
                std::fprintf(stderr, "[lis] HuPrc: stack overlap error.(process pointer %x)\n", current);
                std::abort();   // the guest prints this and spins forever
            }
            current = Memory::Read32(current + kNext);   // read after the free, as the guest does
            Memory::Write32(kHuPrcCurrent, current);
        }
        const uint32_t p = current;
        if (p == 0) {
            ctx->gpr[3] = 0;
            return;
        }
        Memory::Write32(kHuPrcCurFunc, Memory::Read32(p + kJmpLr));
        const uint16_t mode = Memory::Read16(p + kExecMode);
        if ((Memory::Read16(p + kStat) & 3) != 0 && mode != kModeKilled) {
            ret = 1;
            continue;
        }
        switch (mode) {
        case kModeSleep: {
            int32_t sleep = static_cast<int32_t>(Memory::Read32(p + kSleepTime));
            if (sleep > 0) {
                sleep -= ticks;
                Memory::Write32(p + kSleepTime, static_cast<uint32_t>(sleep));
                if (sleep <= 0) {
                    Memory::Write32(p + kSleepTime, 0);
                    Memory::Write16(p + kExecMode, kModeNormal);
                }
            }
            ret = 1;
            break;
        }
        case kModeChildWatch:
            if (Memory::Read32(p + kChild) != 0) {
                ret = 1;
            } else {
                Memory::Write16(p + kExecMode, kModeNormal);
                ret = 0;   // dispatch the same process again now
            }
            break;
        case kModeKilled:
            Memory::Write32(p + kJmpLr, kHuPrcEnd);
            [[fallthrough]];
        case kModeNormal:
            ret = RunProcess(ctx, p);
            break;
        default:
            break;   // ret unchanged
        }
    }
}
REGISTER_NATIVE_REPLACEMENT_AS(0x8000FFB0, HuPrc_Call_HLE, "HuPrc_Call_HLE");

// HuPrc::VSleep(void), 8000FF40: yield until the next frame.
extern "C" void HuPrc_VSleep_HLE(CpuContext* ctx)
{
    const uint32_t p = Memory::Read32(kHuPrcCurrent);
    YieldToScheduler(ctx, 1);
    RunEndIfKilled(ctx, p);
}
REGISTER_NATIVE_REPLACEMENT_AS(0x8000FF40, HuPrc_VSleep_HLE, "HuPrc_VSleep_HLE");

// HuPrc::Sleep(int frames), 8000FEE0: frames < 0 sleeps until Wakeup / Kill.
extern "C" void HuPrc_Sleep_HLE(CpuContext* ctx)
{
    const int32_t frames = static_cast<int32_t>(ctx->gpr[3]);
    const uint32_t p = Memory::Read32(kHuPrcCurrent);
    if (frames != 0 && Memory::Read16(p + kExecMode) != kModeKilled) {
        Memory::Write16(p + kExecMode, kModeSleep);
        Memory::Write32(p + kSleepTime, static_cast<uint32_t>(frames));
    }
    YieldToScheduler(ctx, 1);
    RunEndIfKilled(ctx, p);
}
REGISTER_NATIVE_REPLACEMENT_AS(0x8000FEE0, HuPrc_Sleep_HLE, "HuPrc_Sleep_HLE");

// HuPrc::ChildWatch(void), 8000FA30: wait until every child has ended.
extern "C" void HuPrc_ChildWatch_HLE(CpuContext* ctx)
{
    const uint32_t p = Memory::Read32(kHuPrcCurrent);
    if (Memory::Read32(p + kChild) != 0) {
        Memory::Write16(p + kExecMode, kModeChildWatch);   // unconditional, as in the guest (overwrites KILLED)
        YieldToScheduler(ctx, 1);
        RunEndIfKilled(ctx, p);
    }
}
REGISTER_NATIVE_REPLACEMENT_AS(0x8000FA30, HuPrc_ChildWatch_HLE, "HuPrc_ChildWatch_HLE");

// gclongjmp(buf, v), 8000DBF0: only HuPrc::End reaches it now, with (&HuPrcSchedulerJmpBuf, 2).
extern "C" void gclongjmp_HuPrc_Wrapper(CpuContext* ctx)
{
    if (ctx->gpr[3] == kSchedulerJmpBuf && g_running != 0) {
        const uint32_t code = ctx->gpr[4] ? ctx->gpr[4] : 1;
        YieldToScheduler(ctx, code);
        std::fprintf(stderr, "[lis] HuPrc: process 0x%08X resumed after gclongjmp(scheduler, %u)\n", g_running, code);
        std::abort();
    }
    std::fprintf(stderr, "[lis] HuPrc: gclongjmp(0x%08X, %u) outside the HuPrc pattern\n", ctx->gpr[3], ctx->gpr[4]);
    GuestFunctions::NextTranslation(kGcLongJmp)(ctx);
}
REGISTER_NATIVE_WRAPPER_AS(0x8000DBF0, gclongjmp_HuPrc_Wrapper, "gclongjmp_HuPrc_Wrapper");
