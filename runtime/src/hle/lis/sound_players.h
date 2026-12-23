// Where this game keeps its nw4r sound players, for music_attenuation.cpp. Read in main.dol: the set-up of the player
// array and the running sound that reads the volume.
#pragma once

#include "guest_abi/guest_region.h"
#include "guest_function_imports.h"

#include <cstdint>
#include <vector>

namespace SoundPlayers {
struct Layout {
    uint32_t playerCount, playerArray; // in nw4r::snd::SoundArchivePlayer
    uint32_t playerSize, playerVolume; // nw4r::snd::SoundPlayer, float mVolume
};

inline Layout CurrentLayout() { return {0x3C, 0x40, 0x64, 0x2C}; } // 801D3390, 801BC944; the same in the US and Japanese releases

// The SoundArchivePlayer objects.
inline std::vector<uint32_t> ArchivePlayers() { return {MKW_GADDR(804013D4 /*lis*/)}; }
inline constexpr const char* kArchives[] = {"/sound/kage_Snd.brsar"};
} // namespace SoundPlayers
