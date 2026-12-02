#ifdef _MSC_VER
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#endif

#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#endif

#ifndef RN_TEST_TMP_DIR
#define RN_TEST_TMP_DIR "build/test_tmp"
#endif

namespace {

constexpr int32_t kWidth = 960;
constexpr int32_t kHeight = 540;

#ifdef _WIN32
HMODULE g_gl_dll = nullptr;

void* test_gl_proc(const char* name) {
    if (!name) return nullptr;
    PROC p = wglGetProcAddress(name);
    const uintptr_t v = reinterpret_cast<uintptr_t>(p);
    if (v != 0 && v != 1 && v != 2 && v != 3 && v != static_cast<uintptr_t>(-1)) {
        void* out = nullptr; std::memcpy(&out, &p, sizeof(out)); return out;
    }
    if (g_gl_dll) {
        FARPROC fp = GetProcAddress(g_gl_dll, name);
        void* out = nullptr; std::memcpy(&out, &fp, sizeof(out)); return out;
    }
    return nullptr;
}

template <typename Fn>
bool load_gl_fn(const char* name, Fn& out) {
    void* raw = test_gl_proc(name);
    if (!raw) return false;
    std::memcpy(&out, &raw, sizeof(out));
    return true;
}

struct GlFboContext {
    HWND hwnd = nullptr; HDC hdc = nullptr; HGLRC hglrc = nullptr;
    GLuint fbo = 0, color_tex = 0, depth_rbo = 0;
    void (APIENTRY* DeleteFramebuffers)(GLsizei, const GLuint*) = nullptr;
    void (APIENTRY* DeleteRenderbuffers)(GLsizei, const GLuint*) = nullptr;
};

bool init_wgl_and_fbo(GlFboContext& g) {
    g_gl_dll = LoadLibraryA("opengl32.dll");
    if (!g_gl_dll) return false;

    WNDCLASSA wc{}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "RnTestInspectWnd";
    RegisterClassA(&wc);
    g.hwnd = CreateWindowExA(0, wc.lpszClassName, "Inspect", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g.hwnd) return false;
    g.hdc = GetDC(g.hwnd);
    if (!g.hdc) return false;

    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd); pfd.nVersion = 1; pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24;
    const int pf = ChoosePixelFormat(g.hdc, &pfd);
    if (pf == 0 || !SetPixelFormat(g.hdc, pf, &pfd)) return false;

    HGLRC temp = wglCreateContext(g.hdc);
    if (!temp || !wglMakeCurrent(g.hdc, temp)) return false;
    HGLRC (WINAPI* create_attribs)(HDC, HGLRC, const int*) = nullptr;
    load_gl_fn("wglCreateContextAttribsARB", create_attribs);
    if (create_attribs) {
        const int attrs[] = {0x2091, 3, 0x2092, 3, 0x9126, 0x00000001, 0};
        HGLRC core = create_attribs(g.hdc, nullptr, attrs);
        if (core && wglMakeCurrent(g.hdc, core)) { wglDeleteContext(temp); g.hglrc = core; }
        else { if (core) wglDeleteContext(core); g.hglrc = temp; }
    } else {
        g.hglrc = temp;
    }

    void (APIENTRY* gen_fb)(GLsizei, GLuint*) = nullptr;
    void (APIENTRY* bind_fb)(GLenum, GLuint) = nullptr;
    void (APIENTRY* fb_tex2d)(GLenum, GLenum, GLenum, GLuint, GLint) = nullptr;
    void (APIENTRY* gen_rb)(GLsizei, GLuint*) = nullptr;
    void (APIENTRY* bind_rb)(GLenum, GLuint) = nullptr;
    void (APIENTRY* rb_storage)(GLenum, GLenum, GLsizei, GLsizei) = nullptr;
    void (APIENTRY* fb_rb)(GLenum, GLenum, GLenum, GLuint) = nullptr;
    GLenum (APIENTRY* check_fb)(GLenum) = nullptr;
    if (!load_gl_fn("glGenFramebuffers", gen_fb) || !load_gl_fn("glBindFramebuffer", bind_fb) ||
        !load_gl_fn("glFramebufferTexture2D", fb_tex2d) || !load_gl_fn("glGenRenderbuffers", gen_rb) ||
        !load_gl_fn("glBindRenderbuffer", bind_rb) || !load_gl_fn("glRenderbufferStorage", rb_storage) ||
        !load_gl_fn("glFramebufferRenderbuffer", fb_rb) || !load_gl_fn("glCheckFramebufferStatus", check_fb) ||
        !load_gl_fn("glDeleteFramebuffers", g.DeleteFramebuffers) || !load_gl_fn("glDeleteRenderbuffers", g.DeleteRenderbuffers)) {
        return false;
    }

    glGenTextures(1, &g.color_tex); glBindTexture(GL_TEXTURE_2D, g.color_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, kWidth, kHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gen_rb(1, &g.depth_rbo); bind_rb(0x8D41u, g.depth_rbo); rb_storage(0x8D41u, 0x81A6u, kWidth, kHeight);
    gen_fb(1, &g.fbo); bind_fb(0x8D40u, g.fbo);
    fb_tex2d(0x8D40u, 0x8CE0u, GL_TEXTURE_2D, g.color_tex, 0); fb_rb(0x8D40u, 0x8D00u, 0x8D41u, g.depth_rbo);
    return check_fb(0x8D40u) == 0x8CD5u;
}

void cleanup_wgl_and_fbo(GlFboContext& g) {
    if (g.fbo && g.DeleteFramebuffers) g.DeleteFramebuffers(1, &g.fbo);
    if (g.depth_rbo && g.DeleteRenderbuffers) g.DeleteRenderbuffers(1, &g.depth_rbo);
    if (g.color_tex) glDeleteTextures(1, &g.color_tex);
    if (g.hglrc) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(g.hglrc); }
    if (g.hdc && g.hwnd) ReleaseDC(g.hwnd, g.hdc);
    if (g.hwnd) DestroyWindow(g.hwnd);
    if (g_gl_dll) { FreeLibrary(g_gl_dll); g_gl_dll = nullptr; }
}
#endif

void ensure_dir_exists(const std::string& dir) {
#ifdef _WIN32
    std::string acc;
    for (char c : dir) {
        acc.push_back(c);
        if ((c == '/' || c == '\\') && acc.size() > 1 && acc[acc.size() - 2] != ':') CreateDirectoryA(acc.c_str(), nullptr);
    }
    CreateDirectoryA(dir.c_str(), nullptr);
#else
    (void)dir;
#endif
}

bool save_bmp_rgba(const std::string& path, const uint8_t* rgba, int32_t w, int32_t h) {
    const uint32_t stride = static_cast<uint32_t>((w * 3 + 3) & ~3);
    const uint32_t img_bytes = stride * static_cast<uint32_t>(h);
    const uint32_t file_bytes = 54u + img_bytes, off = 54u, dib = 40u;
    const uint16_t planes = 1u, bpp = 24u;
    uint8_t hdr[54]{};
    hdr[0] = 'B'; hdr[1] = 'M';
    std::memcpy(&hdr[2], &file_bytes, 4); std::memcpy(&hdr[10], &off, 4);
    std::memcpy(&hdr[14], &dib, 4);       std::memcpy(&hdr[18], &w, 4);
    std::memcpy(&hdr[22], &h, 4);         std::memcpy(&hdr[26], &planes, 2);
    std::memcpy(&hdr[28], &bpp, 2);       std::memcpy(&hdr[34], &img_bytes, 4);
    std::FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) return false;
    std::fwrite(hdr, 1, 54, fp);
    std::vector<uint8_t> row(stride, 0);
    for (int32_t y = h - 1; y >= 0; --y) {
        const uint8_t* src = rgba + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u;
        for (int32_t x = 0; x < w; ++x) {
            const size_t sx = static_cast<size_t>(x);
            row[sx * 3u] = src[sx * 4u + 2u]; row[sx * 3u + 1u] = src[sx * 4u + 1u]; row[sx * 3u + 2u] = src[sx * 4u];
        }
        std::fwrite(row.data(), 1, stride, fp);
    }
    std::fclose(fp);
    return true;
}

bool has_pixel_variance(const uint8_t* rgba, int32_t w, int32_t h) {
    uint8_t lo = 255, hi = 0;
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
    for (size_t i = 0; i < n; i += 4u) {
        for (size_t c = 0; c < 3u; ++c) { lo = std::min(lo, rgba[i + c]); hi = std::max(hi, rgba[i + c]); }
    }
    return (hi - lo) > 20;
}

inline void put_px(std::vector<uint8_t>& buf, int w, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u;
    buf[i] = r; buf[i + 1u] = g; buf[i + 2u] = b; buf[i + 3u] = a;
}

void fill_tile(std::vector<uint8_t>& atlas, int tile, uint8_t br, uint8_t bg, uint8_t bb, uint8_t ba, int mode) {
    const int tx = (tile & 15) * 16, ty = ((tile >> 4) & 15) * 16;
    for (int py = 0; py < 16; ++py) {
        for (int px = 0; px < 16; ++px) {
            uint32_t h = static_cast<uint32_t>(px) * 374761393u + static_cast<uint32_t>(py) * 668265263u + static_cast<uint32_t>(tile) * 97u;
            h = (h ^ (h >> 13)) * 1274126177u;
            const int n = static_cast<int>((h ^ (h >> 16)) & 31u) - 16;
            int r = br + n, g = bg + n, b = bb + n, a = ba;
            if (mode == 1 && py < 4 + (px % 3 == 0 ? 1 : 0)) { r = 120 + n; g = 180 + n; b = 85 + n; }
            else if (mode == 2) { if (py >= 4 + (px % 3 == 0 ? 1 : 0)) a = 0; else { r = g = b = 215 + n; a = 255; } }
            else if (mode == 3 && ((px + py * 3) % 5 == 0)) a = 0;
            else if (mode == 4 && (py % 4 == 0 || (px == 0 && (py / 4) % 2 == 0) || (px == 8 && (py / 4) % 2 == 1))) { r -= 28; g -= 28; b -= 28; }
            else if (mode == 5) { if (px < 7 || px > 8 || py < 4) a = 0; if (px >= 7 && px <= 8 && py >= 4 && py <= 6) { r = 255; g = 225; b = 95; a = 255; } }
            else if (mode == 6) { if (!((px == 3 || px == 7 || px == 12) && py > 3) && !((px == 4 || px == 8 || px == 11) && py > 6)) a = 0; }
            else if (mode == 7) { if (px >= 5 && px <= 10 && py >= 2 && py <= 6) { r = 225; g = 35; b = 45; a = 255; } else if ((px == 7 || px == 8) && py >= 7) { r = 50; g = 140; b = 45; a = 255; } else a = 0; }
            else if (mode == 8 && (px + py) % 7 == 0) { r = 230; g = 248; b = 255; a = 210; }
            else if (mode >= 10) { const bool c = ((px * 5 + py * 3) % 13 <= (mode - 10)) && ((px ^ py) & 1); r = g = b = c ? 20 : 128; a = 255; }
            put_px(atlas, 256, tx + px, ty + py,
                   static_cast<uint8_t>(std::clamp(r, 0, 255)), static_cast<uint8_t>(std::clamp(g, 0, 255)),
                   static_cast<uint8_t>(std::clamp(b, 0, 255)), static_cast<uint8_t>(std::clamp(a, 0, 255)));
        }
    }
}

std::vector<uint8_t> make_terrain_atlas() {
    std::vector<uint8_t> a(256 * 256 * 4, 255);
    struct TileSpec { int t; uint8_t r, g, b, a; int m; };
    static constexpr TileSpec kTiles[] = {
        {0,205,205,205,255,0},{1,128,128,128,255,0},{2,134,96,67,255,0},{3,134,96,67,255,1},{38,210,210,210,255,2},
        {4,160,125,78,255,4},{16,112,112,112,255,4},{18,218,208,158,255,0},{20,104,82,52,255,0},{21,150,122,82,255,0},
        {52,195,195,195,255,3},{66,240,246,255,255,0},{67,140,205,245,150,8},{80,135,95,55,255,5},{39,210,210,210,255,6},
        {12,210,40,40,255,7},{205,45,105,225,165,0}
    };
    for (const auto& ts : kTiles) fill_tile(a, ts.t, ts.r, ts.g, ts.b, ts.a, ts.m);
    for (int s = 0; s < 10; ++s) fill_tile(a, RN_CRACK_BASE_TILE + s, 128, 128, 128, 255, 10 + s);
    return a;
}

std::vector<uint8_t> make_font_atlas(uint8_t widths[256]) {
    static constexpr uint64_t kG[95] = {
        0x000000000ULL,0x108420084ULL,0x294A00000ULL,0x297D5F528ULL,0x11E460F88ULL,0x64444444CULL,0x114512456ULL,0x188400000ULL,0x088842108ULL,0x208421110ULL,0x008A8F8A8ULL,0x00847C420ULL,
        0x000000314ULL,0x00007C000ULL,0x000000180ULL,0x044444440ULL,0x393A75C70ULL,0x11842109CULL,0x3908C843EULL,0x39087043CULL,0x0D4A7E210ULL,0x7D07C107CULL,0x3907D18B8ULL,0x7C2222108ULL,
        0x3949714B8ULL,0x394978470ULL,0x008000200ULL,0x008000314ULL,0x044882084ULL,0x000F80F80ULL,0x208208888ULL,0x3908C8004ULL,0x393B74078ULL,0x1149FC631ULL,0x7949E463EULL,0x3908410B8ULL,
        0x79294A53CULL,0x7D087107EULL,0x7D0871040ULL,0x39085D4B8ULL,0x4631FC631ULL,0x38842109CULL,0x0C21094B8ULL,0x4654C2491ULL,0x42108423EULL,0x46ED6B631ULL,0x46B56A631ULL,0x39294A538ULL,
        0x7949E4210ULL,0x39294AC99ULL,0x7949E4A51ULL,0x39083043CULL,0x7C8421084ULL,0x46318C638ULL,0x46318A884ULL,0x4631AD6B1ULL,0x462A22A31ULL,0x462A21084ULL,0x7C222223EULL,0x38842109CULL,
        0x410410401ULL,0x38210843CULL,0x114800000ULL,0x00000001FULL,0x208200000ULL,0x0007094B9ULL,0x42174A53CULL,0x000741078ULL,0x04274A538ULL,0x00074F878ULL,0x1948E4210ULL,0x00074A38EULL,
        0x42174A529ULL,0x10042108CULL,0x080210948ULL,0x4214CA491ULL,0x18842108CULL,0x000DF6B51ULL,0x00074A529ULL,0x00074A538ULL,0x00074A5E8ULL,0x00074A389ULL,0x0006CA420ULL,0x0007C207CULL,
        0x210F2108CULL,0x0008C6339ULL,0x0008C6284ULL,0x0008C6B55ULL,0x0008A22A2ULL,0x0008C538EULL,0x000FC443EULL,0x18888208CULL,0x108421084ULL,0x30820888CULL,0x00B400000ULL
    };
    std::vector<uint8_t> tex(128 * 128 * 4, 0);
    std::fill(widths, widths + 256, 6);
    widths[static_cast<size_t>(' ')] = 4;
    for (int ch = 32; ch <= 126; ++ch) {
        const uint64_t g = kG[ch - 32];
        const int gx = (ch & 15) * 8, gy = (ch >> 4) * 8;
        int max_c = (ch == ' ') ? 2 : 0;
        for (int r = 0; r < 7; ++r) {
            const uint32_t bits = static_cast<uint32_t>((g >> ((6 - r) * 5)) & 31u);
            for (int c = 0; c < 5; ++c) {
                if ((bits >> (4 - c)) & 1u) { put_px(tex, 128, gx + c, gy + r, 255, 255, 255, 255); max_c = std::max(max_c, c); }
            }
        }
        widths[ch] = static_cast<uint8_t>(max_c + 2);
    }
    return tex;
}

std::vector<uint8_t> make_env_tex(int kind) {
    std::vector<uint8_t> tex(64 * 64 * 4, 0);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            if (kind <= 1) {
                const float dx = static_cast<float>(x) - 31.5f, dy = static_cast<float>(y) - 31.5f;
                if (dx * dx + dy * dy <= 576.0f) {
                    const uint8_t v = (kind == 0) ? 255 : (((x - 24) * (x - 24) + (y - 24) * (y - 24) < 36) ? 165 : 230);
                    put_px(tex, 64, x, y, v, kind == 0 ? 245 : v, kind == 0 ? 195 : static_cast<uint8_t>(v + 15), 255);
                }
            } else if (kind == 2 && std::sin(x * 0.25f) * std::cos(y * 0.25f) + 0.5f * std::sin((x + y) * 0.15f) > 0.1f) {
                put_px(tex, 64, x, y, 255, 255, 255, 235);
            } else if (kind == 3 && x % 8 == 2 && (y + x * 3) % 16 < 10) {
                put_px(tex, 64, x, y, 160, 195, 255, 210);
            } else if (kind == 4 && (x % 16 == 4 || x % 16 == 5) && (y % 16 == 4 || y % 16 == 5)) {
                put_px(tex, 64, x, y, 250, 252, 255, 235);
            }
        }
    }
    return tex;
}

std::vector<uint8_t> make_items_tex() {
    std::vector<uint8_t> tex(256 * 256 * 4, 0);
    const int tx = (18 & 15) * 16, ty = (18 >> 4) * 16;
    for (int i = 2; i < 14; ++i) { put_px(tex, 256, tx + i, ty + 15 - i, 130, 90, 50, 255); put_px(tex, 256, tx + i, ty + 14 - i, 150, 105, 60, 255); }
    for (int i = 6; i < 14; ++i) { put_px(tex, 256, tx + i, ty + 2, 110, 225, 235, 255); put_px(tex, 256, tx + 13, ty + i - 4, 90, 200, 215, 255); }
    return tex;
}

void setup_styles(rn_block_style s[RN_BLOCK_STYLE_COUNT]) {
    for (int i = 0; i < RN_BLOCK_STYLE_COUNT; ++i) s[i] = rn_block_style{RN_SHAPE_NONE, RN_BF_NONE, {-1,-1,-1,-1,-1,-1}, -1, 0,0,0, 1,1,1};
    struct StyleRow { int id; rn_shape sh; uint32_t fl; int16_t b, t, side, ov; };
    static constexpr StyleRow kRows[] = {
        {1,RN_SHAPE_CUBE,RN_BF_OPAQUE,1,1,1,-1}, {2,RN_SHAPE_CUBE,RN_BF_OPAQUE|RN_BF_GRASS_TINT|RN_BF_SIDE_OVERLAY,2,0,3,38},
        {3,RN_SHAPE_CUBE,RN_BF_OPAQUE,2,2,2,-1}, {4,RN_SHAPE_CUBE,RN_BF_OPAQUE,16,16,16,-1},
        {5,RN_SHAPE_CUBE,RN_BF_OPAQUE,4,4,4,-1}, {12,RN_SHAPE_CUBE,RN_BF_OPAQUE,18,18,18,-1},
        {17,RN_SHAPE_CUBE,RN_BF_OPAQUE,21,21,20,-1}, {18,RN_SHAPE_CUBE,RN_BF_CUTOUT|RN_BF_FOLIAGE_TINT,52,52,52,-1},
        {79,RN_SHAPE_CUBE,RN_BF_TRANSLUCENT|RN_BF_CULL_SELF,67,67,67,-1}, {80,RN_SHAPE_CUBE,RN_BF_OPAQUE,66,66,66,-1},
        {9,RN_SHAPE_FLUID,RN_BF_TRANSLUCENT|RN_BF_LIQUID|RN_BF_CULL_SELF,205,205,205,-1}, {31,RN_SHAPE_CROSS,RN_BF_CUTOUT|RN_BF_GRASS_TINT,39,39,39,-1},
        {38,RN_SHAPE_CROSS,RN_BF_CUTOUT,12,12,12,-1}, {50,RN_SHAPE_TORCH,RN_BF_CUTOUT|RN_BF_EMISSIVE,80,80,80,-1},
        {67,RN_SHAPE_STAIRS,RN_BF_NONE,16,16,16,-1}, {85,RN_SHAPE_FENCE,RN_BF_NONE,4,4,4,-1}
    };
    for (const auto& r : kRows) s[r.id] = rn_block_style{r.sh, r.fl, {r.b, r.t, r.side, r.side, r.side, r.side}, r.ov, 0,0,0, 1,1,1};
}

struct TestChunk { std::vector<uint8_t> blocks, meta, sky, blk; std::vector<uint32_t> grass, foliage; };

void set_nibble(std::vector<uint8_t>& arr, size_t bi, uint8_t v) {
    uint8_t& b = arr[bi >> 1];
    b = (bi & 1u) ? static_cast<uint8_t>((b & 0x0Fu) | ((v & 0x0Fu) << 4)) : static_cast<uint8_t>((b & 0xF0u) | (v & 0x0Fu));
}

void build_island(TestChunk chunks[9], std::vector<uint8_t>& heightmap, std::vector<uint8_t>& is_snow) {
    heightmap.assign(48 * 48, 62); is_snow.assign(48 * 48, 0);
    for (int i = 0; i < 9; ++i) {
        chunks[i].blocks.assign(RN_CHUNK_BLOCKS_SIZE, 0); chunks[i].meta.assign(RN_CHUNK_NIBBLE_SIZE, 0);
        chunks[i].sky.assign(RN_CHUNK_NIBBLE_SIZE, 0xFF); chunks[i].blk.assign(RN_CHUNK_NIBBLE_SIZE, 0);
        chunks[i].grass.assign(RN_CHUNK_AREA, 0x79C05Au);  chunks[i].foliage.assign(RN_CHUNK_AREA, 0x59AE30u);
    }
    auto set_blk = [&](int wx, int y, int wz, uint8_t id) {
        if (wx < -16 || wx >= 32 || wz < -16 || wz >= 32 || y < 0 || y >= 128) return;
        chunks[((wz + 16) / 16) * 3 + ((wx + 16) / 16)].blocks[static_cast<size_t>((((wx + 16) % 16) * 16 + ((wz + 16) % 16)) * 128 + y)] = id;
    };
    for (int wz = -16; wz < 32; ++wz) for (int wx = -16; wx < 32; ++wx) {
        const float dist = std::sqrt(static_cast<float>((wx - 8) * (wx - 8) + (wz - 8) * (wz - 8)));
        const int top = std::clamp(static_cast<int>(66.0f - dist * 0.25f + 2.5f * std::sin(wx * 0.2f) * std::cos(wz * 0.2f)), 60, 72);
        for (int y = 58; y < top; ++y) set_blk(wx, y, wz, (y < top - 3) ? 1 : 3);
        const size_t hi = static_cast<size_t>((wz + 16) * 48 + (wx + 16));
        if (top <= 64) {
            set_blk(wx, top, wz, 12); heightmap[hi] = 65;
            for (int y = top + 1; y <= 64; ++y) set_blk(wx, y, wz, (y == 64 && wx > 12) ? 79 : 9);
        } else {
            const bool snowy = (wx < -2 && wz > 12);
            set_blk(wx, top, wz, snowy ? 80 : 2);
            heightmap[hi] = static_cast<uint8_t>(top + 1); is_snow[hi] = snowy ? 1 : 0;
            if (!snowy && ((wx + wz * 3) & 7) == 0) set_blk(wx, top + 1, wz, 31);
            if (!snowy && wx == 6 && wz == 10) set_blk(wx, top + 1, wz, 38);
        }
        chunks[((wz + 16) / 16) * 3 + ((wx + 16) / 16)].grass[static_cast<size_t>(((wz + 16) % 16) * 16 + ((wx + 16) % 16))] = (wx > 8) ? 0x8EB971u : 0x6EB848u;
    }
    for (int y = 66; y <= 71; ++y) { for (int x = 3; x <= 7; ++x) set_blk(x, y, 4, 1); for (int z = 4; z <= 8; ++z) set_blk(3, y, z, 1); }
    for (int x = 3; x <= 7; ++x) for (int z = 4; z <= 8; ++z) set_blk(x, 71, z, 1);
    set_blk(5, 67, 6, 67); set_blk(6, 67, 7, 85); set_blk(7, 67, 7, 85); set_blk(5, 68, 5, 50); set_blk(9, 68, 9, 50);
    for (int y = 67; y <= 71; ++y) set_blk(11, y, 6, 17);
    for (int dy = 70; dy <= 73; ++dy) for (int dz = (dy==73?-1:-2); dz <= (dy==73?1:2); ++dz) for (int dx = (dy==73?-1:-2); dx <= (dy==73?1:2); ++dx) {
        if (!(dx == 0 && dz == 0 && dy <= 71)) set_blk(11 + dx, dy, 6 + dz, 18);
    }
    const int lights[2][3] = {{5, 68, 5}, {9, 68, 9}};
    for (int c = 0; c < 9; ++c) for (int lx = 0; lx < 16; ++lx) for (int lz = 0; lz < 16; ++lz) for (int y = 60; y <= 75; ++y) {
        int best = 0;
        for (const auto& lt : lights) best = std::max(best, 14 - (std::abs((c % 3 - 1) * 16 + lx - lt[0]) + std::abs(y - lt[1]) + std::abs((c / 3 - 1) * 16 + lz - lt[2])));
        if (best > 0) set_nibble(chunks[c].blk, static_cast<size_t>((lx * 16 + lz) * 128 + y), static_cast<uint8_t>(best));
    }
}

void draw_hud_overlay(rn_ctx* rn, rn_tex terrain, rn_tex items) {
    rn_ui_begin(rn, 2.0f);
    const float lw = static_cast<float>(kWidth) * 0.5f, lh = static_cast<float>(kHeight) * 0.5f;
    const rn_rect ch_h{lw * 0.5f - 5.0f, lh * 0.5f - 0.5f, 10.0f, 1.0f, 0, 0, 1, 1, 0xFFFFFFC0u};
    const rn_rect ch_v{lw * 0.5f - 0.5f, lh * 0.5f - 5.0f, 1.0f, 10.0f, 0, 0, 1, 1, 0xFFFFFFC0u};
    rn_ui_rect(rn, 0, &ch_h); rn_ui_rect(rn, 0, &ch_v);

    const float hb_w = 182.0f, hb_h = 22.0f, hb_x = (lw - hb_w) * 0.5f, hb_y = lh - 24.0f;
    const rn_rect bg{hb_x, hb_y, hb_w, hb_h, 0, 0, 1, 1, 0x202020B0u};
    rn_ui_rect(rn, 0, &bg);
    for (int i = 0; i < 9; ++i) {
        const rn_rect slot{hb_x + 1.0f + static_cast<float>(i) * 20.0f, hb_y + 1.0f, 18.0f, 18.0f, 0, 0, 1, 1, (i == 0) ? 0xFFFFFF60u : 0x55555580u};
        rn_ui_rect(rn, 0, &slot);
    }
    const uint8_t hb_blocks[5] = {2, 1, 5, 17, 18};
    for (int i = 0; i < 5; ++i) rn_ui_block(rn, terrain, hb_blocks[i], 0, hb_x + 2.0f + static_cast<float>(i) * 20.0f, hb_y + 2.0f, 16.0f);
    const rn_rect pick{hb_x + 102.0f, hb_y + 2.0f, 16.0f, 16.0f, 2.0f / 16.0f, 1.0f / 16.0f, 3.0f / 16.0f, 2.0f / 16.0f, 0xFFFFFFFFu};
    rn_ui_rect(rn, items, &pick);

    for (int i = 0; i < 10; ++i) {
        const rn_rect heart{hb_x + static_cast<float>(i) * 8.0f, hb_y - 11.0f, 7.0f, 7.0f, 0, 0, 1, 1, (i < 8) ? 0xE02020FFu : 0x303030C0u};
        const rn_rect armor{hb_x + static_cast<float>(i) * 8.0f, hb_y - 20.0f, 7.0f, 7.0f, 0, 0, 1, 1, (i < 6) ? 0xC8D0E0FFu : 0x303030C0u};
        rn_ui_rect(rn, 0, &heart); rn_ui_rect(rn, 0, &armor);
    }
    rn_frame_stats st{}; rn_stats(rn, &st); char buf[256];
    std::snprintf(buf, sizeof(buf), "\xC2\xA7" "fMC b1.7.3 Renderer (GL 3.3)\n\xC2\xA7" "eChunks: %u drawn / %u culled\n\xC2\xA7" "aTris: %u  Draws: %u  VRAM: %zu KB",
                  st.chunks_drawn, st.chunks_culled, st.triangles, st.draw_calls, st.vram_bytes / 1024u);
    rn_ui_text(rn, 4.0f, 4.0f, buf, 0xFFFFFFFFu, true); rn_ui_end(rn);
}

} // namespace

int main(int argc, char** argv) {
    (void)argc; (void)argv;
#ifndef _WIN32
    std::printf("test_inspect: skipping Win32 WGL harness on non-Windows host.\n");
    return 0;
#else
    GlFboContext glctx{};
    if (!init_wgl_and_fbo(glctx)) { std::fprintf(stderr, "WGL/FBO init failed\n"); cleanup_wgl_and_fbo(glctx); return 1; }
    const rn_config cfg{test_gl_proc, kWidth, kHeight};
    rn_ctx* rn = rn_create(&cfg);
    if (!rn) { std::fprintf(stderr, "rn_create failed: %s\n", rn_last_error()); cleanup_wgl_and_fbo(glctx); return 1; }

    const rn_options opt{true, true, 70.0f, 48.0f, 128.0f, 0.25f};
    rn_set_options(rn, &opt);
    rn_block_style styles[RN_BLOCK_STYLE_COUNT]{}; setup_styles(styles);
    rn_set_blocks(rn, styles, RN_BLOCK_STYLE_COUNT);

    uint8_t font_widths[256]{};
    const auto terrain_px = make_terrain_atlas(), font_px = make_font_atlas(font_widths), items_px = make_items_tex();
    const auto sun_px = make_env_tex(0), moon_px = make_env_tex(1), clouds_px = make_env_tex(2), rain_px = make_env_tex(3), snow_px = make_env_tex(4);
    std::vector<uint8_t> skin_px(64 * 32 * 4, 255);
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 64; ++x) put_px(skin_px, 64, x, y, y < 20 ? 210 : 185, y < 20 ? 165 : 140, y < 20 ? 130 : 110, 255);
    const rn_tex terrain_tex = rn_tex_create(rn, terrain_px.data(), 256, 256, false), font_tex = rn_tex_create(rn, font_px.data(), 128, 128, false);
    const rn_tex sun_tex = rn_tex_create(rn, sun_px.data(), 64, 64, false), moon_tex = rn_tex_create(rn, moon_px.data(), 64, 64, false);
    const rn_tex clouds_tex = rn_tex_create(rn, clouds_px.data(), 64, 64, true), rain_tex = rn_tex_create(rn, rain_px.data(), 64, 64, true);
    const rn_tex snow_tex = rn_tex_create(rn, snow_px.data(), 64, 64, true), items_tex = rn_tex_create(rn, items_px.data(), 256, 256, false);
    const rn_tex skin_tex = rn_tex_create(rn, skin_px.data(), 64, 32, false);
    rn_set_font(rn, font_tex, font_widths);

    TestChunk chunks[9]; std::vector<uint8_t> heightmap, is_snow;
    build_island(chunks, heightmap, is_snow);
    for (int cz = -1; cz <= 1; ++cz) for (int cx = -1; cx <= 1; ++cx) {
        rn_chunk_view view{}; view.chunk_x = cx; view.chunk_z = cz;
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            const int nx = cx + dx, nz = cz + dz;
            if (nx >= -1 && nx <= 1 && nz >= -1 && nz <= 1) {
                const TestChunk& tc = chunks[(nz + 1) * 3 + (nx + 1)];
                view.neighbors[(dz + 1) * 3 + (dx + 1)] = rn_chunk_slice{
                    tc.blocks.data(), tc.meta.data(), tc.sky.data(), tc.blk.data(), tc.grass.data(), tc.foliage.data()};
            }
        }
        rn_mesh mesh{};
        const bool ok = rn_build_chunk(styles, &view, true, true, &mesh) && rn_upload_chunk(rn, cx, cz, &mesh);
        rn_free_mesh(&mesh);
        if (!ok) { std::fprintf(stderr, "Chunk build/upload failed: %s\n", rn_last_error()); rn_destroy(rn); cleanup_wgl_and_fbo(glctx); return 1; }
    }

    const std::string out_dir = RN_TEST_TMP_DIR;
    ensure_dir_exists(out_dir);
    std::vector<uint8_t> shot(static_cast<size_t>(kWidth) * static_cast<size_t>(kHeight) * 4u, 0);
    const rn_camera cam{-3.5, 73.5, -2.5, 132.0f, 18.0f, 0.0f, 0.05f, 256.0f};
    const rn_aabb sel_box{3.0f, 67.0f, 4.0f, 4.0f, 68.0f, 5.0f};
    const rn_hand_state hand_block{RN_HAND_BLOCK, 2, 0, 0, 0.15f, 1.0f, 0.0f, 0.0f, 15, 0};
    const rn_hand_state hand_empty{RN_HAND_EMPTY, 0, 0, 0, 0.35f, 1.0f, 0.0f, 0.0f, 6, 12};
    const rn_hand_state hand_item{RN_HAND_ITEM, 0, 0, 18, 0.25f, 1.0f, 0.0f, 0.0f, 12, 0};

    auto capture = [&](const char* name) -> bool {
        rn_frame_stats st{}; rn_stats(rn, &st);
        std::printf("[%s] loaded=%u drawn=%u culled=%u tris=%u draws=%u vram=%zu\n",
                    name, st.chunks_loaded, st.chunks_drawn, st.chunks_culled, st.triangles, st.draw_calls, st.vram_bytes);
        return st.triangles > 0 && st.draw_calls > 0 && rn_screenshot(rn, shot.data(), kWidth, kHeight) &&
               has_pixel_variance(shot.data(), kWidth, kHeight) && save_bmp_rgba(out_dir + "/" + name, shot.data(), kWidth, kHeight);
    };

    bool all_ok = true;
    const rn_sky_env env_day{0.08f, 1.0f, 0.0f, 0.0f, 12.0f, 0, RN_SUBMERGE_NONE};
    rn_frame_begin(rn, &cam, &env_day); rn_draw_sky(rn, sun_tex, moon_tex, clouds_tex); rn_draw_world(rn, terrain_tex);
    rn_draw_selection(rn, &sel_box, terrain_tex, -1); rn_draw_hand(rn, terrain_tex, items_tex, skin_tex, &hand_block); rn_frame_end(rn);
    all_ok = all_ok && capture("render_day.bmp");

    const rn_box mob_boxes[2] = {
        {8.0f, 67.5f, 8.0f, 0.8f, 1.6f, 0.8f, 0.0f, 35.0f, 0.0f, 0.0f, 0.0f, 0.0625f, 0.0625f, 0xE0C0A0FFu, 2, 12, false},
        {9.5f, 68.0f, 7.5f, 0.6f, 0.6f, 0.6f, 15.0f, -20.0f, 10.0f, 0.0625f, 0.0f, 0.125f, 0.0625f, 0xFF6040FFu, 4, 14, false}
    };
    const rn_sky_env env_night{0.50f, 0.25f, 0.0f, 0.0f, 20.0f, 0, RN_SUBMERGE_NONE};
    rn_frame_begin(rn, &cam, &env_night); rn_draw_sky(rn, sun_tex, moon_tex, clouds_tex); rn_draw_world(rn, terrain_tex);
    rn_draw_boxes(rn, terrain_tex, mob_boxes, 2); rn_draw_hand(rn, terrain_tex, items_tex, skin_tex, &hand_empty); rn_frame_end(rn);
    all_ok = all_ok && capture("render_night_ao.bmp");

    const rn_weather_view wv{-16, -16, 48, 48, heightmap.data(), is_snow.data(), 1.25f};
    const rn_sky_env env_rain{0.15f, 0.7f, 0.9f, 0.3f, 25.0f, 0, RN_SUBMERGE_NONE};
    rn_frame_begin(rn, &cam, &env_rain); rn_draw_sky(rn, sun_tex, moon_tex, clouds_tex); rn_draw_world(rn, terrain_tex);
    rn_draw_weather(rn, rain_tex, snow_tex, &wv); rn_draw_selection(rn, &sel_box, terrain_tex, 5);
    rn_draw_hand(rn, terrain_tex, items_tex, skin_tex, &hand_item); rn_frame_end(rn);
    all_ok = all_ok && capture("render_weather.bmp");

    const rn_sky_env env_hud{0.08f, 1.0f, 0.0f, 0.0f, 30.0f, 0, RN_SUBMERGE_NONE};
    rn_frame_begin(rn, &cam, &env_hud); rn_draw_sky(rn, sun_tex, moon_tex, clouds_tex); rn_draw_world(rn, terrain_tex);
    draw_hud_overlay(rn, terrain_tex, items_tex); rn_frame_end(rn);
    all_ok = all_ok && capture("render_hud.bmp");

    // Far Lands camera-relative precision test near X = 12,550,816
    rn_clear_chunks(rn);
    rn_chunk_view fl_view{}; fl_view.chunk_x = 784426; fl_view.chunk_z = 0;
    fl_view.neighbors[4] = rn_chunk_slice{chunks[4].blocks.data(), chunks[4].meta.data(), chunks[4].sky.data(), chunks[4].blk.data(), chunks[4].grass.data(), chunks[4].foliage.data()};
    rn_mesh fl_mesh{};
    all_ok = all_ok && rn_build_chunk(styles, &fl_view, true, true, &fl_mesh) && rn_upload_chunk(rn, 784426, 0, &fl_mesh);
    rn_free_mesh(&fl_mesh);
    const rn_camera fl_cam{12550819.5, 67.5, 11.5, 52.1250f, 31.5451f, 0.0f, 0.05f, 256.0f};
    rn_frame_begin(rn, &fl_cam, &env_day); rn_draw_world(rn, terrain_tex); rn_frame_end(rn);
    rn_frame_stats fl_st{}; rn_stats(rn, &fl_st);
    std::printf("[farlands] drawn=%u tris=%u\n", fl_st.chunks_drawn, fl_st.triangles);
    all_ok = all_ok && fl_st.chunks_drawn >= 1u && fl_st.triangles > 0u &&
             rn_screenshot(rn, shot.data(), kWidth, kHeight) && has_pixel_variance(shot.data(), kWidth, kHeight);

    rn_destroy(rn); cleanup_wgl_and_fbo(glctx);
    return all_ok ? 0 : 1;
#endif
}
