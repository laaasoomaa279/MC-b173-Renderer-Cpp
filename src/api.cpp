#include "internal.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace rn_internal {

namespace {
thread_local char g_err[512] = {};
} // namespace

void set_error(const char* fmt, ...) {
    if (!fmt) { g_err[0] = '\0'; return; }
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(g_err, sizeof(g_err), fmt, args);
    va_end(args);
    g_err[sizeof(g_err) - 1] = '\0';
}

void clear_error() { g_err[0] = '\0'; }
const char* get_error() { return g_err; }

} // namespace rn_internal

#define RN_TRY try {
#define RN_CATCH_VOID } catch (...) { rn_internal::set_error("Internal C++ exception"); }
#define RN_CATCH_RET(val) } catch (...) { rn_internal::set_error("Internal C++ exception"); return (val); }

extern "C" {

const char* rn_last_error(void) {
    return rn_internal::get_error();
}

rn_ctx* rn_create(const rn_config* cfg) {
    RN_TRY
        rn_internal::clear_error();
        if (!cfg || !cfg->gl_proc) {
            rn_internal::set_error("Invalid rn_config or null gl_proc");
            return nullptr;
        }
        auto* rn = new rn_ctx();
        rn->opt = rn_options{true, true, 70.0f, 48.0f, 128.0f, 0.0f};
        rn->font_widths.fill(6);
        rn->width = cfg->width > 0 ? cfg->width : 0;
        rn->height = cfg->height > 0 ? cfg->height : 0;

        if (!rn_internal::gl_load_api(cfg->gl_proc, rn->gl) ||
            !rn_internal::shaders_init(*rn)) {
            delete rn;
            return nullptr;
        }
        rn->gl.Enable(rn_internal::glc::kDepthTest);
        rn->gl.DepthFunc(rn_internal::glc::kLequal);
        rn->gl.Enable(rn_internal::glc::kCullFace);
        rn->gl.CullFace(rn_internal::glc::kBack);
        rn->gl.FrontFace(rn_internal::glc::kCcw);
        if (rn->width > 0 && rn->height > 0) rn->gl.Viewport(0, 0, rn->width, rn->height);
        return rn;
    RN_CATCH_RET(nullptr)
}

void rn_destroy(rn_ctx* rn) {
    RN_TRY
        if (!rn) return;
        rn_internal::clear_chunks(*rn);
        if (rn->gl.DeleteTextures) {
            for (const auto& kv : rn->textures) {
                rn_internal::GLuint id = kv.first;
                if (id != 0) rn->gl.DeleteTextures(1, &id);
            }
        }
        rn->textures.clear();
        rn->tex_vram_bytes = 0;
        rn_internal::shaders_destroy(*rn);
        delete rn;
    RN_CATCH_VOID
}

void rn_resize(rn_ctx* rn, int32_t w, int32_t h) {
    RN_TRY
        if (!rn) return;
        rn->width = w > 0 ? w : 0;
        rn->height = h > 0 ? h : 0;
        if (rn->width > 0 && rn->height > 0) rn->gl.Viewport(0, 0, rn->width, rn->height);
    RN_CATCH_VOID
}

void rn_set_options(rn_ctx* rn, const rn_options* opt) {
    RN_TRY
        if (!rn || !opt) return;
        rn->opt = *opt;
    RN_CATCH_VOID
}

void rn_set_blocks(rn_ctx* rn, const rn_block_style* styles, size_t count) {
    RN_TRY
        if (!rn || !styles || count == 0) return;
        const size_t n = std::min(count, static_cast<size_t>(RN_BLOCK_STYLE_COUNT));
        std::copy_n(styles, n, rn->styles.data());
    RN_CATCH_VOID
}

void rn_set_font(rn_ctx* rn, rn_tex font_tex, const uint8_t widths[256]) {
    RN_TRY
        if (!rn) return;
        rn->font_tex = font_tex;
        if (widths) std::copy_n(widths, 256, rn->font_widths.data());
        else rn->font_widths.fill(6);
    RN_CATCH_VOID
}

rn_tex rn_tex_create(rn_ctx* rn, const uint8_t* rgba, int32_t w, int32_t h, bool repeat) {
    RN_TRY
        if (!rn) { rn_internal::set_error("Null rn_ctx"); return 0; }
        return rn_internal::tex_create(*rn, rgba, w, h, repeat);
    RN_CATCH_RET(0)
}

bool rn_tex_patch(rn_ctx* rn, rn_tex tex, int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* rgba) {
    RN_TRY
        if (!rn) { rn_internal::set_error("Null rn_ctx"); return false; }
        return rn_internal::tex_patch(*rn, tex, x, y, w, h, rgba);
    RN_CATCH_RET(false)
}

void rn_tex_free(rn_ctx* rn, rn_tex tex) {
    RN_TRY
        if (!rn) return;
        rn_internal::tex_free(*rn, tex);
    RN_CATCH_VOID
}

bool rn_screenshot(rn_ctx* rn, uint8_t* out_rgba, int32_t w, int32_t h) {
    RN_TRY
        if (!rn) { rn_internal::set_error("Null rn_ctx"); return false; }
        return rn_internal::capture_screenshot(*rn, out_rgba, w, h);
    RN_CATCH_RET(false)
}

bool rn_build_chunk(const rn_block_style* styles, const rn_chunk_view* view, bool smooth, bool fancy, rn_mesh* out) {
    RN_TRY
        if (!styles || !view || !out) {
            rn_internal::set_error("Invalid rn_build_chunk arguments");
            return false;
        }
        return rn_internal::build_chunk_mesh(styles, view, smooth, fancy, out);
    RN_CATCH_RET(false)
}

void rn_free_mesh(rn_mesh* mesh) {
    RN_TRY
        if (!mesh) return;
        rn_internal::free_chunk_mesh(mesh);
    RN_CATCH_VOID
}

bool rn_upload_chunk(rn_ctx* rn, int32_t cx, int32_t cz, const rn_mesh* mesh) {
    RN_TRY
        if (!rn || !mesh) {
            rn_internal::set_error("Invalid rn_upload_chunk arguments");
            return false;
        }
        return rn_internal::upload_chunk(*rn, cx, cz, mesh);
    RN_CATCH_RET(false)
}

void rn_drop_chunk(rn_ctx* rn, int32_t cx, int32_t cz) {
    RN_TRY
        if (!rn) return;
        rn_internal::drop_chunk(*rn, cx, cz);
    RN_CATCH_VOID
}

void rn_clear_chunks(rn_ctx* rn) {
    RN_TRY
        if (!rn) return;
        rn_internal::clear_chunks(*rn);
    RN_CATCH_VOID
}

void rn_frame_begin(rn_ctx* rn, const rn_camera* cam, const rn_sky_env* env) {
    RN_TRY
        if (!rn || !cam || !env) return;
        rn_internal::frame_begin(*rn, *cam, *env);
    RN_CATCH_VOID
}

void rn_draw_sky(rn_ctx* rn, rn_tex sun_tex, rn_tex moon_tex, rn_tex clouds_tex) {
    RN_TRY
        if (!rn) return;
        rn_internal::draw_sky(*rn, sun_tex, moon_tex, clouds_tex);
    RN_CATCH_VOID
}

void rn_draw_world(rn_ctx* rn, rn_tex terrain_tex) {
    RN_TRY
        if (!rn) return;
        rn_internal::draw_world(*rn, terrain_tex);
    RN_CATCH_VOID
}

void rn_draw_weather(rn_ctx* rn, rn_tex rain_tex, rn_tex snow_tex, const rn_weather_view* w) {
    RN_TRY
        if (!rn || !w) return;
        rn_internal::draw_weather(*rn, rain_tex, snow_tex, *w);
    RN_CATCH_VOID
}

void rn_draw_selection(rn_ctx* rn, const rn_aabb* box, rn_tex terrain_tex, int32_t crack_stage) {
    RN_TRY
        if (!rn || !box) return;
        rn_internal::draw_selection(*rn, *box, terrain_tex, crack_stage);
    RN_CATCH_VOID
}

void rn_draw_boxes(rn_ctx* rn, rn_tex tex, const rn_box* boxes, size_t count) {
    RN_TRY
        if (!rn || !boxes || count == 0) return;
        rn_internal::draw_boxes(*rn, tex, boxes, count);
    RN_CATCH_VOID
}

void rn_draw_hand(rn_ctx* rn, rn_tex terrain_tex, rn_tex items_tex, rn_tex skin_tex, const rn_hand_state* hand) {
    RN_TRY
        if (!rn || !hand) return;
        rn_internal::draw_hand(*rn, terrain_tex, items_tex, skin_tex, *hand);
    RN_CATCH_VOID
}

void rn_ui_begin(rn_ctx* rn, float scale) {
    RN_TRY
        if (!rn) return;
        rn_internal::ui_begin(*rn, scale);
    RN_CATCH_VOID
}

void rn_ui_rect(rn_ctx* rn, rn_tex tex, const rn_rect* r) {
    RN_TRY
        if (!rn || !r) return;
        rn_internal::ui_rect(*rn, tex, *r);
    RN_CATCH_VOID
}

void rn_ui_block(rn_ctx* rn, rn_tex terrain_tex, uint8_t block_id, uint8_t meta, float x, float y, float size) {
    RN_TRY
        if (!rn) return;
        rn_internal::ui_block(*rn, terrain_tex, block_id, meta, x, y, size);
    RN_CATCH_VOID
}

void rn_ui_text(rn_ctx* rn, float x, float y, const char* text, uint32_t rgba, bool shadow) {
    RN_TRY
        if (!rn || !text) return;
        rn_internal::ui_text(*rn, x, y, text, rgba, shadow);
    RN_CATCH_VOID
}

void rn_ui_end(rn_ctx* rn) {
    RN_TRY
        if (!rn) return;
        rn_internal::ui_end(*rn);
    RN_CATCH_VOID
}

int32_t rn_text_width(const rn_ctx* rn, const char* text) {
    RN_TRY
        if (!rn || !text) return 0;
        return rn_internal::measure_text_width(*rn, text);
    RN_CATCH_RET(0)
}

void rn_frame_end(rn_ctx* rn) {
    RN_TRY
        if (!rn) return;
        rn->cur_stats.chunks_loaded = static_cast<uint32_t>(rn->chunks.size());
        rn->cur_stats.vram_bytes = rn->chunk_vram_bytes + rn->tex_vram_bytes;
        rn->last_stats = rn->cur_stats;
        rn->in_frame = false;
    RN_CATCH_VOID
}

void rn_stats(const rn_ctx* rn, rn_frame_stats* out) {
    RN_TRY
        if (!rn || !out) return;
        *out = rn->last_stats;
    RN_CATCH_VOID
}

} // extern "C"

#undef RN_TRY
#undef RN_CATCH_VOID
#undef RN_CATCH_RET
