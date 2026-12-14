#include "runtime_product.h"

namespace RuntimeProduct {

const Descriptor& Active() noexcept {
    static constexpr Descriptor descriptor{
        "Lost in Shadow Recomp",
    };
    return descriptor;
}

} // namespace RuntimeProduct
