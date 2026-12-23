// Virtual Wii Remote + Nunchuk for Lost in Shadow at the KPAD layer (milestone M6), modeled on One Piece Unlimited
// Cruise's (one_piece_unlimited_cruise_1/programs/Recomp/runtime/src/hle/opuc/wiimote_opuc.cpp, wpad_info_opuc.cpp).
//
// The game reads its controls in HuPad::UpdateWpad (main.dol 80007EF0), a VI post-retrace callback registered by
// HuPad::Setup 80006D60: every retrace it calls KPADRead(chan, 0x803E3DB0 + chan*0xF00, 16) (801745C0) for the four
// channels and WPADProbe (8015D370), and uses only sample 0 (KPADStatus is 0xF0 bytes in this SDK). HuPad::
// SanitizeKpadStatus 80009200 zeroes a sample unless wpad_err (+0x5D) is 0 and data_format (+0x5F) fits dev_type
// (+0x5C) (a Nunchuk needs 3..5); PadWatch::CheckConnection 80033050 pauses the game unless channel 0 probes OK with
// dev_type 1 (the Nunchuk is required). The pointer (pos +0x20, dpd_valid_fg +0x5E) drives the cursor
// (Cursor::UpdatePointer 800765E0) and point targets. HuPad::GetBattery 800087F0 calls WPADGetInfo (8015D690), which
// sleeps until a status report that no remote sends here. (Vault entities/main-dol-layout, "Wii Remote input".)
//
// So channel 0 is a virtual remote with a Nunchuk, channels 1-3 are empty, and the game's WPAD / Bluetooth stack
// still runs translated underneath without hardware. With real Wii Remotes switched on in the settings, every call
// goes to the translated SDK (the Bluetooth pass-through of wiimote/wiimote_host.cpp).
//
// Sources, OR-ed together every read (nothing while the runtime overlay blocks input):
//   keyboard + mouse  the PC scheme approved 2026-12-20 (programs/Recomp/docs/pc-controls-proposal.md). The mouse is
//             always the pointer and W/A/S/D the Nunchuk stick (menus see the stick as D-pad directions). Buttons
//             depend on the scene (Context below; vault entities/main-dol-layout, "Inputs by scene"), taken when the
//             key goes down and kept until it is released:
//               boot (strap screen, movies)  Enter / Space / Esc / left click = A, nothing else
//               title                        Enter / Space / left click = A, nothing else
//               menus (save data, ...)       left click / Enter / Space = A, right click / Esc / Backspace = B,
//                                            Left Shift = C, Left Ctrl = Z, arrows = D-pad, wheel = D-pad Up / Down
//               in game                      Space / Enter = A, left click / F = B (hold: fairy search, drag),
//                                            right click / Left Ctrl = Z, Q / E and arrows = D-pad (rotation device),
//                                            Esc = +, Left Shift = C, 1 / 2 / - = 1 / 2 / -; while a message window
//                                            is open left click = A
//               pause menu                   left click / Enter / Space = A, arrows = D-pad, wheel = D-pad Up / Down;
//                                            main page Esc / right click = + (close), Backspace = B; sub-pages
//                                            Esc / right click / Backspace = B
//             No key sends HOME.
//   gamepad   first SDL gamepad: South=A East=B West=1 North=2 Start=+ Back=- Guide=HOME, D-pad, left stick =
//             Nunchuk stick, left trigger = Z, left shoulder = C (as OPUC)
//   script    LIS_INPUT_SCRIPT="<sec>:<buttons>[:<dur>],..." (seconds since the first KPADRead, default 0.15 s),
//             buttons joined by '+': A B 1 2 PLUS MINUS HOME UP DOWN LEFT RIGHT Z C, SX=/SY= (stick -1..1),
//             PX=/PY= (pointer -1..1, raw KPAD pos), MX=/MY= (mouse at this fraction 0..1 of the game window, through
//             the same mapping as the real mouse), KEY_<SDL scancode name> / MOUSE_LEFT|RIGHT|MIDDLE (pressed through
//             the PC scheme above, edges included), WHEEL_UP / WHEEL_DOWN (one notch at the event's start).
//             Example: "50:A:0.2" presses A 50 s after the first read, "60:KEY_RETURN" presses Enter.
//             SHOT=<name> asks tools/run.ps1 -ShotOnRequest for a screenshot build/logs/run_<name>.png (a request
//             file in LIS_SHOT_DIR, which run.ps1 sets).
//             "O<n>@<sec>:..." times an event from when overlay n (omcurovl) last became current and fires only
//             while it still is, e.g. "O2@8:KEY_ESCAPE" presses Esc 8 s into GameMain.
//   LIS_TRACE_INPUT=1 logs every change of the hold word and of the scene.
#include "abi_bridge.h"
#include "guest_function_imports.h"
#include "hle_stubs.h"
#include "input_bindings.h"
#include "memory.h"
#include "runtime_config.h"
#include "guest_abi/cpu_context.h"
#include "guest_abi/dispatch.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

extern "C" uint32_t SCGetAspectRatio_HLE();   // hle/sc.cpp: the answer the game's SCGetAspectRatio gets
float MkwPresentAspect();                     // dynamic_aspect.cpp (aurora_events.h): letterbox aspect, 0 = stretch

namespace {

// KPAD hold bits (the game's raw layout, Pad::GetHeld 8007FC40)
constexpr uint32_t kLeft = 0x0001, kRight = 0x0002, kDown = 0x0004, kUp = 0x0008, kPlus = 0x0010;
constexpr uint32_t k2 = 0x0100, k1 = 0x0200, kB = 0x0400, kA = 0x0800, kMinus = 0x1000, kZ = 0x2000, kC = 0x4000,
                   kHome = 0x8000;

const uint32_t kKpadRead = MKW_GADDR(801745C0);
const uint32_t kWpadProbe = MKW_GADDR(8015D370);
const uint32_t kWpadGetInfo = MKW_GADDR(8015D690);
const uint32_t kWpadGetInfoAsync = MKW_GADDR(8015D760);
constexpr uint32_t kKpadStatusSize = 0xF0;
constexpr uint32_t kWpadInfoSize = 0x18;
constexpr uint8_t kDevFreestyle = 1;        // WPAD_DEV_FREESTYLE: remote + Nunchuk
constexpr uint8_t kDevNotFound = 0xFD;      // WPAD_DEV_NOT_FOUND
constexpr uint8_t kFormatFreestyleAccDpd = 5;
constexpr int32_t kErrNone = 0, kErrNoController = -1;

struct ScriptEvent {
    double at = 0, dur = 0.15;
    int32_t ovl = -1;        // "O<n>@<sec>": seconds after overlay n became current (latest start), else after the first read
    uint32_t buttons = 0;
    bool stick = false, pointer = false, mouse = false;
    float sx = 0, sy = 0, px = 0, py = 0, mx = 0.5f, my = 0.5f;
    std::vector<int> keys;   // PC scheme input codes (KEY_* / MOUSE_*)
    int wheel = 0;           // WHEEL_UP +1 / WHEEL_DOWN -1, sent once at the event's start
    bool wheelFired = false;
    std::string shot;        // SHOT=<name>: ask tools/run.ps1 for a screenshot (a request file in LIS_SHOT_DIR)
    bool shotFired = false;
};

struct Sample {
    uint32_t hold = 0;
    float sx = 0, sy = 0;
    bool pointerValid = false;
    float px = 0, py = 0;
};

struct State {
    bool init = false;
    bool trace = false;
    std::chrono::steady_clock::time_point start;
    std::vector<ScriptEvent> script;
    uint32_t lastHold = 0;
    SDL_Gamepad* pad = nullptr;
    std::deque<uint32_t> pulses;   // queued D-pad samples (mouse wheel notches)
    int32_t lastOvl = -2;
    std::array<double, 64> ovlStart{};   // script time each overlay last became current (-1 = never)
} g;

bool RealRemotes() { return RuntimeConfigFile::WiiRemotesEnabled(); }

// ---------------------------------------------------------------------------------------------------------------
// Scene. The PC keys mean different Wii buttons per scene; the scene is read from guest memory every sample.
enum class Ctx : uint8_t { Boot, Title, Menu, Game, GameMessage, PauseMain, PauseSub };

const char* CtxName(Ctx c) {
    switch (c) {
    case Ctx::Boot: return "boot"; case Ctx::Title: return "title"; case Ctx::Menu: return "menu";
    case Ctx::Game: return "game"; case Ctx::GameMessage: return "game-message"; case Ctx::PauseMain: return "pause";
    case Ctx::PauseSub: return "pause-sub";
    }
    return "?";
}

Ctx ReadContext();   // below, next to the guest addresses it reads

// ---------------------------------------------------------------------------------------------------------------
// PC keyboard + mouse scheme. Input codes: SDL scancodes, then the mouse buttons after SDL_SCANCODE_COUNT.
constexpr int kMouseLeft = SDL_SCANCODE_COUNT, kMouseRight = SDL_SCANCODE_COUNT + 1,
              kMouseMiddle = SDL_SCANCODE_COUNT + 2, kCodeCount = SDL_SCANCODE_COUNT + 3;
constexpr int kWheelPulseOn = 3, kWheelPulseOff = 3;   // retraces a wheel notch holds the D-pad, then releases it
constexpr size_t kWheelQueueMax = 4 * (kWheelPulseOn + kWheelPulseOff);

// The Wii buttons a PC input means in a scene (decided when it goes down, kept while it is held).
uint32_t Bind(int code, Ctx c) {
    const bool lmb = code == kMouseLeft, rmb = code == kMouseRight;
    const bool enter = code == SDL_SCANCODE_RETURN || code == SDL_SCANCODE_KP_ENTER, space = code == SDL_SCANCODE_SPACE;
    const bool esc = code == SDL_SCANCODE_ESCAPE, back = code == SDL_SCANCODE_BACKSPACE;
    auto arrows = [code]() -> uint32_t {
        switch (code) {
        case SDL_SCANCODE_UP: return kUp; case SDL_SCANCODE_DOWN: return kDown;
        case SDL_SCANCODE_LEFT: return kLeft; case SDL_SCANCODE_RIGHT: return kRight;
        default: return 0;
        }
    };
    switch (c) {
    case Ctx::Boot:   // strap screen and movies: trig & 0x7F1F skips
        return (enter || space || esc || lmb) ? kA : 0;
    case Ctx::Title:  // any button but HOME starts
        return (enter || space || lmb) ? kA : 0;
    case Ctx::Menu:   // save data / Difficulty and the other out-of-game screens
        if (lmb || enter || space) return kA;
        if (rmb || esc || back) return kB;
        if (code == SDL_SCANCODE_LSHIFT) return kC;
        if (code == SDL_SCANCODE_LCTRL) return kZ;
        return arrows();
    case Ctx::Game:
    case Ctx::GameMessage:
        if (space || enter) return kA;
        if (lmb) return c == Ctx::GameMessage ? kA : kB;
        if (code == SDL_SCANCODE_F) return kB;
        if (rmb || code == SDL_SCANCODE_LCTRL) return kZ;
        if (code == SDL_SCANCODE_Q) return kLeft;
        if (code == SDL_SCANCODE_E) return kRight;
        if (esc) return kPlus;
        if (code == SDL_SCANCODE_LSHIFT) return kC;
        if (code == SDL_SCANCODE_1) return k1;
        if (code == SDL_SCANCODE_2) return k2;
        if (code == SDL_SCANCODE_MINUS || code == SDL_SCANCODE_KP_MINUS) return kMinus;
        return arrows();
    case Ctx::PauseMain:
        if (lmb || enter || space) return kA;
        if (esc || rmb) return kPlus;
        if (back) return kB;
        return arrows();
    case Ctx::PauseSub:
        if (lmb || enter || space) return kA;
        if (esc || rmb || back) return kB;
        return arrows();
    }
    return 0;
}

bool WheelScrolls(Ctx c) { return c == Ctx::Menu || c == Ctx::PauseMain || c == Ctx::PauseSub; }

struct Keys {
    std::mutex m;
    std::array<bool, kCodeCount> held{};
    std::array<bool, kCodeCount> latched{};   // went down since the last sample: a tap shorter than a sample counts once
    std::array<bool, kCodeCount> bound{};
    std::array<uint32_t, kCodeCount> buttons{};
    int wheel = 0;                             // pending notches, + up / - down
    bool watching = false;
} keys;

void PressLocked(int code) {
    if (code < 0 || code >= kCodeCount || keys.held[code]) return;
    keys.held[code] = true;
    keys.latched[code] = true;
}

void ReleaseLocked(int code) {
    if (code >= 0 && code < kCodeCount) keys.held[code] = false;
}

void ClearLocked() {
    keys.held.fill(false);
    keys.latched.fill(false);
    keys.bound.fill(false);
    keys.wheel = 0;
}

int MouseCode(uint8_t button) {
    return button == SDL_BUTTON_LEFT ? kMouseLeft : button == SDL_BUTTON_RIGHT ? kMouseRight
         : button == SDL_BUTTON_MIDDLE ? kMouseMiddle : -1;
}

// Runs on the thread that pumps SDL events. Key repeats are ignored.
bool SDLCALL EventWatch(void*, SDL_Event* e) {
    std::lock_guard<std::mutex> l(keys.m);
    if (InputBindings::InputBlocked()) { ClearLocked(); return true; }   // the runtime overlay owns input
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN: if (!e->key.repeat) PressLocked(e->key.scancode); break;
    case SDL_EVENT_KEY_UP: ReleaseLocked(e->key.scancode); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: PressLocked(MouseCode(e->button.button)); break;
    case SDL_EVENT_MOUSE_BUTTON_UP: ReleaseLocked(MouseCode(e->button.button)); break;
    case SDL_EVENT_MOUSE_WHEEL: {
        const float y = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y;
        if (y > 0) keys.wheel++; else if (y < 0) keys.wheel--;
        break;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST: ClearLocked(); break;
    default: break;
    }
    return true;
}

// One sample of the PC scheme: the buttons of every input that is down (or was tapped since the last sample).
uint32_t ReadKeys(Ctx c, const std::array<bool, kCodeCount>& scriptKeys, int scriptWheel) {
    std::lock_guard<std::mutex> l(keys.m);
    static std::array<bool, kCodeCount> lastScript{};
    for (int i = 0; i < kCodeCount; ++i) {
        if (scriptKeys[i] && !lastScript[i]) PressLocked(i);
        if (!scriptKeys[i] && lastScript[i]) ReleaseLocked(i);
    }
    lastScript = scriptKeys;
    keys.wheel += scriptWheel;
    uint32_t hold = 0;
    for (int i = 0; i < kCodeCount; ++i) {
        if (!keys.held[i] && !keys.latched[i]) { keys.bound[i] = false; continue; }
        if (!keys.bound[i]) { keys.buttons[i] = Bind(i, c); keys.bound[i] = true; }
        hold |= keys.buttons[i];
        keys.latched[i] = false;
        if (!keys.held[i]) keys.bound[i] = false;
    }
    while (keys.wheel != 0) {
        const uint32_t dir = keys.wheel > 0 ? kUp : kDown;
        keys.wheel += keys.wheel > 0 ? -1 : 1;
        if (!WheelScrolls(c) || g.pulses.size() >= kWheelQueueMax) continue;
        g.pulses.insert(g.pulses.end(), kWheelPulseOn, dir);
        g.pulses.insert(g.pulses.end(), kWheelPulseOff, 0u);
    }
    if (!g.pulses.empty()) { hold |= g.pulses.front(); g.pulses.pop_front(); }
    return hold;
}

uint32_t ParseToken(const std::string& t, ScriptEvent& e) {
    if (t == "A") return kA; if (t == "B") return kB; if (t == "1") return k1; if (t == "2") return k2;
    if (t == "PLUS" || t == "+") return kPlus; if (t == "MINUS" || t == "-") return kMinus; if (t == "HOME") return kHome;
    if (t == "UP") return kUp; if (t == "DOWN") return kDown; if (t == "LEFT") return kLeft; if (t == "RIGHT") return kRight;
    if (t == "Z") return kZ; if (t == "C") return kC;
    if (t.rfind("SX=", 0) == 0) { e.stick = true; e.sx = std::strtof(t.c_str() + 3, nullptr); return 0; }
    if (t.rfind("SY=", 0) == 0) { e.stick = true; e.sy = std::strtof(t.c_str() + 3, nullptr); return 0; }
    if (t.rfind("PX=", 0) == 0) { e.pointer = true; e.px = std::strtof(t.c_str() + 3, nullptr); return 0; }
    if (t.rfind("PY=", 0) == 0) { e.pointer = true; e.py = std::strtof(t.c_str() + 3, nullptr); return 0; }
    if (t.rfind("MX=", 0) == 0) { e.mouse = true; e.mx = std::strtof(t.c_str() + 3, nullptr); return 0; }
    if (t.rfind("MY=", 0) == 0) { e.mouse = true; e.my = std::strtof(t.c_str() + 3, nullptr); return 0; }
    if (t == "MOUSE_LEFT") { e.keys.push_back(kMouseLeft); return 0; }
    if (t == "MOUSE_RIGHT") { e.keys.push_back(kMouseRight); return 0; }
    if (t == "MOUSE_MIDDLE") { e.keys.push_back(kMouseMiddle); return 0; }
    if (t.rfind("SHOT=", 0) == 0) { e.shot = t.substr(5); return 0; }
    if (t == "WHEEL_UP") { e.wheel = 1; return 0; }
    if (t == "WHEEL_DOWN") { e.wheel = -1; return 0; }
    if (t.rfind("KEY_", 0) == 0) {
        std::string name = t.substr(4);
        if (name == "LSHIFT") name = "Left Shift"; else if (name == "RSHIFT") name = "Right Shift";
        else if (name == "LCTRL") name = "Left Ctrl"; else if (name == "RCTRL") name = "Right Ctrl";
        const SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
        if (sc != SDL_SCANCODE_UNKNOWN) { e.keys.push_back(sc); return 0; }
    }
    std::fprintf(stderr, "[lis] LIS_INPUT_SCRIPT: unknown token '%s'\n", t.c_str());
    return 0;
}

void Init() {
    g.init = true;
    g.start = std::chrono::steady_clock::now();
    g.trace = std::getenv("LIS_TRACE_INPUT") != nullptr;
    keys.watching = SDL_AddEventWatch(EventWatch, nullptr);
    if (!keys.watching) std::fprintf(stderr, "[lis] keyboard/mouse scheme: SDL_AddEventWatch failed: %s\n", SDL_GetError());
    if (const char* s = std::getenv("LIS_INPUT_SCRIPT")) {
        std::string all(s);
        size_t pos = 0;
        while (pos < all.size()) {
            size_t end = all.find(',', pos);
            if (end == std::string::npos) end = all.size();
            const std::string item = all.substr(pos, end - pos);
            pos = end + 1;
            const size_t c1 = item.find(':');
            if (c1 == std::string::npos) continue;
            ScriptEvent e;
            if (item[0] == 'O' && item.find('@') != std::string::npos && item.find('@') < c1) {
                e.ovl = static_cast<int32_t>(std::strtol(item.c_str() + 1, nullptr, 10));
                e.at = std::strtod(item.c_str() + item.find('@') + 1, nullptr);
            } else {
                e.at = std::strtod(item.c_str(), nullptr);
            }
            const size_t c2 = item.find(':', c1 + 1);
            const std::string buttons = item.substr(c1 + 1, (c2 == std::string::npos ? item.size() : c2) - c1 - 1);
            if (c2 != std::string::npos) e.dur = std::strtod(item.c_str() + c2 + 1, nullptr);
            size_t bp = 0;
            while (bp <= buttons.size()) {
                size_t be = buttons.find('+', bp);
                if (be == bp) be = buttons.find('+', bp + 1);   // a token that is itself '+'
                if (be == std::string::npos) be = buttons.size();
                const std::string tok = buttons.substr(bp, be - bp);
                if (!tok.empty()) e.buttons |= ParseToken(tok, e);
                bp = be + 1;
            }
            g.script.push_back(e);
        }
        std::fprintf(stderr, "[lis] input script: %zu event(s)\n", g.script.size());
    }
}

void OpenGamepad() {
    if (g.pad) return;
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (ids && count > 0) {
        g.pad = SDL_OpenGamepad(ids[0]);
        if (g.pad) std::fprintf(stderr, "[lis] virtual Wii Remote reads gamepad '%s'\n", SDL_GetGamepadName(g.pad));
    }
    SDL_free(ids);
}

// Mouse position (window units) -> KPAD pos. Cursor::UpdatePointer (800765E0) puts the cursor at 640x480 EFB
// (320 + 320*pos.x*k, 240 + 240*pos.y), k = 80/99 (8061C0F0) when SCGetAspectRatio() == 1, else 1. So pos.x is
// divided by k here, and the picture rect is the whole window (stretch) or the centred letterbox of a forced
// 4:3 / 16:9 picture. pos.x then reaches +-1.2375 at the window edges in 16:9, as a real remote can.
void MouseToPointer(float mx, float my, float ww, float wh, float& px, float& py) {
    float left = 0, top = 0, cw = ww, ch = wh;
    if (const float aspect = MkwPresentAspect(); aspect > 0.f) {
        if (cw / ch > aspect) cw = ch * aspect; else ch = cw / aspect;
        left = (ww - cw) * 0.5f;
        top = (wh - ch) * 0.5f;
    }
    const float u = std::clamp((mx - left) / cw, 0.f, 1.f);
    const float v = std::clamp((my - top) / ch, 0.f, 1.f);
    constexpr float kWidePointerX = 0.80808080f;   // main.dol 8061C0F0 (0x3F4EDE62)
    px = (u * 2.f - 1.f) / (SCGetAspectRatio_HLE() == 1 ? kWidePointerX : 1.f);
    py = v * 2.f - 1.f;
}

// Size of the game window (for script MX=/MY=), 0x0 when there is none.
void GameWindowSize(int& ww, int& wh) {
    ww = wh = 0;
    int count = 0;
    if (SDL_Window** ws = SDL_GetWindows(&count)) {
        if (count > 0) SDL_GetWindowSize(ws[0], &ww, &wh);
        SDL_free(ws);
    }
}

// Scene from guest memory (vault entities/main-dol-layout, "Inputs by scene"; Ghidra lost_in_shadow 2026-12-20).
// objman omcurovl 0x8061A4F4 (s32, the current overlay's DLL number; -1 between overlays): 32 strapdll and
// 21 moviedll (opening and in-game movies) skip on any button, 17 lytTitledll, 2 GameMaindll; every other value
// (18 lytUserDatadll, 15 lytMGameSeldll, the gaps) is a menu screen.
// In GameMain the pause menu, its pages and the game-over / item windows are HuPrc processes, found by a scan of the
// run list (head 0x8061A35C, next +0x00, pChild +0x08) for their entry function at +0x30 (jmp.lr). On hardware
// gcsetjmp rewrites jmp.lr at every yield, but here huprc.cpp yields natively and writes +0x30 only when a process
// is killed (to HuPrc::End), so it holds the entry for the process's whole life. Message windows (MsgWin::Proc
// 8007D9C0, MemoryMsg::Proc 800F6C80, every YesNoDialog::Run 8007D830) set g_MsgWinActive 0x8061A8A4 to 1.
const uint32_t kOmCurOvl = MKW_GADDR(8061A4F4);
constexpr int32_t kOvlGameMain = 2, kOvlTitle = 17, kOvlMovie = 21, kOvlStrap = 32;
const uint32_t kHuPrcList = MKW_GADDR(8061A35C), kPrcNext = 0x00, kPrcChild = 0x08, kPrcEntry = 0x30;
const uint32_t kPauseMenuProc = MKW_GADDR(800CC8C0);    // PauseMenu::Proc (p_menu); + closes on its main page
const uint32_t kPauseMenuAltProc = MKW_GADDR(800CD040); // PauseMenu::AltProc (p_menu2, stages >= 0x13 in the alt mode)
const uint32_t kGameOverProc = MKW_GADDR(800CFD20);     // GameOver::Proc (g_over: retry / quit, pointer or D-pad + A)
const uint32_t kItemGetWinProc = MKW_GADDR(800F71F0);   // ItemGetWin::Proc (i_win00, waits for A)
const uint32_t kMsgWinActive = MKW_GADDR(8061A8A4);     // g_MsgWinActive, MsgWin::SetActive 800CECE0

bool GuestPtr(uint32_t p);

Ctx ReadContext() {
    const int32_t ovl = static_cast<int32_t>(Memory::Read32(kOmCurOvl));
    if (ovl == kOvlStrap || ovl == kOvlMovie) return Ctx::Boot;
    if (ovl == kOvlTitle) return Ctx::Title;
    if (ovl != kOvlGameMain) return Ctx::Menu;
    bool gameOver = false, itemWin = false;
    uint32_t p = Memory::Read32(kHuPrcList);
    for (int n = 0; GuestPtr(p) && n < 512; ++n, p = Memory::Read32(p + kPrcNext)) {
        const uint32_t entry = Memory::Read32(p + kPrcEntry);
        if (entry == kPauseMenuProc || entry == kPauseMenuAltProc)
            return Memory::Read32(p + kPrcChild) == 0 ? Ctx::PauseMain : Ctx::PauseSub;
        gameOver |= entry == kGameOverProc;
        itemWin |= entry == kItemGetWinProc;
    }
    if (gameOver) return Ctx::Menu;
    if (itemWin || Memory::Read32(kMsgWinActive) != 0) return Ctx::GameMessage;
    return Ctx::Game;
}

Sample Poll() {
    Sample s;
    const Ctx ctx = ReadContext();
    if (g.trace) {
        static Ctx last = static_cast<Ctx>(0xFF);
        if (ctx != last) {
            const double at = std::chrono::duration<double>(std::chrono::steady_clock::now() - g.start).count();
            std::fprintf(stderr, "[lis] input scene %s (t=%.2f)\n", CtxName(ctx), at);
        }
        last = ctx;
    }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - g.start).count();
    const int32_t ovl = static_cast<int32_t>(Memory::Read32(kOmCurOvl));
    if (ovl != g.lastOvl) {
        if (g.lastOvl == -2) g.ovlStart.fill(-1.0);
        if (ovl >= 0 && ovl < static_cast<int32_t>(g.ovlStart.size())) g.ovlStart[ovl] = now;
        g.lastOvl = ovl;
    }
    std::array<bool, kCodeCount> scriptKeys{};
    int scriptWheel = 0;
    for (ScriptEvent& e : g.script) {
        double t = now;
        if (e.ovl >= 0) {
            if (e.ovl >= static_cast<int32_t>(g.ovlStart.size()) || g.ovlStart[e.ovl] < 0 || ovl != e.ovl) continue;
            t = now - g.ovlStart[e.ovl];
        }
        if (t < e.at || t >= e.at + e.dur) continue;
        s.hold |= e.buttons;
        for (int c : e.keys) scriptKeys[c] = true;
        if (e.wheel != 0 && !e.wheelFired) { scriptWheel += e.wheel; e.wheelFired = true; }
        if (!e.shot.empty() && !e.shotFired) {
            e.shotFired = true;
            if (const char* dir = std::getenv("LIS_SHOT_DIR")) {
                const std::string path = std::string(dir) + "/" + e.shot;
                if (FILE* f = std::fopen(path.c_str(), "wb")) std::fclose(f);
            }
        }
        if (e.stick) { s.sx += e.sx; s.sy += e.sy; }
        if (e.pointer) { s.pointerValid = true; s.px = e.px; s.py = e.py; }
        if (e.mouse) {
            int ww = 0, wh = 0;
            GameWindowSize(ww, wh);
            if (ww > 0 && wh > 0) {
                s.pointerValid = true;
                MouseToPointer(e.mx * ww, e.my * wh, static_cast<float>(ww), static_cast<float>(wh), s.px, s.py);
            }
        }
    }
    if (InputBindings::InputBlocked()) {
        std::lock_guard<std::mutex> l(keys.m);
        ClearLocked();
        return s;
    }

    // Keyboard + mouse buttons: the PC scheme for this scene. W/A/S/D are the Nunchuk stick everywhere.
    s.hold |= ReadKeys(ctx, scriptKeys, scriptWheel);
    if (const bool* k = SDL_GetKeyboardState(nullptr)) {
        if (k[SDL_SCANCODE_W]) s.sy += 1.f;
        if (k[SDL_SCANCODE_S]) s.sy -= 1.f;
        if (k[SDL_SCANCODE_A]) s.sx -= 1.f;
        if (k[SDL_SCANCODE_D]) s.sx += 1.f;
    }

    // Mouse position: the pointer over the game's picture
    if (SDL_Window* w = SDL_GetMouseFocus()) {
        float mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        int ww = 0, wh = 0;
        SDL_GetWindowSize(w, &ww, &wh);
        if (ww > 0 && wh > 0 && !s.pointerValid) {
            s.pointerValid = true;
            MouseToPointer(mx, my, static_cast<float>(ww), static_cast<float>(wh), s.px, s.py);
        }
    }

    // Gamepad (OPUC's mapping)
    OpenGamepad();
    if (g.pad) {
        auto b = [](SDL_GamepadButton x) { return SDL_GetGamepadButton(g.pad, x); };
        if (b(SDL_GAMEPAD_BUTTON_SOUTH)) s.hold |= kA;
        if (b(SDL_GAMEPAD_BUTTON_EAST)) s.hold |= kB;
        if (b(SDL_GAMEPAD_BUTTON_WEST)) s.hold |= k1;
        if (b(SDL_GAMEPAD_BUTTON_NORTH)) s.hold |= k2;
        if (b(SDL_GAMEPAD_BUTTON_START)) s.hold |= kPlus;
        if (b(SDL_GAMEPAD_BUTTON_BACK)) s.hold |= kMinus;
        if (b(SDL_GAMEPAD_BUTTON_GUIDE)) s.hold |= kHome;
        if (b(SDL_GAMEPAD_BUTTON_DPAD_UP)) s.hold |= kUp;
        if (b(SDL_GAMEPAD_BUTTON_DPAD_DOWN)) s.hold |= kDown;
        if (b(SDL_GAMEPAD_BUTTON_DPAD_LEFT)) s.hold |= kLeft;
        if (b(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) s.hold |= kRight;
        if (b(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) s.hold |= kC;
        if (SDL_GetGamepadAxis(g.pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) s.hold |= kZ;
        const float ax = SDL_GetGamepadAxis(g.pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
        const float ay = -SDL_GetGamepadAxis(g.pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
        if (std::fabs(ax) > 0.15f) s.sx += ax;
        if (std::fabs(ay) > 0.15f) s.sy += ay;
    }
    const float mag = std::sqrt(s.sx * s.sx + s.sy * s.sy);
    if (mag > 1.0f) { s.sx /= mag; s.sy /= mag; }
    return s;
}

void WriteF32(uint32_t at, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, sizeof(bits));
    Memory::Write32(at, bits);
}

// WPADInfo for channel 0: a full remote with the Nunchuk, as a status report would deliver it.
void FillInfo(uint32_t info) {
    for (uint32_t o = 0; o < kWpadInfoSize; o += 4) Memory::Write32(info + o, 0);
    Memory::Write32(info + 0x08, 1);   // attach: the Nunchuk
    Memory::Write8(info + 0x14, 4);    // battery: four bars (HuPad::GetBattery == 1 would show the low-battery note)
    Memory::Write8(info + 0x15, 1);    // led: player 1
}

bool GuestPtr(uint32_t p) { return (p >= 0x80000000u && p < 0x81800000u) || (p >= 0x90000000u && p < 0x94000000u); }

} // namespace

// KPADRead(chan, buf, length), 801745C0: channel 0 gets one sample from the virtual remote, channels 1-3 none.
extern "C" void KPADRead_LiS(CpuContext* ctx)
{
    if (RealRemotes()) { GuestFunctions::NextTranslation(kKpadRead)(ctx); return; }
    if (!g.init) Init();
    const uint32_t chan = ctx->gpr[3], buf = ctx->gpr[4], length = ctx->gpr[5];
    if (chan != 0 || !GuestPtr(buf) || length == 0) { ctx->gpr[3] = 0; return; }
    const Sample s = Poll();
    const uint32_t e = buf;
    for (uint32_t o = 0; o < kKpadStatusSize; o += 4) Memory::Write32(e + o, 0);
    Memory::Write32(e + 0x00, s.hold);
    Memory::Write32(e + 0x04, s.hold & ~g.lastHold);   // trig
    Memory::Write32(e + 0x08, g.lastHold & ~s.hold);   // release
    WriteF32(e + 0x0C, 0.f);                           // acc: remote held still, pointing at the screen
    WriteF32(e + 0x10, -1.f);
    WriteF32(e + 0x14, 0.f);
    WriteF32(e + 0x18, 1.f);                           // acc_value
    WriteF32(e + 0x1C, 0.f);                           // acc_speed
    WriteF32(e + 0x20, s.px);                          // pos
    WriteF32(e + 0x24, s.py);
    WriteF32(e + 0x28, 1.f);                           // vec (pointer direction, level)
    WriteF32(e + 0x2C, 0.f);
    WriteF32(e + 0x34, 1.f);                           // horizon (level)
    WriteF32(e + 0x38, 0.f);
    WriteF32(e + 0x48, 1.f);                           // dist
    Memory::Write8(e + 0x5C, kDevFreestyle);           // dev_type: Nunchuk attached
    Memory::Write8(e + 0x5D, 0);                       // wpad_err: none
    Memory::Write8(e + 0x5E, s.pointerValid ? 1 : 0);  // dpd_valid_fg
    Memory::Write8(e + 0x5F, kFormatFreestyleAccDpd);  // data_format (SanitizeKpadStatus wants 3..5 for a Nunchuk)
    WriteF32(e + 0x60, s.sx);                          // Nunchuk stick
    WriteF32(e + 0x64, s.sy);
    WriteF32(e + 0x68, 0.f);                           // Nunchuk acc, held still
    WriteF32(e + 0x6C, -1.f);
    WriteF32(e + 0x70, 0.f);
    WriteF32(e + 0x74, 1.f);
    if (g.trace && s.hold != g.lastHold) {
        const double at = std::chrono::duration<double>(std::chrono::steady_clock::now() - g.start).count();
        std::fprintf(stderr, "[lis] input hold=0x%04X stick=(%.2f,%.2f) pointer=%d (%.2f,%.2f) t=%.2f\n", s.hold, s.sx,
                     s.sy, s.pointerValid ? 1 : 0, s.px, s.py, at);
    }
    static bool announced = false;
    if (!announced) {
        announced = true;
        std::fprintf(stderr, "[lis] milestone input virtual Wii Remote + Nunchuk on channel 0\n");
    }
    g.lastHold = s.hold;
    ctx->gpr[3] = 1;
}
REGISTER_NATIVE_WRAPPER_AS(0x801745C0, KPADRead_LiS, "KPADRead_LiS");

// WPADProbe(chan, u32* type), 8015D370: channel 0 has a remote with a Nunchuk, the others nothing.
extern "C" void WPADProbe_LiS(CpuContext* ctx)
{
    if (RealRemotes()) { GuestFunctions::NextTranslation(kWpadProbe)(ctx); return; }
    const uint32_t chan = ctx->gpr[3], typePtr = ctx->gpr[4];
    const bool present = chan == 0;
    if (GuestPtr(typePtr)) Memory::Write32(typePtr, present ? kDevFreestyle : kDevNotFound);
    ctx->gpr[3] = static_cast<uint32_t>(present ? kErrNone : kErrNoController);
}
REGISTER_NATIVE_WRAPPER_AS(0x8015D370, WPADProbe_LiS, "WPADProbe_LiS");

// WPADGetInfo(chan, WPADInfo*), 8015D690: synchronous (sleeps until the status report); answered at once.
extern "C" void WPADGetInfo_LiS(CpuContext* ctx)
{
    const uint32_t chan = ctx->gpr[3], info = ctx->gpr[4];
    if (RealRemotes() || chan != 0 || !GuestPtr(info)) { GuestFunctions::NextTranslation(kWpadGetInfo)(ctx); return; }
    FillInfo(info);
    ctx->gpr[3] = static_cast<uint32_t>(kErrNone);
}
REGISTER_NATIVE_WRAPPER_AS(0x8015D690, WPADGetInfo_LiS, "WPADGetInfo_LiS");

// WPADGetInfoAsync(chan, WPADInfo*, cb), 8015D760 (also the HOME Menu's battery request, HBM 80216440).
extern "C" void WPADGetInfoAsync_LiS(CpuContext* ctx)
{
    const uint32_t chan = ctx->gpr[3], info = ctx->gpr[4], cb = ctx->gpr[5];
    if (RealRemotes() || chan != 0 || !GuestPtr(info)) { GuestFunctions::NextTranslation(kWpadGetInfoAsync)(ctx); return; }
    FillInfo(info);
    if (cb) {
        ctx->gpr[3] = chan;
        ctx->gpr[4] = static_cast<uint32_t>(kErrNone);
        InvokeIndirectCpu(cb, ctx);
    }
    ctx->gpr[3] = static_cast<uint32_t>(kErrNone);
}
REGISTER_NATIVE_WRAPPER_AS(0x8015D760, WPADGetInfoAsync_LiS, "WPADGetInfoAsync_LiS");
