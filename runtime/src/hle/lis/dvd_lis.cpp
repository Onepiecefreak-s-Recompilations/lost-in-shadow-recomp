// LiS-native registrations of the DVD completion wrappers in hle/storage/dvd.cpp (deferred async read completions,
// P17): addresses are SDWP18's, so they live here where tools/rebind-runtime.mjs does not rewrite them.
#include "abi_bridge.h"
#include "hle_stubs.h"
#include "guest_abi/cpu_context.h"

extern "C" void DVDGetDriveStatus_DrainWrapper(CpuContext* ctx);
extern "C" void DVDCancel_PendingWrapper(CpuContext* ctx);
extern "C" void DVDCancelAsync_PendingWrapper(CpuContext* ctx);
extern "C" void DVDGetCommandBlockStatus_DrainWrapper(CpuContext* ctx);

REGISTER_NATIVE_WRAPPER_AS(0x801343E0, DVDGetDriveStatus_DrainWrapper, "DVDGetDriveStatus_DrainWrapper");   // DVDGetDriveStatus
REGISTER_NATIVE_WRAPPER_AS(0x80134850, DVDCancel_PendingWrapper, "DVDCancel_PendingWrapper");               // DVDCancel
REGISTER_NATIVE_WRAPPER_AS(0x801344E0, DVDCancelAsync_PendingWrapper, "DVDCancelAsync_PendingWrapper");     // DVDCancelAsync
REGISTER_NATIVE_WRAPPER_AS(0x80134310, DVDGetCommandBlockStatus_DrainWrapper, "DVDGetCommandBlockStatus_DrainWrapper"); // DVDGetCommandBlockStatus
