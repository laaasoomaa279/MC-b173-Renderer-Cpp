#ifndef RENDERER_INTERNAL_HPP
#define RENDERER_INTERNAL_HPP

#include "renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

/*
We made this internal header to act as the shared C++20 spine connecting all 9 translation units inside src/ behind the frozen C11 ABI in renderer.h
Everything here stays strictly private to the library — our local OpenGL 3.3 Core types/constants/function table, minimal 3D math & frustum PODs, internal GPU vertex layouts, rn_ctx state, and cross-file prototypes
No <windows.h>, no <GL/gl.h>, no GLM, no GLSL shader strings, and no giant block geometry tables belong here... those live strictly inside their own .cpp files so every unit stays clean, fast to compile, and comfortably under 500 lines

We hope this spine keeps every file in src/ aligned with zero symbol mismatches... Thank you
*/

#if defined(_WIN32) && !defined(__CYGWIN__)
#define RN_GLAPI __stdcall
#else
#define RN_GLAPI
#endif

namespace rn_internal {

/* --- 1. Local OpenGL 3.3 Core Types, Constants & Function Table (No <GL/gl.h>) --- */

using GLenum     = uint32_t;
using GLboolean  = uint8_t;
using GLbitfield = uint32_t;
using GLubyte    = uint8_t;
using GLint      = int32_t;
using GLuint     = uint32_t;
using GLsizei    = int32_t;
using GLfloat    = float;
using GLchar     = char;
using GLintptr   = intptr_t;
using GLsizeiptr = ptrdiff_t;

namespace glc {

inline constexpr GLboolean  kFalse               = 0;
inline constexpr GLboolean  kTrue                = 1;
inline constexpr GLenum     kNoError             = 0;
inline constexpr GLbitfield kDepthBufferBit      = 0x00000100u;
inline constexpr GLbitfield kColorBufferBit      = 0x00004000u;

inline constexpr GLenum kLines                   = 0x0001u;
inline constexpr GLenum kTriangles               = 0x0004u;
inline constexpr GLenum kLess                    = 0x0201u;
inline constexpr GLenum kLequal                  = 0x0203u;
inline constexpr GLenum kAlways                  = 0x0207u;

inline constexpr GLenum kZero                    = 0u;
inline constexpr GLenum kOne                     = 1u;
inline constexpr GLenum kSrcAlpha                = 0x0302u;
inline constexpr GLenum kOneMinusSrcAlpha        = 0x0303u;
inline constexpr GLenum kDstColor                = 0x0306u;
inline constexpr GLenum kOneMinusDstColor        = 0x0307u;
inline constexpr GLenum kSrcColor                = 0x0300u;

inline constexpr GLenum kFront                   = 0x0404u;
inline constexpr GLenum kBack                    = 0x0405u;
inline constexpr GLenum kFrontAndBack            = 0x0408u;
inline constexpr GLenum kCw                      = 0x0900u;
inline constexpr GLenum kCcw                     = 0x0901u;

inline constexpr GLenum kCullFace                = 0x0B44u;
inline constexpr GLenum kDepthTest               = 0x0B71u;
inline constexpr GLenum kBlend                   = 0x0BE2u;
inline constexpr GLenum kScissorTest             = 0x0C11u;
inline constexpr GLenum kPolygonOffsetFill       = 0x8037u;

inline constexpr GLenum kUnpackAlignment         = 0x0CF5u;
inline constexpr GLenum kPackAlignment           = 0x0D05u;
inline constexpr GLenum kTexture2D               = 0x0DE1u;
inline constexpr GLenum kUnsignedByte            = 0x1401u;
inline constexpr GLenum kUnsignedShort           = 0x1403u;
inline constexpr GLenum kUnsignedInt             = 0x1405u;
inline constexpr GLenum kFloat                   = 0x1406u;

inline constexpr GLenum kRgba                    = 0x1908u;
inline constexpr GLenum kRgba8                   = 0x8058u;
inline constexpr GLenum kNearest                 = 0x2600u;
inline constexpr GLenum kLinear                  = 0x2601u;
inline constexpr GLenum kTextureMagFilter        = 0x2800u;
inline constexpr GLenum kTextureMinFilter        = 0x2801u;
inline constexpr GLenum kTextureWrapS            = 0x2802u;
inline constexpr GLenum kTextureWrapT            = 0x2803u;
inline constexpr GLenum kRepeat                  = 0x2901u;
inline constexpr GLenum kClampToEdge             = 0x812Fu;
inline constexpr GLenum kTexture0                = 0x84C0u;

inline constexpr GLenum kArrayBuffer             = 0x8892u;
inline constexpr GLenum kStreamDraw              = 0x88E0u;
inline constexpr GLenum kStaticDraw              = 0x88E4u;
inline constexpr GLenum kDynamicDraw             = 0x88E8u;

inline constexpr GLenum kFragmentShader          = 0x8B30u;
inline constexpr GLenum kVertexShader            = 0x8B31u;
inline constexpr GLenum kCompileStatus           = 0x8B81u;
inline constexpr GLenum kLinkStatus              = 0x8B82u;
inline constexpr GLenum kInfoLogLength           = 0x8B84u;

}

struct GlApi {
    GLenum (RN_GLAPI* GetError)() = nullptr;
    void   (RN_GLAPI* Viewport)(GLint x, GLint y, GLsizei w, GLsizei h) = nullptr;
    void   (RN_GLAPI* ClearColor)(GLfloat r, GLfloat g, GLfloat b, GLfloat a) = nullptr;
    void   (RN_GLAPI* Clear)(GLbitfield mask) = nullptr;
    void   (RN_GLAPI* Enable)(GLenum cap) = nullptr;
    void   (RN_GLAPI* Disable)(GLenum cap) = nullptr;
    void   (RN_GLAPI* DepthFunc)(GLenum func) = nullptr;
    void   (RN_GLAPI* DepthMask)(GLboolean flag) = nullptr;
    void   (RN_GLAPI* BlendFunc)(GLenum sfactor, GLenum dfactor) = nullptr;
    void   (RN_GLAPI* CullFace)(GLenum mode) = nullptr;
    void   (RN_GLAPI* FrontFace)(GLenum mode) = nullptr;
    void   (RN_GLAPI* LineWidth)(GLfloat width) = nullptr;
    void   (RN_GLAPI* PolygonOffset)(GLfloat factor, GLfloat units) = nullptr;
    void   (RN_GLAPI* PixelStorei)(GLenum pname, GLint param) = nullptr;
    void   (RN_GLAPI* ReadPixels)(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* data) = nullptr;

    GLuint (RN_GLAPI* CreateShader)(GLenum type) = nullptr;
    void   (RN_GLAPI* ShaderSource)(GLuint shader, GLsizei count, const GLchar* const* src, const GLint* len) = nullptr;
    void   (RN_GLAPI* CompileShader)(GLuint shader) = nullptr;
    void   (RN_GLAPI* GetShaderiv)(GLuint shader, GLenum pname, GLint* params) = nullptr;
    void   (RN_GLAPI* GetShaderInfoLog)(GLuint shader, GLsizei max_len, GLsizei* len, GLchar* log) = nullptr;
    void   (RN_GLAPI* DeleteShader)(GLuint shader) = nullptr;

    GLuint (RN_GLAPI* CreateProgram)() = nullptr;
    void   (RN_GLAPI* AttachShader)(GLuint prog, GLuint shader) = nullptr;
    void   (RN_GLAPI* LinkProgram)(GLuint prog) = nullptr;
    void   (RN_GLAPI* GetProgramiv)(GLuint prog, GLenum pname, GLint* params) = nullptr;
    void   (RN_GLAPI* GetProgramInfoLog)(GLuint prog, GLsizei max_len, GLsizei* len, GLchar* log) = nullptr;
    void   (RN_GLAPI* DeleteProgram)(GLuint prog) = nullptr;
    void   (RN_GLAPI* UseProgram)(GLuint prog) = nullptr;
    GLint  (RN_GLAPI* GetUniformLocation)(GLuint prog, const GLchar* name) = nullptr;
    void   (RN_GLAPI* Uniform1i)(GLint loc, GLint v0) = nullptr;
    void   (RN_GLAPI* Uniform1f)(GLint loc, GLfloat v0) = nullptr;
    void   (RN_GLAPI* Uniform3f)(GLint loc, GLfloat v0, GLfloat v1, GLfloat v2) = nullptr;
    void   (RN_GLAPI* Uniform4f)(GLint loc, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3) = nullptr;
    void   (RN_GLAPI* UniformMatrix4fv)(GLint loc, GLsizei count, GLboolean transpose, const GLfloat* value) = nullptr;

    void   (RN_GLAPI* GenVertexArrays)(GLsizei n, GLuint* arrays) = nullptr;
    void   (RN_GLAPI* DeleteVertexArrays)(GLsizei n, const GLuint* arrays) = nullptr;
    void   (RN_GLAPI* BindVertexArray)(GLuint array) = nullptr;
    void   (RN_GLAPI* GenBuffers)(GLsizei n, GLuint* buffers) = nullptr;
    void   (RN_GLAPI* DeleteBuffers)(GLsizei n, const GLuint* buffers) = nullptr;
    void   (RN_GLAPI* BindBuffer)(GLenum target, GLuint buffer) = nullptr;
    void   (RN_GLAPI* BufferData)(GLenum target, GLsizeiptr size, const void* data, GLenum usage) = nullptr;
    void   (RN_GLAPI* EnableVertexAttribArray)(GLuint index) = nullptr;
    void   (RN_GLAPI* VertexAttribPointer)(GLuint idx, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* ptr) = nullptr;
    void   (RN_GLAPI* VertexAttribIPointer)(GLuint idx, GLint size, GLenum type, GLsizei stride, const void* ptr) = nullptr;
    void   (RN_GLAPI* DrawArrays)(GLenum mode, GLint first, GLsizei count) = nullptr;

    void   (RN_GLAPI* GenTextures)(GLsizei n, GLuint* textures) = nullptr;
    void   (RN_GLAPI* DeleteTextures)(GLsizei n, const GLuint* textures) = nullptr;
    void   (RN_GLAPI* ActiveTexture)(GLenum texture) = nullptr;
    void   (RN_GLAPI* BindTexture)(GLenum target, GLuint texture) = nullptr;
    void   (RN_GLAPI* TexParameteri)(GLenum target, GLenum pname, GLint param) = nullptr;
    void   (RN_GLAPI* TexImage2D)(GLenum target, GLint lvl, GLint internal_fmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void* data) = nullptr;
    void   (RN_GLAPI* TexSubImage2D)(GLenum target, GLint lvl, GLint xoff, GLint yoff, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void* data) = nullptr;
};


struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

struct Mat4 {
    float m[16]{}; // Column-major layout matching OpenGL glUniformMatrix4fv(..., GL_FALSE, ...)
};

struct Frustum {
    Vec4 planes[6]{}; // Left, Right, Bottom, Top, Near, Far (normalized inward)
};


#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
void        set_error(const char* fmt, ...); // <- writes formatted message into thread-local buffer for rn_last_error()
void        clear_error();                   // <- clears thread-local error buffer once a call succeeds
const char* get_error();                     // <- returns borrowed thread-local error string (never NULL)

inline constexpr size_t block_idx(int x, int y, int z) noexcept { // <- flat XZY index inside a 16x128x16 chunk
    return static_cast<size_t>((x * RN_CHUNK_DEPTH + z) * RN_CHUNK_HEIGHT + y);
}

inline constexpr size_t height_idx(int x, int z) noexcept { // <- flat ZX index inside 16x16 heightmap/tint maps
    return static_cast<size_t>(z * RN_CHUNK_WIDTH + x);
}

inline uint8_t nibble_get_fast(const uint8_t* nibbles, size_t bidx) noexcept { // <- reads 4-bit nibble without bounds overhead
    const uint8_t byte = nibbles[bidx >> 1];
    return static_cast<uint8_t>((bidx & 1u) ? ((byte >> 4) & 0x0Fu) : (byte & 0x0Fu));
}

inline constexpr uint64_t chunk_key(int32_t cx, int32_t cz) noexcept { // <- packs signed (cx, cz) into a unique 64-bit map key
    return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
            static_cast<uint64_t>(static_cast<uint32_t>(cz));
}

inline constexpr void unpack_rgba(uint32_t rgba, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) noexcept { // <- splits 0xRRGGBBAA into 4 channel bytes
    r = static_cast<uint8_t>((rgba >> 24) & 0xFFu);
    g = static_cast<uint8_t>((rgba >> 16) & 0xFFu);
    b = static_cast<uint8_t>((rgba >> 8)  & 0xFFu);
    a = static_cast<uint8_t>(rgba & 0xFFu);
}

inline constexpr void tile_uv_bounds(int16_t tile, float& u0, float& v0, float& u1, float& v1) noexcept { // <- maps 0..255 tile index on 16x16 atlas into normalized UV bounds
    const int tx = tile & 15;
    const int ty = (tile >> 4) & 15;
    constexpr float kStep = 1.0f / 16.0f;
    u0 = static_cast<float>(tx) * kStep;
    v0 = static_cast<float>(ty) * kStep;
    u1 = u0 + kStep;
    v1 = v0 + kStep;
}


static_assert(sizeof(rn_vertex) == 24, "rn_vertex must stay tightly packed at 24 bytes");

struct SkyVertex { // 24 bytes: sky dome, sun, moon, stars, and clouds
    float   x, y, z;
    float   u, v;
    uint8_t r, g, b, a;
};

struct BoxVertex { // 28 bytes: entity boxes, billboards, weather curtains, cracks, and held hand
    float   x, y, z;
    float   u, v;
    uint8_t r, g, b, a;
    uint8_t sky, block, pad0, pad1;
};

struct UiVertex { // 20 bytes: batched 2D HUD rects, isometric blocks, and bitmap text
    float   x, y;
    float   u, v;
    uint8_t r, g, b, a;
};


struct WorldShader {
    GLuint prog             = 0;
    GLint  u_vp             = -1;
    GLint  u_chunk_origin   = -1;
    GLint  u_tex            = -1;
    GLint  u_sky_brightness = -1;
    GLint  u_fog_color      = -1;
    GLint  u_fog_start      = -1;
    GLint  u_fog_end        = -1;
    GLint  u_brightness     = -1;
    GLint  u_pass_mode      = -1;
};

struct SimpleShader {
    GLuint prog             = 0;
    GLint  u_mvp            = -1;
    GLint  u_tex            = -1;
    GLint  u_use_tex        = -1;
    GLint  u_fog_color      = -1;
    GLint  u_fog_start      = -1;
    GLint  u_fog_end        = -1;
    GLint  u_sky_brightness = -1;
    GLint  u_brightness     = -1;
};

struct DynBuffer {
    GLuint vao      = 0;
    GLuint vbo      = 0;
    size_t capacity = 0; // Allocated VBO size in bytes
};

struct GpuChunk {
    int32_t cx          = 0;
    int32_t cz          = 0;
    GLuint  solid_vao   = 0;
    GLuint  solid_vbo   = 0;
    GLsizei solid_count = 0;
    GLuint  trans_vao   = 0;
    GLuint  trans_vbo   = 0;
    GLsizei trans_count = 0;
    size_t  vram_bytes  = 0;
};

struct TexRecord {
    int32_t width      = 0;
    int32_t height     = 0;
    size_t  vram_bytes = 0;
};

struct UiBatchCmd {
    rn_tex   tex   = 0;
    uint32_t first = 0;
    uint32_t count = 0;
};

struct MeshBuilder {
    const rn_block_style*  styles = nullptr;
    const rn_chunk_view*   view   = nullptr;
    bool                   smooth = true;
    bool                   fancy  = true;
    std::vector<rn_vertex> solid;
    std::vector<rn_vertex> trans;
};


Mat4 mat4_identity() noexcept; // <- returns 4x4 identity matrix
Mat4 mat4_mul(const Mat4& a, const Mat4& b) noexcept; // <- multiplies column-major matrices (a * b)
Mat4 mat4_perspective(float fov_deg, float aspect, float z_near, float z_far) noexcept; // <- builds standard OpenGL perspective projection
Mat4 mat4_ortho(float left, float right, float bottom, float top, float z_near, float z_far) noexcept; // <- builds 2D orthographic projection for HUD/UI
Mat4 mat4_translate(float x, float y, float z) noexcept; // <- builds translation matrix
Mat4 mat4_rotate_x(float deg) noexcept; // <- builds X-axis rotation matrix
Mat4 mat4_rotate_y(float deg) noexcept; // <- builds Y-axis rotation matrix
Mat4 mat4_rotate_z(float deg) noexcept; // <- builds Z-axis rotation matrix
Mat4 mat4_scale(float sx, float sy, float sz) noexcept; // <- builds non-uniform scale matrix
Mat4 mat4_view_from_camera(const rn_camera& cam) noexcept; // <- builds world-to-view matrix centered around camera position
void frustum_extract(const Mat4& vp, Frustum& out) noexcept; // <- extracts 6 normalized Gribb-Hartmann frustum planes from VP
bool frustum_intersects_aabb(const Frustum& f, float min_x, float min_y, float min_z,
                             float max_x, float max_y, float max_z) noexcept; // <- conservative AABB-vs-frustum visibility test

bool   gl_load_api(rn_gl_proc_fn proc, GlApi& out); // <- resolves all required OpenGL 3.3 Core function pointers via injected loader
bool   shaders_init(rn_ctx& ctx); // <- compiles & links world, sky, box, and UI GLSL 330 core programs + dynamic VAOs
void   shaders_destroy(rn_ctx& ctx); // <- deletes all shader programs and dynamic VAO/VBO pairs
rn_tex tex_create(rn_ctx& ctx, const uint8_t* rgba, int32_t w, int32_t h, bool repeat); // <- uploads 8-bit RGBA texture with nearest filtering
bool   tex_patch(rn_ctx& ctx, rn_tex tex, int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* rgba); // <- updates animated sub-tile in-place
void   tex_free(rn_ctx& ctx, rn_tex tex); // <- deletes GPU texture and updates tracked VRAM
bool   capture_screenshot(rn_ctx& ctx, uint8_t* out_rgba, int32_t w, int32_t h); // <- reads current framebuffer top-down into RGBA buffer

uint8_t sample_block(const rn_chunk_view& view, int x, int y, int z) noexcept; // <- reads block ID across 3x3 chunk neighbors (air if OOB/unloaded)
uint8_t sample_meta(const rn_chunk_view& view, int x, int y, int z) noexcept; // <- reads 4-bit metadata across 3x3 chunk neighbors
uint8_t sample_sky_light(const rn_chunk_view& view, int x, int y, int z) noexcept; // <- reads 4-bit sky light across 3x3 chunk neighbors
uint8_t sample_block_light(const rn_chunk_view& view, int x, int y, int z) noexcept; // <- reads 4-bit block light across 3x3 chunk neighbors
void    mesh_emit_block(MeshBuilder& mb, int lx, int ly, int lz, uint8_t id, uint8_t meta); // <- emits culled cube/AO or non-cube Beta 1.7.3 block geometry
bool    build_chunk_mesh(const rn_block_style* styles, const rn_chunk_view* view, bool smooth, bool fancy, rn_mesh* out); // <- runs full 16x128x16 chunk meshing pass
void    free_chunk_mesh(rn_mesh* mesh) noexcept; // <- frees solid/trans vertex arrays allocated by build_chunk_mesh()

bool upload_chunk(rn_ctx& ctx, int32_t cx, int32_t cz, const rn_mesh* mesh); // <- uploads or replaces chunk VAO/VBO on GPU
void drop_chunk(rn_ctx& ctx, int32_t cx, int32_t cz); // <- deletes one chunk's GPU buffers
void clear_chunks(rn_ctx& ctx); // <- deletes all resident GPU chunks
void draw_world(rn_ctx& ctx, rn_tex terrain_tex); // <- frustum-culls and draws solid front-to-back, then translucent back-to-front

void frame_begin(rn_ctx& ctx, const rn_camera& cam, const rn_sky_env& env); // <- computes matrices, fog color, frustum, and clears framebuffer
void draw_sky(rn_ctx& ctx, rn_tex sun_tex, rn_tex moon_tex, rn_tex clouds_tex); // <- renders sky dome, sunrise glow, sun, moon, stars, and clouds
void draw_weather(rn_ctx& ctx, rn_tex rain_tex, rn_tex snow_tex, const rn_weather_view& w); // <- renders heightmap-clipped rain and snow curtains
void draw_selection(rn_ctx& ctx, const rn_aabb& box, rn_tex terrain_tex, int32_t crack_stage); // <- draws black wireframe AABB and optional mining cracks

void draw_boxes(rn_ctx& ctx, rn_tex tex, const rn_box* boxes, size_t count); // <- draws batched oriented cubes or camera-facing billboards
void draw_hand(rn_ctx& ctx, rn_tex terrain_tex, rn_tex items_tex, rn_tex skin_tex, const rn_hand_state& hand); // <- draws first-person arm, held tool, or held block

void    ui_begin(rn_ctx& ctx, float scale); // <- begins 2D orthographic HUD batch
void    ui_rect(rn_ctx& ctx, rn_tex tex, const rn_rect& r); // <- appends textured or solid quad to UI batch
void    ui_block(rn_ctx& ctx, rn_tex terrain_tex, uint8_t block_id, uint8_t meta, float x, float y, float size); // <- appends isometric 3D block icon to UI batch
void    ui_text(rn_ctx& ctx, float x, float y, const char* text, uint32_t rgba, bool shadow); // <- appends Beta 1.7.3 bitmap text with § color codes & shadow
void    ui_end(rn_ctx& ctx); // <- flushes all queued UI commands and restores 3D state
int32_t measure_text_width(const rn_ctx& ctx, const char* text) noexcept; // <- computes unscaled pixel width ignoring § color codes

}


struct rn_ctx {
    rn_internal::GlApi gl{};
    int32_t            width  = 0;
    int32_t            height = 0;

    rn_options                                         opt{};
    std::array<rn_block_style, RN_BLOCK_STYLE_COUNT>   styles{};
    rn_tex                                             font_tex = 0;
    std::array<uint8_t, 256>                           font_widths{};

    rn_internal::WorldShader  world_sh{};
    rn_internal::SimpleShader sky_sh{};
    rn_internal::SimpleShader box_sh{};
    rn_internal::SimpleShader ui_sh{};

    rn_internal::DynBuffer sky_buf{};
    rn_internal::DynBuffer line_buf{};
    rn_internal::DynBuffer box_buf{};
    rn_internal::DynBuffer ui_buf{};

    std::unordered_map<uint64_t, rn_internal::GpuChunk> chunks;
    std::unordered_map<rn_tex, rn_internal::TexRecord>  textures;

    bool                in_frame  = false;
    bool                in_ui     = false;
    rn_camera           cam{};
    rn_sky_env          env{};
    rn_internal::Mat4   view{};
    rn_internal::Mat4   proj{};
    rn_internal::Mat4   vp{};
    rn_internal::Frustum frustum{};
    rn_internal::Vec3   fog_color{};
    float               ui_scale  = 1.0f;

    std::vector<rn_internal::UiVertex>   ui_verts;
    std::vector<rn_internal::UiBatchCmd> ui_cmds;
    std::vector<rn_internal::SkyVertex>  scratch_sky;
    std::vector<rn_internal::BoxVertex>  scratch_boxes;

    rn_frame_stats cur_stats{};
    rn_frame_stats last_stats{};
    size_t         chunk_vram_bytes = 0;
    size_t         tex_vram_bytes   = 0;

    rn_ctx() = default;
    rn_ctx(const rn_ctx&)            = delete;
    rn_ctx& operator=(const rn_ctx&) = delete;
};

#endif