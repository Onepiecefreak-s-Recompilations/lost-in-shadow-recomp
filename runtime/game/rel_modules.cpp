// The REL module table (hle/lis/rel_modules.h), built from generated/rel, which Translator.Cli rel-link writes from
// the user's own files/dll (tools/build.ps1 -Stage map; launcher/LocalBuild.ps1 and local-build.sh in an
// installation). Kept out of the runtime library because the rows carry bytes of the user's REL files.
#include "hle/lis/rel_modules.h"
#include "guest_abi/rel_region.h"

namespace LisRel {

#include "generated/rel/rel_region.inc"

extern const ModuleInfo kModules[] = {
#include "generated/rel/rel_modules.inc"
};
extern const uint32_t kModuleCount = sizeof(kModules) / sizeof(kModules[0]);

static_assert(kRelLayoutRegionBase == GuestRegion::kRelRegionBase, "generated/rel was linked for another REL region");
static_assert(kRelLayoutRegionSize == GuestRegion::kRelRegionSize, "generated/rel was linked for another REL region");
static_assert(sizeof(kModules) / sizeof(kModules[0]) == kRelLayoutModuleCount, "rel_modules.inc is incomplete");

} // namespace LisRel
