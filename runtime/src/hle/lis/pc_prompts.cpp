// Button prompts for Lost in Shadow: the game's Wii Remote / Nunchuk button prompts show the input that is bound now
// (controls.cpp Prompt) on the keyboard, mouse or gamepad in use, in memory only.
//
// What is changed (vault entities/main-dol-layout, "Button prompts"):
//  - pictures inside layout archives (U8): the tutorial / gimmick prompt buttons of data/lyt_tutori.bin (timg/bu_*.tpl) and the
//    memories page's A button (data/lyt_p_memor.bin), drawn from the icon sheet (button_icons.cpp) into the texels of the
//    game's picture in its own format, right after the archive is decoded and again whenever a binding or the device changes
//    (Update). The title's "Press any button" line (data/lyt_title{,_us,_en_eu,_fr,_ge,_it,_sp}.bin timg/press_*.tpl) becomes
//    "Press Enter" for the keyboard and stays for gamepads, where any button goes on. A picture whose size or format differs
//    from the PAL disc's is left alone;
//  - the stick prompts' panes in tutori.brlyt (straightened, pointed at their own pictures, bases hidden), since the game
//    flips and turns one stick picture for up / down / crawl and a letter must not be;
//  - sentences that name Wii controls, in EN / FR / IT / GE / SP / JP, when the game asks for a text (gmMess::GetInBank
//    8007C850, which every caller goes through, and gmMess::GetCopy 8007CA60, which copies into a 0x80-byte slot).
//
// Hook for the archives: HuData::ReadNum(resId, heapTag, heapMode) 8000ADA0, which every one of these packs goes through
// (layouts from HuLyt::OpenEx 80076900 parse the returned buffer in place right after it returns and keep pointers into it, so
// it is patched before the game sees it). ReadNum leaves the decoded size in its dir slot (0x803E79E0 + i*0x64: dirId +0,
// rawSize +0xC). The pack path comes from the game's dir table 0x80313048 ({char* path, s32 entrynum}, index = resId >> 16).
// (Ghidra lost_in_shadow 2026-12-20; vault entities/main-dol-layout, "Data packs (HuData)".)
// Nothing is changed while real Wii Remotes are switched on in the settings, with "Wii (original pictures)" on the Controls
// page, or with LIS_PC_PROMPTS=0.
#include "pc_prompts.h"

#include "button_icons.h"
#include "hle/lis/controls.h"

#include "abi_bridge.h"
#include "guest_function_imports.h"
#include "hle_stubs.h"
#include "memory.h"
#include "guest_abi/cpu_context.h"
#include "guest_abi/dispatch.h"
#include "runtime_config.h"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

extern "C" void GxNotifyGuestRamDmaWrite(uint32_t addr, uint32_t size);

namespace {

struct ButtonPicture {
    const char* pack;          // disc path of the pack, e.g. "data/lyt_tutori.bin"
    const char* file;          // path inside the archive, e.g. "timg/bu_a.tpl"
    const char* prompt;        // what is bound (LisControls::Prompt)
    uint16_t width, height;
    uint32_t format, size;     // GX texture format and texel bytes of the game's picture
    float down;                // drawn this many pixels lower (a pressed button)
};

struct PcPicture {
    const char* pack;
    const char* file;
    uint16_t width, height;
    uint32_t format, size;
    const uint8_t* rle;        // (count, hi, lo) runs of 16-bit words
    uint32_t rleSize;
};

enum class PcLayoutOp : uint8_t { Visible, Scale, Trans, Rot, MatTex };

struct PcLayoutEdit {
    const char* pack;
    const char* file;          // the .brlyt inside the archive
    PcLayoutOp op;
    const char* name;          // pane (or material, for MatTex)
    float v[2];
    const char* texture;       // MatTex: texture name in the layout's txl1
};

enum class PcLanguage : uint8_t { Any, Title, En, Fr, It, Ge, Sp, Jp };
struct PcTextRule {
    PcLanguage language;       // Any: names no control; Title: the title's line
    const char16_t* from;
    const char16_t* first;     // while the actions it names have their first keyboard / mouse binding
    const char16_t* generic;   // else, with {grab} and so on for the names of the inputs
};

#include "pc_prompts.inc"

uint16_t Be16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
uint32_t Be32(const uint8_t* p) { return static_cast<uint32_t>(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void PutBe32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = static_cast<uint8_t>(v); }
void PutF32(uint8_t* p, float f) { uint32_t v; std::memcpy(&v, &f, 4); PutBe32(p, v); }

bool Trace() { static const bool on = std::getenv("LIS_TRACE_PROMPTS") != nullptr; return on; }

// --- keyboard layout -------------------------------------------------------------------------------------------
// The game reads keys by position (SDL scancodes), so a prompt names the key the player has at that position.
// LIS_PROMPTS_KEYS=<six letters> (tests) stands in for the keys at the W A S D Q E positions, e.g. ZQSDAE.
std::string KeyName(SDL_Scancode sc, const char* fallback) {
    if (const char* o = std::getenv("LIS_PROMPTS_KEYS"); o && std::strlen(o) == 6) {
        const SDL_Scancode order[6] = {SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_Q, SDL_SCANCODE_E};
        for (int i = 0; i < 6; ++i) if (order[i] == sc) return std::string(1, o[i]);
    }
    const SDL_Keycode k = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
    const char* n = SDL_GetKeyName(k);
    if (n && n[0] && !n[1] && ((n[0] >= 'A' && n[0] <= 'Z') || (n[0] >= 'a' && n[0] <= 'z')))
        return std::string(1, static_cast<char>(n[0] & ~0x20));
    return fallback;
}

// --- U8 archives -----------------------------------------------------------------------------------------------
struct Span { uint8_t* p = nullptr; uint32_t size = 0; };

// The file at `path` ("timg/bu_a.tpl") inside a U8 archive, or an empty span.
Span ArcFile(uint8_t* arc, uint32_t arcSize, std::string_view path) {
    if (arcSize < 0x20 || Be32(arc) != 0x55AA382Du) return {};
    const uint32_t root = Be32(arc + 4);
    if (root + 12 > arcSize) return {};
    const uint32_t total = Be32(arc + root + 8);
    const uint32_t strtab = root + total * 12;
    if (total == 0 || strtab > arcSize) return {};
    std::vector<std::pair<uint32_t, std::string>> dirs;   // (end node, path)
    std::string cur;
    for (uint32_t i = 1; i < total; ++i) {
        while (!dirs.empty() && i >= dirs.back().first) {
            dirs.pop_back();
            cur = dirs.empty() ? std::string() : dirs.back().second;
        }
        const uint8_t* n = arc + root + i * 12;
        const uint32_t nameOff = static_cast<uint32_t>(n[1]) << 16 | n[2] << 8 | n[3];
        if (strtab + nameOff >= arcSize) return {};
        std::string name(reinterpret_cast<const char*>(arc + strtab + nameOff));
        std::string full = cur.empty() ? name : cur + "/" + name;
        while (full.rfind("./", 0) == 0) full.erase(0, 2);
        if (n[0] == 1) {
            dirs.emplace_back(Be32(n + 8), full);
            cur = full;
        } else if (full == path) {
            const uint32_t off = Be32(n + 4), size = Be32(n + 8);
            if (off + size > arcSize) return {};
            return {arc + off, size};
        }
    }
    return {};
}

// --- pictures --------------------------------------------------------------------------------------------------
uint16_t Rgb5a3(const uint8_t* p) {
    return static_cast<uint16_t>(p[3] >= 0xF0 ? 0x8000 | (p[0] >> 3) << 10 | (p[1] >> 3) << 5 | p[2] >> 3
                                              : (p[3] >> 5) << 12 | (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | p[2] >> 4);
}

// CMPR with 1-bit alpha: per 4x4 block the pair of its own colours that fits best.
void EncodeCmprBlock(const uint8_t* const (&block)[16], uint8_t* out) {
    const auto pack = [](const uint8_t* c) { return static_cast<uint16_t>((c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3); };
    const auto back = [](uint16_t v, int (&c)[3]) { c[0] = (v >> 11) * 255 / 31; c[1] = (v >> 5 & 63) * 255 / 63; c[2] = (v & 31) * 255 / 31; };
    std::vector<uint16_t> colours;
    int opaque = 0;
    for (const uint8_t* c : block) if (c[3] >= 128) { colours.push_back(pack(c)); ++opaque; }
    if (opaque == 0) { std::memset(out, 0, 4); std::memset(out + 4, 0xFF, 4); return; }
    std::sort(colours.begin(), colours.end());
    colours.erase(std::unique(colours.begin(), colours.end()), colours.end());
    int best = INT_MAX;
    for (size_t i = 0; i < colours.size(); ++i) for (size_t j = i; j < colours.size(); ++j) {
        uint16_t a = colours[j], b = colours[i];
        int palette[4][3] = {}, n = 4;
        if (opaque < 16) { std::swap(a, b); n = 3; }          // a <= b: three colours, index 3 is transparent
        else if (a == b) { if (a < 0xFFFF) ++a; else --b; }   // a > b: four colours
        back(a, palette[0]);
        back(b, palette[1]);
        for (int k = 0; k < 3; ++k) {
            const int x = palette[0][k], y = palette[1][k];
            palette[2][k] = n == 3 ? (x + y) / 2 : (2 * x + y) / 3;
            palette[3][k] = (x + 2 * y) / 3;
        }
        int error = 0;
        uint32_t indices = 0;
        for (const uint8_t* c : block) {
            int index = 3, least = 0;
            if (c[3] >= 128) {
                least = INT_MAX;
                for (int p = 0; p < n; ++p) {
                    int e = 0;
                    for (int k = 0; k < 3; ++k) e += (palette[p][k] - c[k]) * (palette[p][k] - c[k]);
                    if (e < least) { least = e; index = p; }
                }
            }
            error += least;
            indices = indices << 2 | static_cast<uint32_t>(index);
        }
        if (error < best) {
            best = error;
            out[0] = a >> 8; out[1] = static_cast<uint8_t>(a); out[2] = b >> 8; out[3] = static_cast<uint8_t>(b);
            PutBe32(out + 4, indices);
        }
    }
}

// Straight RGBA in the picture's GX format (RGB5A3 or CMPR).
std::vector<uint8_t> Encode(const std::vector<uint8_t>& rgba, int w, int h, uint32_t format) {
    std::vector<uint8_t> out;
    const auto at = [&](int x, int y) { return &rgba[(static_cast<size_t>(y) * w + x) * 4]; };
    if (format == 5) {
        for (int by = 0; by < h; by += 4) for (int bx = 0; bx < w; bx += 4) for (int i = 0; i < 16; ++i) {
            const uint16_t v = Rgb5a3(at(bx + (i & 3), by + (i >> 2)));
            out.push_back(static_cast<uint8_t>(v >> 8));
            out.push_back(static_cast<uint8_t>(v));
        }
    } else if (format == 14) {
        for (int by = 0; by < h; by += 8) for (int bx = 0; bx < w; bx += 8) for (int s = 0; s < 4; ++s) {
            const uint8_t* block[16];
            for (int i = 0; i < 16; ++i) block[i] = at(bx + (s & 1) * 4 + (i & 3), by + (s >> 1) * 4 + (i >> 2));
            out.resize(out.size() + 8);
            EncodeCmprBlock(block, out.data() + out.size() - 8);
        }
    }
    return out;
}

std::vector<uint8_t> DrawButton(const ButtonPicture& pic) {
    const std::string device = ButtonIcons::PromptDevice();
    std::vector<std::string> icons;
    for (const LisControls::PromptInput& p : LisControls::Prompt(pic.prompt, device)) icons.push_back(ButtonIcons::Name(device, p.input, p.wholeStick));
    const int w = pic.width, h = pic.height;
    std::vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4, 0);
    if (icons.size() == 4) {
        // Up, left, down, right as four small keys in the shape of W A S D.
        const float cell = w / 3.0f;
        const float x[4] = {cell, 0, cell, 2 * cell}, y[4] = {h / 2.0f - 12, h / 2.0f, h / 2.0f, h / 2.0f};
        for (int i = 0; i < 4; ++i) ButtonIcons::DrawRow(rgba.data(), w, h, {&icons[i], 1}, x[i], y[i], cell, 12, 11, 0, 0);
    } else if (icons.size() == 2) {
        // Two inputs, one for each direction: the first above on the left, the second below on the right.
        ButtonIcons::DrawRow(rgba.data(), w, h, {&icons[0], 1}, 0, 0, w - 6.0f, h / 2.0f - 1, 20, 0, -1);
        ButtonIcons::DrawRow(rgba.data(), w, h, {&icons[1], 1}, 6, h / 2.0f - 1, w - 6.0f, h / 2.0f - 1, 20, 0, 1);
    } else {
        ButtonIcons::DrawRow(rgba.data(), w, h, icons, 0, pic.down - 1, static_cast<float>(w), static_cast<float>(h), 26, 1, 0);
    }
    return Encode(rgba, w, h, pic.format);
}

std::vector<uint8_t> Unpack(const PcPicture& pic) {
    std::vector<uint8_t> texels;
    texels.reserve(pic.size);
    for (uint32_t i = 0; i + 2 < pic.rleSize; i += 3)
        for (uint8_t n = 0; n < pic.rle[i]; ++n) { texels.push_back(pic.rle[i + 1]); texels.push_back(pic.rle[i + 2]); }
    return texels;
}

// The texels of a TPL's first picture, if it has the size and format the table names.
Span Texels(Span tpl, uint16_t width, uint16_t height, uint32_t format, uint32_t size) {
    if (tpl.size < 0x20 || Be32(tpl.p) != 0x0020AF30u) return {};
    const uint32_t table = Be32(tpl.p + 8);
    if (table + 8 > tpl.size) return {};
    const uint32_t ih = Be32(tpl.p + table);
    if (ih + 12 > tpl.size) return {};
    const uint32_t data = Be32(tpl.p + ih + 8);
    if (Be16(tpl.p + ih + 2) != width || Be16(tpl.p + ih) != height || Be32(tpl.p + ih + 4) != format || data + size > tpl.size) return {};
    return {tpl.p + data, size};
}

// Pictures in the game's memory, to draw them again in place. The game frees an archive without a word, so one is only
// touched while its memory still holds exactly what was written there.
struct Live {
    uint32_t address;
    const ButtonPicture* button;     // or:
    const PcPicture* title;
    std::vector<uint8_t> original, shown;
};
std::vector<Live> g_live;

bool Enabled();
bool EnterStarts();

std::vector<uint8_t> Wanted(const Live& live) {
    if (!Enabled() || (live.title && !EnterStarts())) return live.original;
    std::vector<uint8_t> texels = live.button ? DrawButton(*live.button) : Unpack(*live.title);
    return texels.size() == live.original.size() ? texels : live.original;
}

// --- layouts (NW4R brlyt) --------------------------------------------------------------------------------------
// Pane sections (pan1 / pic1 / txt1 / wnd1 / bnd1): flags +0x08 (bit 0 visible), name[16] +0x0C, translate +0x24,
// rotate +0x30 (z +0x38), scale +0x3C, size +0x44. Material (mat1): name[20], texture maps from +0x40
// ({u16 texture index, u8 wrapS, u8 wrapT}), count in the low nibble of the flags at +0x3C.
bool EditLayout(const PcLayoutEdit& e, Span lyt) {
    if (lyt.size < 0x10 || Be32(lyt.p) != 0x524C5954u) return false;   // "RLYT"
    uint32_t o = Be16(lyt.p + 0x0C);
    int texture = -1;
    while (o + 8 <= lyt.size) {
        uint8_t* s = lyt.p + o;
        const uint32_t size = Be32(s + 4);
        if (size < 8 || o + size > lyt.size) return false;
        const uint32_t magic = Be32(s);
        if (magic == 0x74786C31u && e.op == PcLayoutOp::MatTex) {   // txl1
            const uint16_t n = Be16(s + 8);
            for (uint16_t i = 0; i < n; ++i) {
                const uint32_t no = Be32(s + 12 + 8 * i);
                if (12 + no < size && std::strcmp(reinterpret_cast<const char*>(s + 12 + no), e.texture) == 0) texture = i;
            }
        } else if (magic == 0x6D617431u && e.op == PcLayoutOp::MatTex) {   // mat1
            if (texture < 0) return false;
            const uint16_t n = Be16(s + 8);
            for (uint16_t i = 0; i < n; ++i) {
                const uint32_t mo = Be32(s + 12 + 4 * i);
                if (mo + 0x44 > size) return false;
                if (std::strncmp(reinterpret_cast<const char*>(s + mo), e.name, 20) != 0) continue;
                if ((Be32(s + mo + 0x3C) & 0xF) == 0) return false;
                s[mo + 0x40] = static_cast<uint8_t>(texture >> 8);
                s[mo + 0x41] = static_cast<uint8_t>(texture);
                return true;
            }
        } else if ((magic == 0x70616E31u || magic == 0x70696331u || magic == 0x74787431u || magic == 0x776E6431u ||
                    magic == 0x626E6431u) && e.op != PcLayoutOp::MatTex && size >= 0x4C &&
                   std::strncmp(reinterpret_cast<const char*>(s + 0x0C), e.name, 16) == 0) {
            switch (e.op) {
            case PcLayoutOp::Visible: s[0x08] = static_cast<uint8_t>((s[0x08] & ~1) | (e.v[0] != 0.f ? 1 : 0)); break;
            case PcLayoutOp::Scale: PutF32(s + 0x3C, e.v[0]); PutF32(s + 0x40, e.v[1]); break;
            case PcLayoutOp::Trans: PutF32(s + 0x24, e.v[0]); PutF32(s + 0x28, e.v[1]); break;
            case PcLayoutOp::Rot: PutF32(s + 0x38, e.v[0]); break;
            default: break;
            }
            return true;
        }
        o += size;
    }
    return false;
}

// --- messages --------------------------------------------------------------------------------------------------
std::u16string Wide(std::string_view s) {
    // UTF-8 (key names of the player's keyboard layout) to UTF-16; every character here is in the basic plane.
    std::u16string out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = static_cast<uint8_t>(s[i]);
        const int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : 2;
        uint32_t v = more == 0 ? c : more == 1 ? c & 0x1F : c & 0x0F;
        for (int k = 1; k <= more && i + k < s.size(); ++k) v = v << 6 | (static_cast<uint8_t>(s[i + k]) & 0x3F);
        out.push_back(static_cast<char16_t>(v));
        i += 1 + more;
    }
    return out;
}

void Put(std::u16string& s, std::u16string_view tag, const std::u16string& by) {
    for (size_t at = s.find(tag); at != std::u16string::npos; at = s.find(tag, at + by.size())) s.replace(at, tag.size(), by);
}

// The name of an input in the text's language. Letters, symbols, F keys, rare keys and the names printed on a pad stay as
// they are.
std::u16string LocalName(const std::string& name, PcLanguage language) {
    struct Local { std::string_view name; const char16_t* in[5]; };  // French, Italian, German, Spanish, Japanese (PcLanguage order)
    static constexpr Local kLocal[] = {
        // Keys as SDL names them; "Keypad " goes before the key.
        {"Space", {u"la barre d'espace", u"la barra spaziatrice", u"Leertaste", u"la barra espaciadora", u"スペースキー"}},
        {"Return", {u"Entrée", u"Invio", u"Enter", u"Intro", u"Enterキー"}},
        {"Tab", {u"Tab", u"Tab", u"Tab", u"Tab", u"Tabキー"}},
        {"Backspace", {u"Retour arrière", u"Backspace", u"Rücktaste", u"Retroceso", u"Backspaceキー"}},
        {"Escape", {u"Échap", u"Esc", u"Esc", u"Esc", u"Escキー"}},
        {"CapsLock", {u"Verr. Maj", u"Bloc Maiusc", u"Feststelltaste", u"Bloq Mayús", u"CapsLockキー"}},
        {"Left Shift", {u"Maj gauche", u"Maiusc sinistro", u"Umschalt links", u"Mayús izquierda", u"左Shiftキー"}},
        {"Right Shift", {u"Maj droite", u"Maiusc destro", u"Umschalt rechts", u"Mayús derecha", u"右Shiftキー"}},
        {"Left Ctrl", {u"Ctrl gauche", u"Ctrl sinistro", u"Strg links", u"Ctrl izquierdo", u"左Ctrlキー"}},
        {"Right Ctrl", {u"Ctrl droite", u"Ctrl destro", u"Strg rechts", u"Ctrl derecho", u"右Ctrlキー"}},
        {"Left Alt", {u"Alt gauche", u"Alt sinistro", u"Alt links", u"Alt izquierdo", u"左Altキー"}},
        {"Right Alt", {u"Alt droite", u"Alt destro", u"Alt rechts", u"Alt derecho", u"右Altキー"}},
        {"Up", {u"la flèche haut", u"la freccia su", u"Pfeil hoch", u"la flecha arriba", u"↑キー"}},
        {"Down", {u"la flèche bas", u"la freccia giù", u"Pfeil runter", u"la flecha abajo", u"↓キー"}},
        {"Left", {u"la flèche gauche", u"la freccia sinistra", u"Pfeil links", u"la flecha izquierda", u"←キー"}},
        {"Right", {u"la flèche droite", u"la freccia destra", u"Pfeil rechts", u"la flecha derecha", u"→キー"}},
        {"PageUp", {u"Page haut", u"Pag su", u"Bild auf", u"Re Pág", u"PageUpキー"}},
        {"PageDown", {u"Page bas", u"Pag giù", u"Bild ab", u"Av Pág", u"PageDownキー"}},
        {"Home", {u"Début", u"Home", u"Pos1", u"Inicio", u"Homeキー"}},
        {"End", {u"Fin", u"Fine", u"Ende", u"Fin", u"Endキー"}},
        {"Insert", {u"Inser", u"Ins", u"Einfg", u"Insertar", u"Insertキー"}},
        {"Delete", {u"Suppr", u"Canc", u"Entf", u"Supr", u"Deleteキー"}},
        {"Mouse Side 1", {u"le bouton latéral 1 de la souris", u"il pulsante laterale 1 del mouse", u"Maus-Seitentaste 1", u"el botón lateral 1 del ratón", u"マウスのサイドボタン1"}},
        {"Mouse Side 2", {u"le bouton latéral 2 de la souris", u"il pulsante laterale 2 del mouse", u"Maus-Seitentaste 2", u"el botón lateral 2 del ratón", u"マウスのサイドボタン2"}},
        {"Keypad ", {u"Pavé num. ", u"Tast. num. ", u"Num ", u"Num ", u"テンキー"}},
        {"D-pad left", {u"la croix gauche", u"la croce sinistra", u"Steuerkreuz links", u"la cruceta izquierda", u"十字ボタン左"}},
        {"D-pad right", {u"la croix droite", u"la croce destra", u"Steuerkreuz rechts", u"la cruceta derecha", u"十字ボタン右"}},
        {"D-pad up", {u"la croix haut", u"la croce su", u"Steuerkreuz oben", u"la cruceta arriba", u"十字ボタン上"}},
        {"D-pad down", {u"la croix bas", u"la croce giù", u"Steuerkreuz unten", u"la cruceta abajo", u"十字ボタン下"}},
        {"Left button", {u"le bouton gauche", u"il pulsante sinistro", u"Knopf links", u"el botón izquierdo", u"左ボタン"}},
        {"Right button", {u"le bouton droit", u"il pulsante destro", u"Knopf rechts", u"el botón derecho", u"右ボタン"}},
        {"Upper button", {u"le bouton du haut", u"il pulsante in alto", u"Knopf oben", u"el botón superior", u"上ボタン"}},
        {"Lower button", {u"le bouton du bas", u"il pulsante in basso", u"Knopf unten", u"el botón inferior", u"下ボタン"}},
        {"Left shoulder", {u"la gâchette haute gauche", u"il dorsale sinistro", u"Schultertaste links", u"el botón superior izquierdo", u"左肩ボタン"}},
        {"Right shoulder", {u"la gâchette haute droite", u"il dorsale destro", u"Schultertaste rechts", u"el botón superior derecho", u"右肩ボタン"}},
        {"Left trigger", {u"la gâchette gauche", u"il grilletto sinistro", u"Trigger links", u"el gatillo izquierdo", u"左トリガー"}},
        {"Right trigger", {u"la gâchette droite", u"il grilletto destro", u"Trigger rechts", u"el gatillo derecho", u"右トリガー"}},
        {"Stick press", {u"clic du stick", u"clic levetta", u"Stick-Klick", u"clic de palanca", u"スティック押し込み"}},
        {"Touchpad press", {u"clic du pavé tactile", u"clic touchpad", u"Touchpad-Klick", u"clic del panel táctil", u"タッチパッド"}},
        {"Left grip", {u"la poignée gauche", u"l'impugnatura sinistra", u"Griff links", u"la empuñadura izquierda", u"左グリップ"}},
        {"Right grip", {u"la poignée droite", u"l'impugnatura destra", u"Griff rechts", u"la empuñadura derecha", u"右グリップ"}},
        {"Mouse Left", {u"le clic gauche", u"il clic sinistro", u"Maustaste links", u"el clic izquierdo", u"左クリック"}},
        {"Mouse Right", {u"le clic droit", u"il clic destro", u"Maustaste rechts", u"el clic derecho", u"右クリック"}},
        {"Mouse Middle", {u"le clic central", u"il clic centrale", u"Maustaste Mitte", u"el clic central", u"中クリック"}},
        {"Wheel Up", {u"la molette haut", u"la rotella su", u"Mausrad hoch", u"la rueda arriba", u"ホイール上"}},
        {"Wheel Down", {u"la molette bas", u"la rotella giù", u"Mausrad runter", u"la rueda abajo", u"ホイール下"}},
        {"Left stick left", {u"le stick gauche gauche", u"la levetta sinistra a sinistra", u"Stick L links", u"la palanca izquierda a la izquierda", u"左スティック左"}},
        {"Left stick right", {u"le stick gauche droite", u"la levetta sinistra a destra", u"Stick L rechts", u"la palanca izquierda a la derecha", u"左スティック右"}},
        {"Left stick up", {u"le stick gauche haut", u"la levetta sinistra su", u"Stick L oben", u"la palanca izquierda arriba", u"左スティック上"}},
        {"Left stick down", {u"le stick gauche bas", u"la levetta sinistra giù", u"Stick L unten", u"la palanca izquierda abajo", u"左スティック下"}},
        {"Left stick press", {u"le stick gauche (clic)", u"la levetta sinistra (clic)", u"Stick L (Klick)", u"la palanca izquierda (clic)", u"左スティック押し込み"}},
        {"Right stick left", {u"le stick droit gauche", u"la levetta destra a sinistra", u"Stick R links", u"la palanca derecha a la izquierda", u"右スティック左"}},
        {"Right stick right", {u"le stick droit droite", u"la levetta destra a destra", u"Stick R rechts", u"la palanca derecha a la derecha", u"右スティック右"}},
        {"Right stick up", {u"le stick droit haut", u"la levetta destra su", u"Stick R oben", u"la palanca derecha arriba", u"右スティック上"}},
        {"Right stick down", {u"le stick droit bas", u"la levetta destra giù", u"Stick R unten", u"la palanca derecha abajo", u"右スティック下"}},
        {"Right stick press", {u"le stick droit (clic)", u"la levetta destra (clic)", u"Stick R (Klick)", u"la palanca derecha (clic)", u"右スティック押し込み"}},
        {"Left trackpad left", {u"le pavé gauche gauche", u"il trackpad sinistro a sinistra", u"Trackpad L links", u"el panel izquierdo a la izquierda", u"左トラックパッド左"}},
        {"Left trackpad right", {u"le pavé gauche droite", u"il trackpad sinistro a destra", u"Trackpad L rechts", u"el panel izquierdo a la derecha", u"左トラックパッド右"}},
        {"Left trackpad up", {u"le pavé gauche haut", u"il trackpad sinistro su", u"Trackpad L oben", u"el panel izquierdo arriba", u"左トラックパッド上"}},
        {"Left trackpad down", {u"le pavé gauche bas", u"il trackpad sinistro giù", u"Trackpad L unten", u"el panel izquierdo abajo", u"左トラックパッド下"}},
        {"Left trackpad press", {u"le pavé gauche (clic)", u"il trackpad sinistro (clic)", u"Trackpad L (Klick)", u"el panel izquierdo (clic)", u"左トラックパッド押し込み"}},
        {"Right trackpad left", {u"le pavé droit gauche", u"il trackpad destro a sinistra", u"Trackpad R links", u"el panel derecho a la izquierda", u"右トラックパッド左"}},
        {"Right trackpad right", {u"le pavé droit droite", u"il trackpad destro a destra", u"Trackpad R rechts", u"el panel derecho a la derecha", u"右トラックパッド右"}},
        {"Right trackpad up", {u"le pavé droit haut", u"il trackpad destro su", u"Trackpad R oben", u"el panel derecho arriba", u"右トラックパッド上"}},
        {"Right trackpad down", {u"le pavé droit bas", u"il trackpad destro giù", u"Trackpad R unten", u"el panel derecho abajo", u"右トラックパッド下"}},
        {"Right trackpad press", {u"le pavé droit (clic)", u"il trackpad destro (clic)", u"Trackpad R (Klick)", u"el panel derecho (clic)", u"右トラックパッド押し込み"}},
    };
    const int index = static_cast<int>(language) - static_cast<int>(PcLanguage::Fr);
    if (index >= 0 && index < 5) for (const Local& l : kLocal) if (l.name == name) return l.in[index];
    if (constexpr std::string_view keypad = "Keypad "; index >= 0 && index < 5 && name.size() > keypad.size() && name.starts_with(keypad)) {
        const std::string key = name.substr(keypad.size());
        for (const Local& l : kLocal) if (l.name == keypad) return l.in[index] + LocalName(key == "Enter" ? "Return" : key, language);
    }
    return Wide(name);
}

// What an input bound to `prompt` is called; a whole stick in the text's language.
std::u16string NameOf(const char* prompt, PcLanguage language, const std::string& device) {
    static constexpr const char16_t* kLeftStick[] = {u"", u"", u"the left stick", u"le stick gauche", u"la levetta sinistra", u"den linken Stick", u"la palanca izquierda", u"左スティック"};
    static constexpr const char16_t* kRightStick[] = {u"", u"", u"the right stick", u"le stick droit", u"la levetta destra", u"dem rechten Stick", u"la palanca derecha", u"右スティック"};
    static constexpr const char16_t* kMouse[] = {u"", u"", u"the mouse", u"la souris", u"il mouse", u"der Maus", u"el ratón", u"マウス"};
    const bool point = std::string_view(prompt) == "point";
    const auto inputs = LisControls::Prompt(prompt, device);
    // A single Joy-Con has no stick for the pointer: the mouse still moves it.
    if (point && (device.empty() || std::none_of(inputs.begin(), inputs.end(), [](const auto& p) { return bool(p.input); }))) return kMouse[static_cast<int>(language)];
    std::u16string out;
    for (const LisControls::PromptInput& p : inputs) {
        if (p.wholeStick) return (point ? kRightStick : kLeftStick)[static_cast<int>(language)];
        if (!out.empty()) out += u'/';
        out += p.input ? LocalName(ButtonIcons::Label(device, p.input), language) : u"?";
    }
    return out;
}

// True while the actions a sentence names have their first keyboard / mouse binding.
bool FirstBindings(std::u16string_view generic) {
    using namespace LisControls;
    const auto has = [&](std::u16string_view tag) { return generic.find(tag) != std::u16string_view::npos; };
    return (!has(u"{grab}") || OnFirstDefaults({Grab})) && (!has(u"{pause}") || OnFirstDefaults({Pause})) && (!has(u"{c}") || OnFirstDefaults({ButtonC})) &&
           (!has(u"{z}") || Get("", SecondGrab)[1] == InputMapping::Key(SDL_SCANCODE_LCTRL)) && (!has(u"{move}") || OnFirstDefaults({MoveUp, MoveDown, MoveLeft, MoveRight})) &&
           (!has(u"{left}") || OnFirstDefaults({TurnLeft, TurnRight}));
}

std::u16string Rewrite(std::u16string text) {
    const std::string device = ButtonIcons::PromptDevice();
    for (const PcTextRule& rule : kTextRules) {
        if (text.find(rule.from) == std::u16string::npos) continue;
        std::u16string to;
        if (rule.language == PcLanguage::Any) to = rule.first;
        else if (rule.language == PcLanguage::Title) to = EnterStarts() ? rule.first : rule.generic;
        else if (device.empty() && FirstBindings(rule.generic)) {
            to = rule.first;
            // Letter keys by position: the name the player's keyboard has there.
            for (const auto& [tag, code, name] : {std::tuple{u"{W}", SDL_SCANCODE_W, "W"}, {u"{A}", SDL_SCANCODE_A, "A"}, {u"{S}", SDL_SCANCODE_S, "S"},
                                                  {u"{D}", SDL_SCANCODE_D, "D"}, {u"{Q}", SDL_SCANCODE_Q, "Q"}, {u"{E}", SDL_SCANCODE_E, "E"}}) Put(to, tag, Wide(KeyName(code, name)));
        } else {
            to = rule.generic;
            for (const auto& [tag, prompt] : {std::pair{u"{grab}", "grab"}, {u"{pause}", "pause"}, {u"{c}", "c"}, {u"{z}", "grab2"}, {u"{left}", "left"},
                                              {u"{right}", "right"}, {u"{move}", "move"}, {u"{point}", "point"}}) {
                if (to.find(tag) != std::u16string::npos) Put(to, tag, NameOf(prompt, rule.language, device));
            }
        }
        Put(text, rule.from, to);
    }
    return text;
}

// The rewritten text, or null where nothing changes. Remembered until a binding or the device changes.
const std::u16string* Rewritten(const std::u16string& text) {
    static std::map<std::u16string, std::u16string> known;
    static uint32_t generation = 0;
    if (const uint32_t now = ButtonIcons::Generation(); now != generation) { known.clear(); generation = now; }
    auto it = known.find(text);
    if (it == known.end()) it = known.emplace(text, Rewrite(text)).first;
    return it->second != text ? &it->second : nullptr;
}

bool Enabled() {
    static const bool off = [] { const char* e = std::getenv("LIS_PC_PROMPTS"); return e && e[0] == '0'; }();
    return !off && !RuntimeConfigFile::WiiRemotesEnabled() && !ButtonIcons::GameArt();
}

// "Press Enter" is only true for a keyboard whose Enter key confirms.
bool EnterStarts() {
    const auto& jump = InputMapping::Get("", LisControls::Jump);
    return ButtonIcons::PromptDevice().empty() && std::find(jump.begin(), jump.end(), InputMapping::Key(SDL_SCANCODE_RETURN)) != jump.end();
}

// LIS_PROMPTS_DUMP=<dir> (tests): for every device that comes into use, its button pictures as raw texels
// (<device>.<archive>.<picture>.bin) and every sentence as it reads then (<device>.txt, UTF-16BE).
void TestDump(const std::string& device) {
    const char* dir = std::getenv("LIS_PROMPTS_DUMP");
    if (!dir || !*dir) return;
    const std::string base = std::string(dir) + "/" + (device.empty() ? "keyboard" : device) + ".";
    const auto name = [](std::string_view path) { return std::string(path.substr(path.find_last_of('/') + 1)); };
    for (const Live& live : g_live) {
        if (!live.button) continue;
        if (FILE* f = std::fopen((base + name(live.button->pack) + "." + name(live.button->file) + ".bin").c_str(), "wb")) {
            std::fwrite(live.shown.data(), 1, live.shown.size(), f);
            std::fclose(f);
        }
    }
    if (FILE* f = std::fopen((base + "txt").c_str(), "wb")) {
        for (const PcTextRule& rule : kTextRules) {
            std::u16string line = Rewrite(rule.from);
            std::replace(line.begin(), line.end(), u'\n', u'|');
            for (const char16_t ch : line + u"\n") { std::fputc(ch >> 8, f); std::fputc(ch & 0xFF, f); }
        }
        std::fclose(f);
    }
}

} // namespace

namespace LisPcPrompts {

void PatchArchive(std::string_view pack, uint32_t addr, uint32_t size) {
    if (!Enabled() || size < 0x20) return;
    uint8_t* arc = Memory::GetPointer(addr, size);
    if (!arc || Be32(arc) != 0x55AA382Du) return;
    int pics = 0, edits = 0, skipped = 0;
    const auto take = [&](const ButtonPicture* button, const PcPicture* title, Span texels) {
        if (!texels.p) { ++skipped; return; }
        const uint32_t address = addr + static_cast<uint32_t>(texels.p - arc);
        Live live{address, button, title, std::vector<uint8_t>(texels.p, texels.p + texels.size), {}};
        live.shown = Wanted(live);
        std::memcpy(texels.p, live.shown.data(), live.shown.size());
        std::erase_if(g_live, [&](const Live& l) { return l.address == address; });
        g_live.push_back(std::move(live));
        ++pics;
    };
    for (const ButtonPicture& pic : kButtonPictures)
        if (pack == pic.pack) take(&pic, nullptr, Texels(ArcFile(arc, size, pic.file), pic.width, pic.height, pic.format, pic.size));
    for (const PcPicture& pic : kPictures)
        if (pack == pic.pack) take(nullptr, &pic, Texels(ArcFile(arc, size, pic.file), pic.width, pic.height, pic.format, pic.size));
    for (const PcLayoutEdit& e : kLayoutEdits) {
        if (pack != e.pack) continue;
        if (EditLayout(e, ArcFile(arc, size, e.file))) ++edits; else ++skipped;
    }
    if (pics || edits || skipped)
        std::fprintf(stderr, "[lis] button prompts: %.*s: %d picture(s), %d layout edit(s), %d skipped\n",
                     static_cast<int>(pack.size()), pack.data(), pics, edits, skipped);
}

void Update() {
    static uint32_t drawn = 0;
    const uint32_t now = ButtonIcons::Generation();
    if (now == drawn) return;
    drawn = now;
    int written = 0;
    std::erase_if(g_live, [&](Live& live) {
        const uint32_t size = static_cast<uint32_t>(live.shown.size());
        uint8_t* memory = Memory::GetPointer(live.address, size);
        if (!memory || std::memcmp(memory, live.shown.data(), size) != 0) return true;   // freed and used for something else
        std::vector<uint8_t> texels = Wanted(live);
        if (texels == live.shown) return false;
        std::memcpy(memory, texels.data(), size);
        GxNotifyGuestRamDmaWrite(live.address, size);
        live.shown = std::move(texels);
        ++written;
        return false;
    });
    const std::string device = ButtonIcons::PromptDevice();
    TestDump(device);
    std::fprintf(stderr, "[lis] button prompts: %s, %d of %zu picture(s) redrawn\n", device.empty() ? "keyboard" : device.c_str(), written, g_live.size());
}

} // namespace LisPcPrompts

namespace {

const uint32_t kReadNum = MKW_GADDR(8000ADA0);
const uint32_t kDirectMallocNum = MKW_GADDR(8000DE70);   // (heap, size, num)
const uint32_t kGetInBank = MKW_GADDR(8007C850);         // gmMess::GetInBank(bank, label): the text in the game's language
const uint32_t kGetCopy = MKW_GADDR(8007CA60);           // gmMess::GetCopy(label, slot)
const uint32_t kCopySlots = MKW_GADDR(80431598);         // ten slots of 0x80 bytes
const uint32_t kDirTable = MKW_GADDR(80313048);          // {char* path, s32 entrynum}[406]
constexpr uint32_t kDirCount = 406;
const uint32_t kDirSlots = MKW_GADDR(803E79E0), kDirSlotSize = 0x64, kDirSlotCount = 128;

std::string PackPath(uint32_t dirId) {
    if (dirId >= kDirCount) return {};
    const uint32_t p = Memory::Read32(kDirTable + dirId * 8);
    std::string s;
    for (uint32_t i = 0; i < 64; ++i) {
        const uint8_t c = Memory::Read8(p + i);
        if (!c) break;
        s.push_back(static_cast<char>(c));
    }
    return s;
}

uint32_t DecodedSize(uint32_t dirId) {
    for (uint32_t i = 0; i < kDirSlotCount; ++i) {
        const uint32_t slot = kDirSlots + i * kDirSlotSize;
        if (Memory::Read32(slot) == dirId) return Memory::Read32(slot + 0xC);
    }
    return 0;
}

uint32_t CallGuest(CpuContext* ctx, uint32_t fn, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
    ctx->gpr[3] = a; ctx->gpr[4] = b; ctx->gpr[5] = c;
    InvokeIndirectCpu(fn, ctx);
    return ctx->gpr[3];
}

// LIS_PROMPTS_DUMP=<dir>: write every patched buffer to <dir>/<pack name>.<entry>.bin (tests).
void Dump(const std::string& pack, uint32_t resId, uint32_t addr, uint32_t size) {
    const char* dir = std::getenv("LIS_PROMPTS_DUMP");
    if (!dir || !*dir) return;
    const uint8_t* p = Memory::GetPointer(addr, size);
    if (!p) return;
    const std::string base = pack.substr(pack.find_last_of('/') + 1);
    const std::string path = std::string(dir) + "/" + base + "." + std::to_string(resId & 0xFFFF) + ".bin";
    if (FILE* f = std::fopen(path.c_str(), "wb")) { std::fwrite(p, 1, size, f); std::fclose(f); }
}

bool HasPrompts(std::string_view pack) {
    for (const ButtonPicture& p : kButtonPictures) if (pack == p.pack) return true;
    for (const PcPicture& p : kPictures) if (pack == p.pack) return true;
    for (const PcLayoutEdit& e : kLayoutEdits) if (pack == e.pack) return true;
    return false;
}

std::u16string ReadText(uint32_t at, uint32_t most) {
    std::u16string s;
    for (uint32_t i = 0; i < most; ++i) {
        const uint16_t c = Memory::Read16(at + i * 2);
        if (c == 0) break;
        s.push_back(static_cast<char16_t>(c));
    }
    return s;
}

void WriteText(uint32_t at, std::u16string_view s) {
    for (size_t i = 0; i < s.size(); ++i) Memory::Write16(at + static_cast<uint32_t>(i) * 2, static_cast<uint16_t>(s[i]));
    Memory::Write16(at + static_cast<uint32_t>(s.size()) * 2, 0);
}

// Rewritten texts live in one block of the message heap, used round and round: a text stays far longer than a window.
constexpr uint32_t kTextBlock = 0x4000, kMessageHeap = 4, kPersistentTag = 0xFFFFFF00u;
uint32_t PlaceText(CpuContext* ctx, const std::u16string& text) {
    static uint32_t block = 0, at = 0;
    static std::vector<std::pair<std::u16string, uint32_t>> placed;
    const uint32_t size = static_cast<uint32_t>(text.size() + 1) * 2;
    if (size > kTextBlock / 4) return 0;
    for (const auto& [known, address] : placed) if (known == text) return address;
    if (!block) block = CallGuest(ctx, kDirectMallocNum, kMessageHeap, kTextBlock, kPersistentTag);
    if (!block) return 0;
    if (at + size > kTextBlock) { at = 0; placed.clear(); }
    WriteText(block + at, text);
    placed.push_back({text, block + at});
    at = (at + size + 3) & ~3u;
    return placed.back().second;
}

} // namespace

// HuData::ReadNum(resId, heapTag, heapMode), 8000ADA0: decode the pack entry, then put the bound buttons into it.
extern "C" void HuDataReadNum_LiS(CpuContext* ctx)
{
    const uint32_t resId = ctx->gpr[3], heapTag = ctx->gpr[4], heapMode = ctx->gpr[5];
    GuestFunctions::NextTranslation(kReadNum)(ctx);
    const uint32_t buf = ctx->gpr[3];
    if (!buf || !Enabled()) return;
    const std::string pack = PackPath(resId >> 16);
    if (pack.empty() || !HasPrompts(pack)) return;
    const uint32_t size = DecodedSize(resId >> 16);
    if (size == 0) {
        if (Trace()) std::fprintf(stderr, "[lis] button prompts: %s: decoded size not found\n", pack.c_str());
        return;
    }
    LisPcPrompts::PatchArchive(pack, buf, size);
    Dump(pack, resId, buf, size);
    ctx->gpr[3] = buf;
}
REGISTER_NATIVE_WRAPPER_AS(0x8000ADA0, HuDataReadNum_LiS, "HuDataReadNum_LiS");

extern "C" void MessGetInBank_LiS(CpuContext* ctx)
{
    GuestFunctions::NextTranslation(kGetInBank)(ctx);
    const uint32_t text = ctx->gpr[3];
    if (!text || !Enabled()) return;
    if (const std::u16string* fresh = Rewritten(ReadText(text, 2048))) {
        const uint32_t placed = PlaceText(ctx, *fresh);
        ctx->gpr[3] = placed ? placed : text;
    }
}
REGISTER_NATIVE_WRAPPER_AS(0x8007C850, MessGetInBank_LiS, "MessGetInBank_LiS");

extern "C" void MessGetCopy_LiS(CpuContext* ctx)
{
    const uint32_t slot = ctx->gpr[4];
    GuestFunctions::NextTranslation(kGetCopy)(ctx);
    if (slot >= 10 || !Enabled()) return;
    const uint32_t at = kCopySlots + slot * 0x80;
    if (const std::u16string* fresh = Rewritten(ReadText(at, 0x3F))) WriteText(at, std::u16string_view(*fresh).substr(0, 0x3F));
}
REGISTER_NATIVE_WRAPPER_AS(0x8007CA60, MessGetCopy_LiS, "MessGetCopy_LiS");
