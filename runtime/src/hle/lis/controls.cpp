// controls.cpp - Lost in Shadow's actions (see controls.h).
#include "controls.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
using namespace InputMapping;

constexpr const char *kMoveGroup = "Movement and pointer", *kGameGroup = "Game", *kMenuGroup = "Menus";
constexpr int LX = SDL_GAMEPAD_AXIS_LEFTX, LY = SDL_GAMEPAD_AXIS_LEFTY, RX = SDL_GAMEPAD_AXIS_RIGHTX, RY = SDL_GAMEPAD_AXIS_RIGHTY;

// In the order of LisControls::Act. The keyboard and mouse layout is the one approved on 2026-12-20. The gamepad layout: the
// bottom button jumps, the left one or the right trigger grabs and strikes (so the thumb can stay on the pointer stick),
// the left trigger is the second grab, the shoulders turn the rotation device.
constexpr ActionInfo kActions[] = {
    {"Move up / climb", "move_up", kMoveGroup, Scope::Always, {Key(SDL_SCANCODE_W)}, {Axis(LY, true)}},
    {"Move down / crawl", "move_down", kMoveGroup, Scope::Always, {Key(SDL_SCANCODE_S)}, {Axis(LY)}},
    {"Move left", "move_left", kMoveGroup, Scope::Always, {Key(SDL_SCANCODE_A)}, {Axis(LX, true)}},
    {"Move right", "move_right", kMoveGroup, Scope::Always, {Key(SDL_SCANCODE_D)}, {Axis(LX)}},
    {"Pointer up", "pointer_up", kMoveGroup, Scope::Always, {}, {Axis(RY, true)}},
    {"Pointer down", "pointer_down", kMoveGroup, Scope::Always, {}, {Axis(RY)}},
    {"Pointer left", "pointer_left", kMoveGroup, Scope::Always, {}, {Axis(RX, true)}},
    {"Pointer right", "pointer_right", kMoveGroup, Scope::Always, {}, {Axis(RX)}},
    {"Jump (A)", "jump", kGameGroup, Scope::Always, {Key(SDL_SCANCODE_SPACE), Key(SDL_SCANCODE_RETURN)}, {Button(SDL_GAMEPAD_BUTTON_SOUTH)}},
    {"Grab / attack / search (B)", "grab", kGameGroup, Scope::Field, {Mouse(SDL_BUTTON_LEFT), Key(SDL_SCANCODE_F)}, {Button(SDL_GAMEPAD_BUTTON_WEST), Axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)}},
    {"Second grab (Z)", "second_grab", kGameGroup, Scope::Always, {Mouse(SDL_BUTTON_RIGHT), Key(SDL_SCANCODE_LCTRL)}, {Axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER)}},
    {"Turn left", "turn_left", kGameGroup, Scope::Field, {Key(SDL_SCANCODE_Q)}, {Button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)}},
    {"Turn right", "turn_right", kGameGroup, Scope::Field, {Key(SDL_SCANCODE_E)}, {Button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)}},
    {"Pause menu (+)", "pause", kGameGroup, Scope::Field, {Key(SDL_SCANCODE_ESCAPE)}, {Button(SDL_GAMEPAD_BUTTON_START)}},
    {"C button", "c", kGameGroup, Scope::Always, {Key(SDL_SCANCODE_LSHIFT)}, {Button(SDL_GAMEPAD_BUTTON_NORTH)}},
    {"1 button", "one", kGameGroup, Scope::Always, {Key(SDL_SCANCODE_1)}, {}},
    {"2 button", "two", kGameGroup, Scope::Always, {Key(SDL_SCANCODE_2)}, {}},
    {"- button", "minus", kGameGroup, Scope::Always, {Key(SDL_SCANCODE_MINUS), Key(SDL_SCANCODE_KP_MINUS)}, {Button(SDL_GAMEPAD_BUTTON_BACK)}},
    {"Confirm", "menu_confirm", kMenuGroup, Scope::Menu, {Mouse(SDL_BUTTON_LEFT), Key(SDL_SCANCODE_KP_ENTER)}, {Button(SDL_GAMEPAD_BUTTON_SOUTH)}},
    {"Back / close", "menu_back", kMenuGroup, Scope::Menu, {Mouse(SDL_BUTTON_RIGHT), Key(SDL_SCANCODE_ESCAPE)}, {Button(SDL_GAMEPAD_BUTTON_EAST), Button(SDL_GAMEPAD_BUTTON_START)}},
    {"Scroll up", "menu_up", kMenuGroup, Scope::Menu, {Wheel(Up)}, {}},
    {"Scroll down", "menu_down", kMenuGroup, Scope::Menu, {Wheel(Down)}, {}},
    {"B button", "back", kMenuGroup, Scope::Always, {Key(SDL_SCANCODE_BACKSPACE)}, {}},
    {"D-pad up", "dpad_up", kMenuGroup, Scope::Always, {Key(SDL_SCANCODE_UP)}, {Button(SDL_GAMEPAD_BUTTON_DPAD_UP)}},
    {"D-pad down", "dpad_down", kMenuGroup, Scope::Always, {Key(SDL_SCANCODE_DOWN)}, {Button(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}},
    {"D-pad left", "dpad_left", kMenuGroup, Scope::Always, {Key(SDL_SCANCODE_LEFT)}, {Button(SDL_GAMEPAD_BUTTON_DPAD_LEFT)}},
    {"D-pad right", "dpad_right", kMenuGroup, Scope::Always, {Key(SDL_SCANCODE_RIGHT)}, {Button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)}},
    {"HOME Menu", "home", kMenuGroup, Scope::Always, {}, {Button(SDL_GAMEPAD_BUTTON_GUIDE)}},
};
static_assert(std::size(kActions) == LisControls::kActCount);
} // namespace

namespace InputMapping {

std::span<const ActionInfo> Actions() { return kActions; }

void AdjustPadDefaults(std::string_view style, std::vector<Slots>& bindings)
{
    using namespace LisControls;
    const auto set = [&](Act act, HostInput first, HostInput second = {}) { bindings[act] = {first, second}; };
    if (style.starts_with("switch")) {
        // Nintendo's own menus confirm with A on the right and go back with B at the bottom.
        set(MenuConfirm, Button(SDL_GAMEPAD_BUTTON_EAST));
        set(MenuBack, Button(SDL_GAMEPAD_BUTTON_SOUTH), Button(SDL_GAMEPAD_BUTTON_START));
    }
    if (style == "gc") {
        // B grabs, as on the Wii; one shoulder button (Z), so the D-pad alone turns the rotation device.
        set(MenuBack, Button(SDL_GAMEPAD_BUTTON_WEST), Button(SDL_GAMEPAD_BUTTON_START));
        set(TurnLeft, Button(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
        set(TurnRight, Button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
        set(SecondGrab, Axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), Button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
        for (const Act act : {ButtonMinus, Home}) set(act, {});
    }
    if (style == "switchleft" || style == "switchright") {
        // One Joy-Con held sideways: SL and SR turn, its own shoulder buttons grab. It has no second stick for the pointer.
        const bool left = style == "switchleft";
        set(MenuConfirm, Button(SDL_GAMEPAD_BUTTON_SOUTH));
        set(MenuBack, Button(SDL_GAMEPAD_BUTTON_EAST), Button(SDL_GAMEPAD_BUTTON_START));
        set(Grab, Button(SDL_GAMEPAD_BUTTON_WEST), Button(left ? SDL_GAMEPAD_BUTTON_LEFT_PADDLE1 : SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1));
        set(SecondGrab, Button(SDL_GAMEPAD_BUTTON_EAST), Button(left ? SDL_GAMEPAD_BUTTON_LEFT_PADDLE2 : SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2));
        for (const Act act : {PointerUp, PointerDown, PointerLeft, PointerRight, ButtonMinus, DpadUp, DpadDown, DpadLeft, DpadRight}) set(act, {});
    }
}

} // namespace InputMapping

namespace LisControls {
namespace {
constexpr uint32_t kLeft = 0x0001, kRight = 0x0002, kDown = 0x0004, kUp = 0x0008, kPlus = 0x0010;
constexpr uint32_t k2 = 0x0100, k1 = 0x0200, kB = 0x0400, kA = 0x0800, kMinus = 0x1000, kZ = 0x2000, kC = 0x4000, kHome = 0x8000;
} // namespace

Sample Read(Scene scene, std::span<const HostInput> script)
{
    // A message window takes the menu meaning of an input: the left mouse button goes on instead of grabbing.
    const auto a = Frame(scene == Scene::Game ? Scope::Field : Scope::Menu, script);
    const auto held = [&](Act act) { return a[act].held; };
    Sample s;
    const MouseMotion mouse = TakeMouseMotion();
    s.mouseMoved = mouse.dx != 0 || mouse.dy != 0;
    s.sx = a[MoveRight].value - a[MoveLeft].value;
    s.sy = a[MoveUp].value - a[MoveDown].value;
    s.px = a[PointerRight].value - a[PointerLeft].value;
    s.py = a[PointerDown].value - a[PointerUp].value;
    const bool confirm = held(MenuConfirm) || held(Jump), any = std::any_of(a.begin(), a.end(), [](const ActionState& s) { return s.held && s.pad; });
    // What Back sends is chosen when it goes down and kept until it is released: the Esc that closes the pause menu (+) must not
    // become a grab (B) once the game goes on. It closes the pause menu, goes on in a message window (Z), where B does nothing,
    // and skips the strap screen and the movies (A).
    static uint32_t back = 0;
    if (a[MenuBack].pressed) {
        back = scene == Scene::Boot ? kA : scene == Scene::Title ? 0 : scene == Scene::PauseMain ? kPlus : scene == Scene::GameMessage ? kZ : kB;
    }
    if (!held(MenuBack)) back = 0;
    if (scene == Scene::Boot || scene == Scene::Title) {
        // The strap screen, the movies and the title go on with any button of a gamepad, but not with any key.
        if (confirm || any) s.hold |= kA;
        s.hold |= back;
        return s;
    }
    if (confirm) s.hold |= kA;
    if (held(Grab) || held(Back)) s.hold |= kB;
    s.hold |= back;
    if (held(SecondGrab)) s.hold |= kZ;
    if (held(Pause)) s.hold |= kPlus;
    if (held(ButtonC)) s.hold |= kC;
    if (held(Button1)) s.hold |= k1;
    if (held(Button2)) s.hold |= k2;
    if (held(ButtonMinus)) s.hold |= kMinus;
    if (held(Home)) s.hold |= kHome;
    if (held(DpadUp) || held(MenuUp)) s.hold |= kUp;
    if (held(DpadDown) || held(MenuDown)) s.hold |= kDown;
    if (held(DpadLeft) || held(TurnLeft)) s.hold |= kLeft;
    if (held(DpadRight) || held(TurnRight)) s.hold |= kRight;
    return s;
}

std::vector<PromptInput> Prompt(std::string_view name, std::string_view device)
{
    // The first action of a list with an input bound to it.
    struct Named { std::string_view name; std::initializer_list<Act> actions; };
    static const Named kNamed[] = {
        {"jump", {Jump}}, {"grab", {Grab}}, {"grab2", {SecondGrab}}, {"pause", {Pause}}, {"c", {ButtonC}}, {"1", {Button1}}, {"2", {Button2}},
        {"minus", {ButtonMinus}}, {"confirm", {MenuConfirm, Jump}}, {"up", {MoveUp}}, {"down", {MoveDown}},
        {"left", {TurnLeft, DpadLeft}}, {"right", {TurnRight, DpadRight}},
    };
    const auto find = [&](std::string_view wanted) {
        for (const Named& n : kNamed) if (n.name == wanted)
            for (const Act act : n.actions) for (const HostInput input : Get(device, act)) if (input) return input;
        return HostInput{};
    };
    if (name == "turn") return {{find("left")}, {find("right")}};
    if (name == "move" || name == "point") {
        std::vector<PromptInput> inputs;
        const auto acts = name == "move" ? std::array{MoveUp, MoveLeft, MoveDown, MoveRight} : std::array{PointerUp, PointerLeft, PointerDown, PointerRight};
        for (const Act act : acts) inputs.push_back({Get(device, act)[0]});
        const auto stick = [](HostInput i) { return i.kind != HostInput::Kind::PadAxis ? 0 : i.code == LX || i.code == LY ? 1 : i.code == RX || i.code == RY ? 2 : 0; };
        const int first = stick(inputs[0].input);
        if (first != 0 && std::all_of(inputs.begin(), inputs.end(), [&](const PromptInput& p) { return stick(p.input) == first; })) return {{inputs[0].input, true}};
        return inputs;
    }
    return {{find(name)}};
}

bool OnFirstDefaults(std::initializer_list<Act> acts)
{
    return std::all_of(acts.begin(), acts.end(), [](Act act) { return Get("", act)[0] == kActions[act].keyboard[0]; });
}

} // namespace LisControls
