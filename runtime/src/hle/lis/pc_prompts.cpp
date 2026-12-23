// PC keyboard / mouse prompts for Lost in Shadow: the game's Wii Remote / Nunchuk button prompts are swapped for
// the PC scheme (docs/pc-controls-proposal.md) in the game's data right after it is decoded, in memory only.
//
// What is changed (vault entities/main-dol-layout, "Button prompts"):
//  - pictures inside layout archives (U8): the tutorial / gimmick prompt buttons of data/lyt_tutori.bin
//    (timg/bu_*.tpl), the memories page's A button (data/lyt_p_memor.bin) and the title's "Press any button" line
//    (data/lyt_title{,_us,_en_eu,_fr,_ge,_it,_sp}.bin timg/press_*.tpl). The replacements are drawn by
//    tools/pc_prompts (nothing taken from the game), pre-encoded in the format of the picture they replace and
//    written over its texels; a picture whose size or format differs from the PAL disc's is left alone;
//  - the stick prompts' panes in tutori.brlyt (straightened, pointed at their own key pictures, bases hidden),
//    since the game flips and turns one stick picture for up / down / crawl and a key's letter must not be;
//  - sentences in the message banks (data/mes_*.bin) that name Wii controls, rewritten in EN / FR / IT / GE / SP / JP;
//    {W} {A} {S} {D} {Q} {E} become the names of the keys at those positions on the player's keyboard.
//
// Hook: HuData::ReadNum(resId, heapTag, heapMode) 8000ADA0, which every one of these packs goes through (layouts
// from HuLyt::OpenEx 80076900, banks from gmMess::Load 8007C440); both parse the returned buffer in place right
// after it returns and keep pointers into it, so the buffer is patched before the game sees it. ReadNum leaves the
// decoded size in its dir slot (0x803E79E0 + i*0x64: dirId +0, rawSize +0xC). A longer bank gets a new block from
// the same heap with the same tag (HuMem::DirectMallocNum 8000DE70; heapMode 2 -> HuMem::DirectMalloc), tagged
// with the resId (HuMem::SetBlockTag 8000E5B0), and the old one is freed (HuMem::DirectFree 8000DEB0, by pointer).
// The pack path comes from the game's dir table 0x80313048 ({char* path, s32 entrynum}, index = resId >> 16).
// (Ghidra lost_in_shadow 2026-12-20; vault entities/main-dol-layout, "Data packs (HuData)".)
// Nothing is changed while real Wii Remotes are switched on in the settings, or with LIS_PC_PROMPTS=0.
#include "pc_prompts.h"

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

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct PcPicture {
    uint8_t layout;            // 0 any keyboard, 1 QWERTY / QWERTZ, 2 AZERTY
    const char* pack;          // disc path of the pack, e.g. "data/lyt_tutori.bin"
    const char* file;          // path inside the archive, e.g. "timg/bu_a.tpl"
    uint16_t width, height;
    uint32_t format, size;     // GX texture format and texel bytes of the game's picture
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

struct PcTextRule {
    const char* pack;
    const char16_t* from;
    const char16_t* to;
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

int KeyboardLayout() {
    return KeyName(SDL_SCANCODE_W, "W") == "Z" && KeyName(SDL_SCANCODE_A, "A") == "Q" ? 2 : 1;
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
bool PutPicture(const PcPicture& pic, Span tpl) {
    if (tpl.size < 0x20 || Be32(tpl.p) != 0x0020AF30u) return false;
    const uint32_t table = Be32(tpl.p + 8);
    if (table + 8 > tpl.size) return false;
    const uint32_t ih = Be32(tpl.p + table);
    if (ih + 12 > tpl.size) return false;
    const uint16_t h = Be16(tpl.p + ih), w = Be16(tpl.p + ih + 2);
    const uint32_t fmt = Be32(tpl.p + ih + 4), data = Be32(tpl.p + ih + 8);
    if (w != pic.width || h != pic.height || fmt != pic.format || data + pic.size > tpl.size) return false;
    std::vector<uint8_t> texels;
    texels.reserve(pic.size);
    for (uint32_t i = 0; i + 2 < pic.rleSize; i += 3)
        for (uint8_t n = 0; n < pic.rle[i]; ++n) { texels.push_back(pic.rle[i + 1]); texels.push_back(pic.rle[i + 2]); }
    if (texels.size() != pic.size) return false;
    std::memcpy(tpl.p + data, texels.data(), texels.size());
    return true;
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

// --- message banks ---------------------------------------------------------------------------------------------
std::u16string Fill(std::u16string s) {
    static const std::pair<const char16_t*, std::string> keys[] = {
        {u"{W}", KeyName(SDL_SCANCODE_W, "W")}, {u"{A}", KeyName(SDL_SCANCODE_A, "A")},
        {u"{S}", KeyName(SDL_SCANCODE_S, "S")}, {u"{D}", KeyName(SDL_SCANCODE_D, "D")},
        {u"{Q}", KeyName(SDL_SCANCODE_Q, "Q")}, {u"{E}", KeyName(SDL_SCANCODE_E, "E")},
    };
    for (const auto& [tag, name] : keys) {
        const std::u16string t(tag), n(name.begin(), name.end());
        for (size_t at = s.find(t); at != std::u16string::npos; at = s.find(t, at + n.size())) s.replace(at, t.size(), n);
    }
    return s;
}

bool Enabled() {
    static const bool off = [] { const char* e = std::getenv("LIS_PC_PROMPTS"); return e && e[0] == '0'; }();
    return !off && !RuntimeConfigFile::WiiRemotesEnabled();
}

} // namespace

namespace LisPcPrompts {

bool HasTextRules(std::string_view pack) {
    if (!Enabled()) return false;
    for (const PcTextRule& r : kTextRules) if (pack == r.pack) return true;
    return false;
}

void PatchArchive(std::string_view pack, uint32_t addr, uint32_t size) {
    if (!Enabled() || size < 0x20) return;
    uint8_t* arc = Memory::GetPointer(addr, size);
    if (!arc || Be32(arc) != 0x55AA382Du) return;
    const int layout = KeyboardLayout();
    int pics = 0, edits = 0, skipped = 0;
    for (const PcPicture& pic : kPictures) {
        if (pack != pic.pack || (pic.layout != 0 && pic.layout != layout)) continue;
        if (PutPicture(pic, ArcFile(arc, size, pic.file))) ++pics; else ++skipped;
    }
    for (const PcLayoutEdit& e : kLayoutEdits) {
        if (pack != e.pack) continue;
        if (EditLayout(e, ArcFile(arc, size, e.file))) ++edits; else ++skipped;
    }
    if (pics || edits || skipped)
        std::fprintf(stderr, "[lis] PC prompts: %.*s: %d picture(s), %d layout edit(s), %d skipped (keyboard layout %d)\n",
                     static_cast<int>(pack.size()), pack.data(), pics, edits, skipped, layout);
}

std::vector<uint8_t> RewriteBank(std::string_view pack, const uint8_t* bank, uint32_t size) {
    if (!HasTextRules(pack) || size < 2 || bank[0] != 0xFE || bank[1] != 0xFF) return {};
    std::u16string text;
    text.reserve(size / 2);
    for (uint32_t i = 2; i + 1 < size; i += 2) text.push_back(static_cast<char16_t>(bank[i] << 8 | bank[i + 1]));
    int hits = 0;
    for (const PcTextRule& r : kTextRules) {
        if (pack != r.pack) continue;
        const std::u16string from(r.from), to = Fill(r.to);
        for (size_t at = text.find(from); at != std::u16string::npos; at = text.find(from, at + to.size())) {
            text.replace(at, from.size(), to);
            ++hits;
        }
    }
    if (hits == 0) return {};
    std::vector<uint8_t> out{0xFE, 0xFF};
    out.reserve(text.size() * 2 + 4);
    for (char16_t c : text) { out.push_back(static_cast<uint8_t>(c >> 8)); out.push_back(static_cast<uint8_t>(c)); }
    std::fprintf(stderr, "[lis] PC prompts: %.*s: %d sentence(s) rewritten, %u -> %zu bytes\n",
                 static_cast<int>(pack.size()), pack.data(), hits, size, out.size());
    return out;
}

} // namespace LisPcPrompts

namespace {

const uint32_t kReadNum = MKW_GADDR(8000ADA0);
const uint32_t kDirectMallocNum = MKW_GADDR(8000DE70);   // (heap, size, num)
const uint32_t kSetBlockTag = MKW_GADDR(8000E5B0);       // (ptr, tag)
const uint32_t kDirectFree = MKW_GADDR(8000DEB0);        // (ptr)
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

bool Wanted(std::string_view pack) {
    for (const PcPicture& p : kPictures) if (pack == p.pack) return true;
    for (const PcLayoutEdit& e : kLayoutEdits) if (pack == e.pack) return true;
    return LisPcPrompts::HasTextRules(pack);
}

} // namespace

// HuData::ReadNum(resId, heapTag, heapMode), 8000ADA0: decode the pack entry, then apply the PC prompts to it.
extern "C" void HuDataReadNum_LiS(CpuContext* ctx)
{
    const uint32_t resId = ctx->gpr[3], heapTag = ctx->gpr[4], heapMode = ctx->gpr[5];
    GuestFunctions::NextTranslation(kReadNum)(ctx);
    const uint32_t buf = ctx->gpr[3];
    if (!buf || !Enabled()) return;
    const std::string pack = PackPath(resId >> 16);
    if (pack.empty() || !Wanted(pack)) return;
    const uint32_t size = DecodedSize(resId >> 16);
    if (size == 0) {
        if (Trace()) std::fprintf(stderr, "[lis] PC prompts: %s: decoded size not found\n", pack.c_str());
        return;
    }
    LisPcPrompts::PatchArchive(pack, buf, size);
    if (!LisPcPrompts::HasTextRules(pack)) Dump(pack, resId, buf, size);
    if (LisPcPrompts::HasTextRules(pack)) {
        const uint8_t* bank = Memory::GetPointer(buf, size);
        std::vector<uint8_t> text = bank ? LisPcPrompts::RewriteBank(pack, bank, size) : std::vector<uint8_t>{};
        if (!text.empty()) {
            const uint32_t n = static_cast<uint32_t>((text.size() + 1) & ~1u);
            uint32_t fresh = 0;
            if (heapMode != 2) {
                const uint32_t heap = (heapMode == 1 || heapMode == 3 || heapMode == 4 || heapMode == 5) ? heapMode : 0;
                fresh = CallGuest(ctx, kDirectMallocNum, heap, n, heapTag);
            }
            if (fresh) {
                if (uint8_t* dst = Memory::GetPointer(fresh, n)) {
                    std::memcpy(dst, text.data(), text.size());
                    CallGuest(ctx, kSetBlockTag, fresh, resId);
                    CallGuest(ctx, kDirectFree, buf);
                    Dump(pack, resId, fresh, static_cast<uint32_t>(text.size()));
                    ctx->gpr[3] = fresh;
                    return;
                }
                CallGuest(ctx, kDirectFree, fresh);
            }
            std::fprintf(stderr, "[lis] PC prompts: %s: no block for the rewritten bank, kept the game's text\n", pack.c_str());
        }
    }
    ctx->gpr[3] = buf;
}
REGISTER_NATIVE_WRAPPER_AS(0x8000ADA0, HuDataReadNum_LiS, "HuDataReadNum_LiS");
