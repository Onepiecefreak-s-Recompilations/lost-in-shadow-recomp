#pragma once

#include "input_mapping.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Lost in Shadow's actions, and the Wii Remote and Nunchuk input they make (docs/pc-controls-proposal.md).
namespace LisControls {

enum Act : uint8_t {
    MoveUp, MoveDown, MoveLeft, MoveRight, PointerUp, PointerDown, PointerLeft, PointerRight,
    Jump, Grab, SecondGrab, TurnLeft, TurnRight, Pause, ButtonC, Button1, Button2, ButtonMinus,
    MenuConfirm, MenuBack, MenuUp, MenuDown, Back, DpadUp, DpadDown, DpadLeft, DpadRight, Home,
    kActCount
};

enum class Scene : uint8_t { Boot, Title, Menu, Game, GameMessage, PauseMain, PauseSub };

struct Sample {
    uint32_t hold = 0;            // KPAD buttons
    float sx = 0, sy = 0;         // Nunchuk stick
    float px = 0, py = 0;         // how far the pointer stick is pushed
    bool mouseMoved = false;
};
// One retrace. script: inputs a test script holds.
Sample Read(Scene scene, std::span<const InputMapping::HostInput> script);

// What a prompt shows: the inputs bound to "jump", "grab", "grab2", "pause", "c", "1", "2", "minus", "confirm", "move",
// "up", "down", "left", "right" (turn the rotation device), "turn" (both). A stick that does all four directions is one input.
struct PromptInput {
    InputMapping::HostInput input;
    bool wholeStick = false;
};
std::vector<PromptInput> Prompt(std::string_view name, std::string_view device);
// True while the keyboard and mouse have the first default input on every action of the list.
bool OnFirstDefaults(std::initializer_list<Act> acts);

} // namespace LisControls
