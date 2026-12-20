// PC keyboard / mouse prompts for Lost in Shadow (pc_prompts.cpp).
#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

namespace LisPcPrompts {
bool HasTextRules(std::string_view pack);
// Patch pictures and layout fields inside a decoded U8 archive of `pack` ("data/lyt_tutori.bin") in place.
void PatchArchive(std::string_view pack, uint32_t addr, uint32_t size);
// The bank's text with the PC wording, or empty when nothing changes.
std::vector<uint8_t> RewriteBank(std::string_view pack, const uint8_t* bank, uint32_t size);
}
