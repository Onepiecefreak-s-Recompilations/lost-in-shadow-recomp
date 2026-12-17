// LiS-native VI registrations: SDWP18 functions that the MKWii runtime never replaced.
// Addresses come from projects/lis/MAP.txt (sdk_names.tsv) and are SDWP18 addresses, so tools/rebind-runtime.mjs
// leaves this directory alone.
#include "hle_stubs.h"
#include "guest_abi/cpu_context.h"

// VIGetScanMode (SDWP18 0x8013AB30), defined in hle/vi.cpp next to the VI state it reads. The game's main calls
// it right after VIInit (bl at 80006980); the translated body would read VICLK (0xCC00206C) and the display
// configuration register (0xCC002002), which the runtime does not map.
extern "C" void VIGetScanMode_HLE_8013ab30(CpuContext* ctx);
PPC_NATIVE_OVERRIDE_VOID(8013AB30, VIGetScanMode_HLE_8013ab30, (CpuContext* ctx), (ctx));
