#include "runtime_product.h"

namespace RuntimeProduct {

const Descriptor& Active() noexcept {
    static constexpr Descriptor descriptor{
        "A Shadow's Recompilation",
    };
    return descriptor;
}

} // namespace RuntimeProduct
