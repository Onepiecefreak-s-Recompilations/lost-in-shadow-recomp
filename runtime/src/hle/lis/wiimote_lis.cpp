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
//   keyboard  W/A/S/D Nunchuk stick, arrows D-pad, Space / Enter / J = A, K / Backspace = B, Left Shift / L = C,
//             Left Ctrl / U = Z, 1 = 1, 2 = 2, Tab / = = +, Q / - = -, H = HOME
//   mouse     the pointer (position over the game window), left button = A, right button = B
//   gamepad   first SDL gamepad: South=A East=B West=1 North=2 Start=+ Back=- Guide=HOME, D-pad, left stick =
//             Nunchuk stick, left trigger = Z, left shoulder = C (as OPUC)
//   script    LIS_INPUT_SCRIPT="<sec>:<buttons>[:<dur>],..." (seconds since the first KPADRead, default 0.15 s),
//             buttons joined by '+': A B 1 2 PLUS MINUS HOME UP DOWN LEFT RIGHT Z C, SX=/SY= (stick -1..1),
//             PX=/PY= (pointer -1..1, raw KPAD pos), MX=/MY= (mouse at this fraction 0..1 of the game window, through
//             the same mapping as the real mouse). Example: "50:A:0.2" presses A 50 s after the first read.
//   LIS_TRACE_INPUT=1 logs every change of the hold word.
#include "abi_bridge.h"
#include "guest_function_imports.h"
#include "hle_stubs.h"
#include "input_bindings.h"
#include "memory.h"
#include "runtime_config.h"
#include "guest_abi/cpu_context.h"
#include "guest_abi/dispatch.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" uint32_t SCGetAspectRatio_HLE();   // hle/sc.cpp: the answer the game's SCGetAspectRatio gets
float MkwPresentAspect();                     // dynamic_aspect.cpp (aurora_events.h): letterbox aspect, 0 = stretch

namespace {

// KPAD hold bits (the game's raw layout, Pad::GetHeld 8007FC40)
constexpr uint32_t kLeft = 0x0001, kRight = 0x0002, kDown = 0x0004, kUp = 0x0008, kPlus = 0x0010;
constexpr uint32_t k2 = 0x0100, k1 = 0x0200, kB = 0x0400, kA = 0x0800, kMinus = 0x1000, kZ = 0x2000, kC = 0x4000,
                   kHome = 0x8000;

constexpr uint32_t kKpadRead = 0x801745C0u;
constexpr uint32_t kWpadProbe = 0x8015D370u;
constexpr uint32_t kWpadGetInfo = 0x8015D690u;
constexpr uint32_t kWpadGetInfoAsync = 0x8015D760u;
constexpr uint32_t kKpadStatusSize = 0xF0;
constexpr uint32_t kWpadInfoSize = 0x18;
constexpr uint8_t kDevFreestyle = 1;        // WPAD_DEV_FREESTYLE: remote + Nunchuk
constexpr uint8_t kDevNotFound = 0xFD;      // WPAD_DEV_NOT_FOUND
constexpr uint8_t kFormatFreestyleAccDpd = 5;
constexpr int32_t kErrNone = 0, kErrNoController = -1;

struct ScriptEvent {
    double at = 0, dur = 0.15;
    uint32_t buttons = 0;
    bool stick = false, pointer = false, mouse = false;
    float sx = 0, sy = 0, px = 0, py = 0, mx = 0.5f, my = 0.5f;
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
} g;

bool RealRemotes() { return RuntimeConfigFile::WiiRemotesEnabled(); }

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
    std::fprintf(stderr, "[lis] LIS_INPUT_SCRIPT: unknown token '%s'\n", t.c_str());
    return 0;
}

void Init() {
    g.init = true;
    g.start = std::chrono::steady_clock::now();
    g.trace = std::getenv("LIS_TRACE_INPUT") != nullptr;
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
            e.at = std::strtod(item.c_str(), nullptr);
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

Sample Poll() {
    Sample s;
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g.start).count();
    for (const ScriptEvent& e : g.script) {
        if (t < e.at || t >= e.at + e.dur) continue;
        s.hold |= e.buttons;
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
    if (InputBindings::InputBlocked()) return s;

    // Keyboard
    const bool* k = SDL_GetKeyboardState(nullptr);
    if (k) {
        auto key = [k](SDL_Scancode c) { return k[c]; };
        if (key(SDL_SCANCODE_W)) s.sy += 1.f;
        if (key(SDL_SCANCODE_S)) s.sy -= 1.f;
        if (key(SDL_SCANCODE_A)) s.sx -= 1.f;
        if (key(SDL_SCANCODE_D)) s.sx += 1.f;
        if (key(SDL_SCANCODE_UP)) s.hold |= kUp;
        if (key(SDL_SCANCODE_DOWN)) s.hold |= kDown;
        if (key(SDL_SCANCODE_LEFT)) s.hold |= kLeft;
        if (key(SDL_SCANCODE_RIGHT)) s.hold |= kRight;
        if (key(SDL_SCANCODE_SPACE) || key(SDL_SCANCODE_RETURN) || key(SDL_SCANCODE_J)) s.hold |= kA;
        if (key(SDL_SCANCODE_K) || key(SDL_SCANCODE_BACKSPACE)) s.hold |= kB;
        if (key(SDL_SCANCODE_LSHIFT) || key(SDL_SCANCODE_L)) s.hold |= kC;
        if (key(SDL_SCANCODE_LCTRL) || key(SDL_SCANCODE_U)) s.hold |= kZ;
        if (key(SDL_SCANCODE_1)) s.hold |= k1;
        if (key(SDL_SCANCODE_2)) s.hold |= k2;
        if (key(SDL_SCANCODE_TAB) || key(SDL_SCANCODE_EQUALS)) s.hold |= kPlus;
        if (key(SDL_SCANCODE_Q) || key(SDL_SCANCODE_MINUS)) s.hold |= kMinus;
        if (key(SDL_SCANCODE_H)) s.hold |= kHome;
    }

    // Mouse: the pointer over the game's picture, buttons as A / B
    if (SDL_Window* w = SDL_GetMouseFocus()) {
        float mx = 0, my = 0;
        const SDL_MouseButtonFlags mb = SDL_GetMouseState(&mx, &my);
        int ww = 0, wh = 0;
        SDL_GetWindowSize(w, &ww, &wh);
        if (ww > 0 && wh > 0 && !s.pointerValid) {
            s.pointerValid = true;
            MouseToPointer(mx, my, static_cast<float>(ww), static_cast<float>(wh), s.px, s.py);
        }
        if (mb & SDL_BUTTON_LMASK) s.hold |= kA;
        if (mb & SDL_BUTTON_RMASK) s.hold |= kB;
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
        std::fprintf(stderr, "[lis] input hold=0x%04X stick=(%.2f,%.2f) pointer=%d (%.2f,%.2f)\n", s.hold, s.sx, s.sy,
                     s.pointerValid ? 1 : 0, s.px, s.py);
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
