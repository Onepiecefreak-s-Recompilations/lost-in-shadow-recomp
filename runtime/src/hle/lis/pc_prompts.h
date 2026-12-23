// Button prompts for Lost in Shadow (pc_prompts.cpp).
#pragma once
#include <cstdint>
#include <string_view>

namespace LisPcPrompts {
// Puts the bound buttons into the pictures and layout fields of a decoded U8 archive of `pack` ("data/lyt_tutori.bin").
void PatchArchive(std::string_view pack, uint32_t addr, uint32_t size);
// Once per retrace: draws every picture in memory again when a binding or the device changed.
void Update();
}
