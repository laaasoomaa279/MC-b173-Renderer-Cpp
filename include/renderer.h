#ifndef RENDERER_H
#define RENDERER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
We made this header file to serve as a clean, zero-dependency rendering boundary for MC b173
Everything inside src/ is written in C++20 from scratch
Also... this file exposes a pure C11 ABI with zero links to Platform, Assets, Registry, WorldGen, Storage...
Renderer does not create windows, decode PNGs, run physics, or know game rules...
Renderer just takes an injected GL proc loader, raw RGBA pixels, flat block styles, and raw chunk arrays, and turns them into crisp b173 frames
The prefix rn_ stands for "Renderer," acting as a uniform namespace to prevent symbol collisions...
We hope you find this file useful, whether in the context of this repository or for the game in general... Thank you
*/

enum {
    RN_CHUNK_WIDTH       = 16,
    RN_CHUNK_HEIGHT      = 128,
    RN_CHUNK_DEPTH       = 16,
    RN_CHUNK_BLOCKS_SIZE = 32768, // 16 * 128 * 16 in XZY order: (x * 16 + z) * 128 + y
    RN_CHUNK_NIBBLE_SIZE = 16384, // 4-bit nibbles (even y -> low 4 bits, odd y -> high 4 bits)
    RN_CHUNK_AREA        = 256,   // 16 * 16 in ZX order: z * 16 + x
    RN_BLOCK_STYLE_COUNT = 256,   // Flat lookup table indexed by uint8_t block_id
    RN_TEX_NONE          = -1,    // Invisible face or no atlas tile
    RN_CRACK_BASE_TILE   = 240    // First destroy_stage tile index on terrain.png (240..249)
};

typedef struct rn_ctx rn_ctx; // <- opaque GPU renderer context; create with rn_create(), free with rn_destroy()
typedef uint32_t      rn_tex; // <- opaque GPU texture handle (0 means invalid / untextured solid color)

typedef void* (*rn_gl_proc_fn)(const char* name); // <- injected OpenGL 3.3 Core symbol loader (e.g. pf_gl_proc)

typedef enum rn_face {
    RN_FACE_NEG_Y = 0, // Bottom
    RN_FACE_POS_Y = 1, // Top
    RN_FACE_NEG_Z = 2, // North
    RN_FACE_POS_Z = 3, // South
    RN_FACE_NEG_X = 4, // West
    RN_FACE_POS_X = 5  // East
} rn_face;

typedef enum rn_shape {
    RN_SHAPE_NONE        = -1, // Invisible (Air, Moving Piston)
    RN_SHAPE_CUBE        = 0,  // Full or bounded cube (Stone, Slab, Snow Layer, Soul Sand)
    RN_SHAPE_CROSS       = 1,  // Crossed quads (Tall Grass, Flowers, Saplings, Cobweb)
    RN_SHAPE_TORCH       = 2,  // Vertical or wall-mounted Torch / Redstone Torch
    RN_SHAPE_FIRE        = 3,  // Animated Fire planes
    RN_SHAPE_FLUID       = 4,  // Sloped Water / Lava surface
    RN_SHAPE_WIRE        = 5,  // Flat Redstone Dust
    RN_SHAPE_CROPS       = 6,  // 4-plane Wheat crops
    RN_SHAPE_DOOR        = 7,  // Hinged Wood / Iron Door
    RN_SHAPE_LADDER      = 8,  // Wall-mounted Ladder
    RN_SHAPE_RAIL        = 9,  // Flat or sloped Rail
    RN_SHAPE_STAIRS      = 10, // Two-step Stairs
    RN_SHAPE_FENCE       = 11, // Center post + connected bars
    RN_SHAPE_LEVER       = 12, // Base + angled stick
    RN_SHAPE_CACTUS      = 13, // Inset-side Cactus
    RN_SHAPE_BED         = 14, // Low Bed half
    RN_SHAPE_REPEATER    = 15, // Redstone Repeater slab + torches
    RN_SHAPE_PISTON_BASE = 16, // Piston / Sticky Piston base
    RN_SHAPE_PISTON_HEAD = 17  // Extended Piston head + arm
} rn_shape;

typedef enum rn_block_flags {
    RN_BF_NONE         = 0,
    RN_BF_OPAQUE       = 1u << 0, // Full light-blocking cube (culls neighbor faces)
    RN_BF_CUTOUT       = 1u << 1, // Binary alpha-test pass (Leaves, Tall Grass, Torches)
    RN_BF_TRANSLUCENT  = 1u << 2, // Alpha-blended pass sorted back-to-front (Water, Ice, Portal)
    RN_BF_GRASS_TINT   = 1u << 3, // Multiply top/overlay by biome grass colormap
    RN_BF_FOLIAGE_TINT = 1u << 4, // Multiply faces by biome foliage colormap
    RN_BF_LIQUID       = 1u << 5, // Water or Lava fluid surface rules
    RN_BF_EMISSIVE     = 1u << 6, // Ignore ambient darkening (Lava, Fire, Glowstone)
    RN_BF_CULL_SELF    = 1u << 7, // Hide interior faces between identical block IDs (Glass, Ice, Water)
    RN_BF_SIDE_OVERLAY = 1u << 8  // Draw tinted overlay_tile on side faces (Fancy Grass side)
} rn_block_flags;

typedef enum rn_submersion {
    RN_SUBMERGE_NONE  = 0,
    RN_SUBMERGE_WATER = 1, // Dense blue underwater fog
    RN_SUBMERGE_LAVA  = 2  // Thick orange-red lava fog
} rn_submersion;

typedef enum rn_hand_kind {
    RN_HAND_EMPTY = 0, // Bare arm using skin_tex
    RN_HAND_BLOCK = 1, // 3D block using terrain_tex + block_id/meta
    RN_HAND_ITEM  = 2  // Extruded item sprite using items_tex + item_tile
} rn_hand_kind;

typedef int16_t (*rn_tile_fn)(uint8_t block_id, uint8_t meta, rn_face face); // <- optional meta-aware tile resolver; NULL falls back to styles[id].tiles[face]

typedef struct rn_config {
    rn_gl_proc_fn gl_proc; // Required GL 3.3 Core symbol loader
    int32_t       width;   // Initial framebuffer width in pixels
    int32_t       height;  // Initial framebuffer height in pixels
} rn_config;

typedef struct rn_options {
    bool  smooth_lighting; // Enable 4-corner Ambient Occlusion & smooth light interpolation
    bool  fancy_graphics;  // Transparent leaves, 3D clouds, and tinted grass side overlay
    float fov_deg;         // Vertical field of view in degrees
    float fog_start;       // Linear fog start distance in blocks
    float fog_end;         // Linear fog end distance in blocks
    float brightness;      // Gamma/brightness bias [0.0f .. 1.0f]
} rn_options;

typedef struct rn_block_style {
    rn_shape shape;
    uint32_t flags;        // Bitmask of rn_block_flags
    int16_t  tiles[6];     // terrain.png tile index (0..255) per rn_face, or RN_TEX_NONE
    int16_t  overlay_tile; // Optional side overlay tile (e.g. grass side = 38), or RN_TEX_NONE
    float    min_x;
    float    min_y;
    float    min_z;
    float    max_x;
    float    max_y;
    float    max_z;
} rn_block_style;

typedef struct rn_vertex {
    float    x;
    float    y;
    float    z;
    uint16_t u;     // Normalized atlas U [0..65535]
    uint16_t v;     // Normalized atlas V [0..65535]
    uint8_t  r;     // Vertex tint R
    uint8_t  g;     // Vertex tint G
    uint8_t  b;     // Vertex tint B
    uint8_t  ao;    // Directional shade * Ambient Occlusion [0..255]
    uint8_t  sky;   // Sky light [0..15]
    uint8_t  block; // Block light [0..15]
    uint8_t  flags; // Bit 0: alpha cutout, Bit 1: emissive
    uint8_t  pad;
} rn_vertex;        // 24 bytes packed

typedef struct rn_mesh {
    rn_vertex* solid_verts; // Owned opaque + cutout triangle list; free with rn_free_mesh()
    size_t     solid_count;
    rn_vertex* trans_verts; // Owned translucent triangle list; free with rn_free_mesh()
    size_t     trans_count;
} rn_mesh;

typedef struct rn_chunk_slice {
    const uint8_t*  blocks;       // 32768 bytes XZY (NULL means unloaded neighbor)
    const uint8_t*  metadata;     // 16384 bytes nibbles (may be NULL -> 0)
    const uint8_t*  sky_light;    // 16384 bytes nibbles (may be NULL -> 15)
    const uint8_t*  block_light;  // 16384 bytes nibbles (may be NULL -> 0)
    const uint32_t* grass_tint;   // 256 ZX packed 0xRRGGBB (may be NULL -> default green)
    const uint32_t* foliage_tint; // 256 ZX packed 0xRRGGBB (may be NULL -> default green)
} rn_chunk_slice;

typedef struct rn_chunk_view {
    int32_t        chunk_x;
    int32_t        chunk_z;
    rn_chunk_slice neighbors[9]; // 3x3 row-major: (dz + 1) * 3 + (dx + 1), center chunk is index 4
    rn_tile_fn     resolve_tile; // Optional callback for wool/logs/facing tiles (may be NULL)
} rn_chunk_view;

typedef struct rn_camera {
    double x;
    double y;
    double z;
    float  yaw_deg;    // Horizontal look angle in degrees
    float  pitch_deg;  // Vertical look angle in degrees [-90 .. +90]
    float  roll_deg;   // Hurt tilt / camera roll in degrees
    float  near_plane; // Typically 0.05f
    float  far_plane;  // Typically render_distance + margin
} rn_camera;

typedef struct rn_sky_env {
    float         time_of_day;      // Celestial angle [0.0f .. 1.0f] (0.0 = noon, 0.5 = midnight)
    float         sky_brightness;   // Global sunlight multiplier [0.0f .. 1.0f]
    float         rain_strength;    // [0.0f .. 1.0f]
    float         thunder_strength; // [0.0f .. 1.0f]
    float         cloud_time;       // Scrolling cloud offset in blocks
    int32_t       dimension;        // 0 = Overworld, -1 = Nether
    rn_submersion submersion;       // Camera immersion state for underwater/lava fog
} rn_sky_env;

typedef struct rn_weather_view {
    int32_t        origin_x;  // World X of column (0, 0) in the local weather grid
    int32_t        origin_z;  // World Z of column (0, 0) in the local weather grid
    int32_t        size_x;    // Grid width in blocks (e.g. 21 around camera)
    int32_t        size_z;    // Grid depth in blocks (e.g. 21 around camera)
    const uint8_t* heightmap; // size_x * size_z rain-blocking Y heights (ZX order)
    const uint8_t* is_snow;   // size_x * size_z flags (0 = rain, 1 = snow, 2 = dry; may be NULL -> rain)
    float          anim_time; // Continuous seconds for falling scroll animation
} rn_weather_view;

typedef struct rn_aabb {
    float min_x;
    float min_y;
    float min_z;
    float max_x;
    float max_y;
    float max_z;
} rn_aabb;

typedef struct rn_box {
    float    x;
    float    y;
    float    z;
    float    size_x;
    float    size_y;
    float    size_z;
    float    rot_x;       // Euler pitch in degrees
    float    rot_y;       // Euler yaw in degrees
    float    rot_z;       // Euler roll in degrees
    float    u0;          // Normalized UV top-left U
    float    v0;          // Normalized UV top-left V
    float    u1;          // Normalized UV bottom-right U
    float    v1;          // Normalized UV bottom-right V
    uint32_t rgba;        // Packed 0xRRGGBBAA tint (e.g. 0xFFFFFFFF = white)
    uint8_t  sky_light;   // [0..15]
    uint8_t  block_light; // [0..15]
    bool     billboard;   // If true, faces camera as a flat quad (particles / sprites)
} rn_box;

typedef struct rn_hand_state {
    rn_hand_kind kind;
    uint8_t      block_id;       // Used when kind == RN_HAND_BLOCK
    uint8_t      meta;           // Used when kind == RN_HAND_BLOCK
    int16_t      item_tile;      // items.png tile index when kind == RN_HAND_ITEM
    float        swing_progress; // [0.0f .. 1.0f] punch/mine swing arc
    float        equip_progress; // [0.0f .. 1.0f] raise/lower transition
    float        bob_x;          // Walk bobbing horizontal offset
    float        bob_y;          // Walk bobbing vertical offset
    uint8_t      sky_light;      // [0..15] at player eye position
    uint8_t      block_light;    // [0..15] at player eye position
} rn_hand_state;

typedef struct rn_rect {
    float    x;    // Top-left X in scaled GUI coordinates
    float    y;    // Top-left Y in scaled GUI coordinates
    float    w;    // Width in scaled GUI coordinates
    float    h;    // Height in scaled GUI coordinates
    float    u0;   // Normalized texture U0 (ignored if tex == 0)
    float    v0;   // Normalized texture V0 (ignored if tex == 0)
    float    u1;   // Normalized texture U1 (ignored if tex == 0)
    float    v1;   // Normalized texture V1 (ignored if tex == 0)
    uint32_t rgba; // Packed 0xRRGGBBAA color/tint
} rn_rect;

typedef struct rn_frame_stats {
    uint32_t chunks_loaded; // Total chunk slots currently resident on GPU
    uint32_t chunks_drawn;  // Chunks submitted after frustum culling this frame
    uint32_t chunks_culled; // Chunks skipped by frustum culling this frame
    uint32_t triangles;     // Total triangles rendered this frame
    uint32_t draw_calls;    // Total GL draw calls issued this frame
    size_t   vram_bytes;    // Estimated GPU vertex + texture memory in bytes
} rn_frame_stats;

const char* rn_last_error(void); // <- borrowed thread-local string, valid until next error on this thread, do NOT free
rn_ctx*     rn_create(const rn_config* cfg); // <- loads GL 3.3 Core functions via cfg->gl_proc, compiles shaders & buffers; free with rn_destroy()
void        rn_destroy(rn_ctx* rn); // <- releases all GPU resources (shaders, VAOs, VBOs, textures) and frees context (safe on NULL)
void        rn_resize(rn_ctx* rn, int32_t w, int32_t h); // <- updates viewport dimensions; safely skips rendering when minimized (w <= 0 || h <= 0)
void        rn_set_options(rn_ctx* rn, const rn_options* opt); // <- updates smooth lighting, fancy graphics, FOV, fog distances, and brightness live

void   rn_set_blocks(rn_ctx* rn, const rn_block_style* styles, size_t count); // <- copies flat block style table (up to 256 entries) for UI blocks & held blocks
void   rn_set_font(rn_ctx* rn, rn_tex font_tex, const uint8_t widths[256]); // <- binds bitmap font texture and per-glyph pixel widths for rn_ui_text() and rn_text_width()
rn_tex rn_tex_create(rn_ctx* rn, const uint8_t* rgba, int32_t w, int32_t h, bool repeat); // <- uploads 8-bit RGBA texture with nearest filtering; returns 0 on failure
bool   rn_tex_patch(rn_ctx* rn, rn_tex tex, int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* rgba); // <- updates a sub-rectangle in-place (16x16 animated water/lava/fire/portal/compass/clock tiles)
void   rn_tex_free(rn_ctx* rn, rn_tex tex); // <- deletes GPU texture handle (safe on 0 or NULL)
bool   rn_screenshot(rn_ctx* rn, uint8_t* out_rgba, int32_t w, int32_t h); // <- reads current framebuffer top-down into caller-owned w*h*4 RGBA buffer (for F2 & visual tests)

bool rn_build_chunk(const rn_block_style* styles, const rn_chunk_view* view, bool smooth, bool fancy, rn_mesh* out); // <- pure lock-free CPU mesher (no GL context needed); builds solid & translucent meshes from 3x3 raw chunks; free with rn_free_mesh()
void rn_free_mesh(rn_mesh* mesh); // <- frees CPU vertex arrays allocated by rn_build_chunk() and zeroes struct (safe on NULL)
bool rn_upload_chunk(rn_ctx* rn, int32_t cx, int32_t cz, const rn_mesh* mesh); // <- uploads or replaces chunk VAO/VBO on GPU (empty mesh drops existing slot)
void rn_drop_chunk(rn_ctx* rn, int32_t cx, int32_t cz); // <- deletes GPU buffers for chunk (cx, cz) when leaving render distance
void rn_clear_chunks(rn_ctx* rn); // <- drops all resident GPU chunks at once (e.g. dimension change or world unload)

void rn_frame_begin(rn_ctx* rn, const rn_camera* cam, const rn_sky_env* env); // <- computes view/proj matrices & frustum planes, resets frame stats, and clears color/depth buffers
void rn_draw_sky(rn_ctx* rn, rn_tex sun_tex, rn_tex moon_tex, rn_tex clouds_tex); // <- renders sky dome, sunrise/sunset glow, sun, moon, stars, and clouds (any tex may be 0 to skip)
void rn_draw_world(rn_ctx* rn, rn_tex terrain_tex); // <- renders frustum-culled chunks: solid/cutout front-to-back, then translucent back-to-front
void rn_draw_weather(rn_ctx* rn, rn_tex rain_tex, rn_tex snow_tex, const rn_weather_view* w); // <- renders falling rain/snow curtains around camera clipped against local heightmap
void rn_draw_selection(rn_ctx* rn, const rn_aabb* box, rn_tex terrain_tex, int32_t crack_stage); // <- renders black wireframe AABB and optional mining crack overlay (crack_stage 0..9, <0 disables cracks)
void rn_draw_boxes(rn_ctx* rn, rn_tex tex, const rn_box* boxes, size_t count); // <- draws batched oriented textured cubes or billboards (mobs, F5 player, dropped items, TNT, particles)
void rn_draw_hand(rn_ctx* rn, rn_tex terrain_tex, rn_tex items_tex, rn_tex skin_tex, const rn_hand_state* hand); // <- renders first-person arm, held tool, or held 3D block with walk bobbing & swing arc

void rn_ui_begin(rn_ctx* rn, float scale); // <- enters 2D orthographic pass (disables depth test, enables alpha blending) with GUI scale factor
void rn_ui_rect(rn_ctx* rn, rn_tex tex, const rn_rect* r); // <- queues a textured or solid-color (tex == 0) 2D quad into the UI batch
void rn_ui_block(rn_ctx* rn, rn_tex terrain_tex, uint8_t block_id, uint8_t meta, float x, float y, float size); // <- renders an isometric 3D block icon at (x, y) for hotbar and inventory slots
void rn_ui_text(rn_ctx* rn, float x, float y, const char* text, uint32_t rgba, bool shadow); // <- queues classic Beta 1.7.3 bitmap text with optional 1px drop shadow and §0..§f color codes
void rn_ui_end(rn_ctx* rn); // <- flushes all queued 2D UI geometry and restores 3D render state

int32_t rn_text_width(const rn_ctx* rn, const char* text); // <- measures pixel width of text at scale 1.0 ignoring § color codes (for button centering & F3 layout)
void    rn_frame_end(rn_ctx* rn); // <- finalizes frame telemetry counters (caller still invokes pf_window_swap_buffers)
void    rn_stats(const rn_ctx* rn, rn_frame_stats* out); // <- copies last frame's draw/cull/triangle/VRAM stats into caller-owned out struct

#ifdef __cplusplus
}
#endif

#endif