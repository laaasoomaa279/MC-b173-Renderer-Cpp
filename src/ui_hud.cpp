#include "internal.hpp"

#include <algorithm>
#include <cstdint>

namespace rn_internal {

namespace {

inline uint8_t scale_u8(uint8_t c, float f) noexcept {
    const float v = static_cast<float>(c) * f;
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 255.0f) + 0.5f);
}

void push_ui_quad(rn_ctx& ctx, rn_tex tex,
                  float x0, float y0, float u0, float v0,
                  float x1, float y1, float u1, float v1,
                  float x2, float y2, float u2, float v2,
                  float x3, float y3, float u3, float v3,
                  uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const uint32_t first = static_cast<uint32_t>(ctx.ui_verts.size());
    ctx.ui_verts.push_back(UiVertex{x0, y0, u0, v0, r, g, b, a});
    ctx.ui_verts.push_back(UiVertex{x1, y1, u1, v1, r, g, b, a});
    ctx.ui_verts.push_back(UiVertex{x2, y2, u2, v2, r, g, b, a});
    ctx.ui_verts.push_back(UiVertex{x0, y0, u0, v0, r, g, b, a});
    ctx.ui_verts.push_back(UiVertex{x2, y2, u2, v2, r, g, b, a});
    ctx.ui_verts.push_back(UiVertex{x3, y3, u3, v3, r, g, b, a});

    if (!ctx.ui_cmds.empty() && ctx.ui_cmds.back().tex == tex) {
        ctx.ui_cmds.back().count += 6;
    } else {
        ctx.ui_cmds.push_back(UiBatchCmd{tex, first, 6});
    }
}

void push_ui_rect_quad(rn_ctx& ctx, rn_tex tex,
                       float x, float y, float w, float h,
                       float u0, float v0, float u1, float v1,
                       uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    push_ui_quad(ctx, tex,
                 x,     y,     u0, v0,
                 x,     y + h, u0, v1,
                 x + w, y + h, u1, v1,
                 x + w, y,     u1, v0,
                 r, g, b, a);
}

bool parse_color_code(const char*& p, uint32_t base_rgba, uint8_t& out_r, uint8_t& out_g, uint8_t& out_b) noexcept {
    const unsigned char c0 = static_cast<unsigned char>(p[0]);
    int skip = 0;
    if (c0 == 0xC2u && static_cast<unsigned char>(p[1]) == 0xA7u) {
        skip = 2;
    } else if (c0 == 0xA7u) {
        skip = 1;
    } else {
        return false;
    }

    const unsigned char code = static_cast<unsigned char>(p[skip]);
    if (code == 0u) {
        return false;
    }

    static constexpr uint32_t kMcPalette[16] = {
        0x000000u, 0x0000AAu, 0x00AA00u, 0x00AAAAu,
        0xAA0000u, 0xAA00AAu, 0xFFAA00u, 0xAAAAAAu,
        0x555555u, 0x5555FFu, 0x55FF55u, 0x55FFFFu,
        0xFF5555u, 0xFF55FFu, 0xFFFF55u, 0xFFFFFFu
    };

    int idx = -1;
    if (code >= '0' && code <= '9') {
        idx = code - '0';
    } else if (code >= 'a' && code <= 'f') {
        idx = 10 + (code - 'a');
    } else if (code >= 'A' && code <= 'F') {
        idx = 10 + (code - 'A');
    } else if (code == 'r' || code == 'R') {
        uint8_t unused_a = 255;
        unpack_rgba(base_rgba, out_r, out_g, out_b, unused_a);
        p += skip + 1;
        return true;
    }

    if (idx >= 0) {
        const uint32_t rgb = kMcPalette[idx];
        out_r = static_cast<uint8_t>((rgb >> 16) & 0xFFu);
        out_g = static_cast<uint8_t>((rgb >> 8)  & 0xFFu);
        out_b = static_cast<uint8_t>(rgb & 0xFFu);
        p += skip + 1;
        return true;
    }

    p += skip + 1;
    return true;
}

} // namespace

void ui_begin(rn_ctx& ctx, float scale) {
    if (ctx.width <= 0 || ctx.height <= 0) {
        ctx.in_ui = false;
        return;
    }
    ctx.ui_scale = (scale > 0.0f) ? scale : 1.0f;
    ctx.in_ui = true;
    ctx.ui_verts.clear();
    ctx.ui_cmds.clear();

    ctx.gl.Disable(glc::kDepthTest);
    ctx.gl.Disable(glc::kCullFace);
    ctx.gl.Enable(glc::kBlend);
    ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
}

void ui_rect(rn_ctx& ctx, rn_tex tex, const rn_rect& r) {
    if (!ctx.in_ui) {
        return;
    }
    uint8_t cr = 255, cg = 255, cb = 255, ca = 255;
    unpack_rgba(r.rgba, cr, cg, cb, ca);
    push_ui_rect_quad(ctx, tex, r.x, r.y, r.w, r.h, r.u0, r.v0, r.u1, r.v1, cr, cg, cb, ca);
}

void ui_block(rn_ctx& ctx, rn_tex terrain_tex, uint8_t block_id, uint8_t meta,
              float x, float y, float size) {
    (void)meta;
    if (!ctx.in_ui || terrain_tex == 0 || size <= 0.0f) {
        return;
    }

    const rn_block_style& st = ctx.styles[block_id];
    const float cx = x + size * 0.5f;
    const float cy = y + size * 0.5f;
    const float hw = size * 0.42f;
    const float hh = size * 0.24f;
    const float vh = size * 0.48f;

    auto emit_iso_face = [&](int face, float shade, bool tinted,
                             float p0x, float p0y, float p1x, float p1y,
                             float p2x, float p2y, float p3x, float p3y,
                             int16_t override_tile) {
        int16_t tile = override_tile;
        if (tile == RN_TEX_NONE) {
            tile = st.tiles[face];
            if (tile == RN_TEX_NONE) {
                tile = st.tiles[RN_FACE_POS_Y];
            }
        }
        if (tile < 0) {
            return;
        }
        float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
        tile_uv_bounds(tile, u0, v0, u1, v1);
        const uint8_t base_r = tinted ? 121u : 255u;
        const uint8_t base_g = tinted ? 192u : 255u;
        const uint8_t base_b = tinted ? 90u  : 255u;
        push_ui_quad(ctx, terrain_tex,
                     p0x, p0y, u0, v0,
                     p1x, p1y, u0, v1,
                     p2x, p2y, u1, v1,
                     p3x, p3y, u1, v0,
                     scale_u8(base_r, shade),
                     scale_u8(base_g, shade),
                     scale_u8(base_b, shade),
                     255u);
    };

    const bool foliage_tint = (st.flags & RN_BF_FOLIAGE_TINT) != 0;
    const bool grass_top_tint = (st.flags & RN_BF_GRASS_TINT) != 0 || foliage_tint;

    // Top face (POS_Y, shade 1.0)
    emit_iso_face(RN_FACE_POS_Y, 1.0f, grass_top_tint,
                  cx,      cy - vh,
                  cx - hw, cy - hh,
                  cx,      cy,
                  cx + hw, cy - hh,
                  RN_TEX_NONE);

    // Front-left face (POS_Z, shade 0.8)
    emit_iso_face(RN_FACE_POS_Z, 0.8f, foliage_tint,
                  cx - hw, cy - hh,
                  cx - hw, cy + hh,
                  cx,      cy + vh,
                  cx,      cy,
                  RN_TEX_NONE);

    // Front-right face (POS_X, shade 0.6)
    emit_iso_face(RN_FACE_POS_X, 0.6f, foliage_tint,
                  cx,      cy,
                  cx,      cy + vh,
                  cx + hw, cy + hh,
                  cx + hw, cy - hh,
                  RN_TEX_NONE);

    // Optional tinted grass side overlay
    if ((st.flags & RN_BF_SIDE_OVERLAY) != 0 && st.overlay_tile >= 0) {
        emit_iso_face(RN_FACE_POS_Z, 0.8f, true,
                      cx - hw, cy - hh,
                      cx - hw, cy + hh,
                      cx,      cy + vh,
                      cx,      cy,
                      st.overlay_tile);
        emit_iso_face(RN_FACE_POS_X, 0.6f, true,
                      cx,      cy,
                      cx,      cy + vh,
                      cx + hw, cy + hh,
                      cx + hw, cy - hh,
                      st.overlay_tile);
    }
}

void ui_text(rn_ctx& ctx, float x, float y, const char* text, uint32_t rgba, bool shadow) {
    if (!ctx.in_ui || !text || ctx.font_tex == 0) {
        return;
    }

    uint8_t cr = 255, cg = 255, cb = 255, ca = 255;
    unpack_rgba(rgba, cr, cg, cb, ca);

    float cx = x;
    float cy = y;
    const char* p = text;

    while (*p != '\0') {
        if (parse_color_code(p, rgba, cr, cg, cb)) {
            continue;
        }
        const uint8_t ch = static_cast<uint8_t>(*p++);
        if (ch == '\n') {
            cx = x;
            cy += 10.0f;
            continue;
        }
        if (ch == '\r') {
            continue;
        }

        const float gw = static_cast<float>(ctx.font_widths[ch] ? ctx.font_widths[ch] : 6u);
        const float u0 = static_cast<float>(ch & 15u) / 16.0f;
        const float v0 = static_cast<float>(ch >> 4) / 16.0f;
        const float u1 = u0 + gw / 128.0f;
        const float v1 = v0 + 1.0f / 16.0f;

        if (ch != ' ') {
            if (shadow) {
                push_ui_rect_quad(ctx, ctx.font_tex,
                                  cx + 1.0f, cy + 1.0f, gw, 8.0f,
                                  u0, v0, u1, v1,
                                  static_cast<uint8_t>(cr / 4u),
                                  static_cast<uint8_t>(cg / 4u),
                                  static_cast<uint8_t>(cb / 4u),
                                  ca);
            }
            push_ui_rect_quad(ctx, ctx.font_tex,
                              cx, cy, gw, 8.0f,
                              u0, v0, u1, v1,
                              cr, cg, cb, ca);
        }
        cx += gw;
    }
}

void ui_end(rn_ctx& ctx) {
    if (!ctx.in_ui) {
        return;
    }

    if (!ctx.ui_verts.empty() && !ctx.ui_cmds.empty() && ctx.width > 0 && ctx.height > 0) {
        const float logical_w = static_cast<float>(ctx.width) / ctx.ui_scale;
        const float logical_h = static_cast<float>(ctx.height) / ctx.ui_scale;
        const Mat4 ortho = mat4_ortho(0.0f, logical_w, logical_h, 0.0f, -1.0f, 1.0f);

        const size_t bytes = ctx.ui_verts.size() * sizeof(UiVertex);
        ctx.gl.BindVertexArray(ctx.ui_buf.vao);
        ctx.gl.BindBuffer(glc::kArrayBuffer, ctx.ui_buf.vbo);
        ctx.gl.BufferData(glc::kArrayBuffer, static_cast<GLsizeiptr>(bytes),
                          ctx.ui_verts.data(), glc::kStreamDraw);
        if (bytes > ctx.ui_buf.capacity) {
            ctx.ui_buf.capacity = bytes;
        }

        ctx.gl.UseProgram(ctx.ui_sh.prog);
        ctx.gl.UniformMatrix4fv(ctx.ui_sh.u_mvp, 1, glc::kFalse, ortho.m);
        ctx.gl.Uniform1i(ctx.ui_sh.u_tex, 0);
        ctx.gl.ActiveTexture(glc::kTexture0);

        for (const UiBatchCmd& cmd : ctx.ui_cmds) {
            if (cmd.count == 0) {
                continue;
            }
            if (cmd.tex != 0) {
                ctx.gl.BindTexture(glc::kTexture2D, cmd.tex);
                ctx.gl.Uniform1i(ctx.ui_sh.u_use_tex, 1);
            } else {
                ctx.gl.BindTexture(glc::kTexture2D, 0);
                ctx.gl.Uniform1i(ctx.ui_sh.u_use_tex, 0);
            }
            ctx.gl.DrawArrays(glc::kTriangles,
                              static_cast<GLint>(cmd.first),
                              static_cast<GLsizei>(cmd.count));
            ++ctx.cur_stats.draw_calls;
            ctx.cur_stats.triangles += cmd.count / 3u;
        }
        ctx.gl.BindVertexArray(0);
    }

    ctx.gl.Enable(glc::kDepthTest);
    ctx.gl.Enable(glc::kCullFace);
    ctx.gl.Disable(glc::kBlend);
    ctx.in_ui = false;
}

int32_t measure_text_width(const rn_ctx& ctx, const char* text) noexcept {
    if (!text) {
        return 0;
    }

    int32_t cur = 0;
    int32_t best = 0;
    uint8_t r = 0, g = 0, b = 0;
    const char* p = text;

    while (*p != '\0') {
        if (parse_color_code(p, 0xFFFFFFFFu, r, g, b)) {
            continue;
        }
        const uint8_t ch = static_cast<uint8_t>(*p++);
        if (ch == '\n') {
            if (cur > best) {
                best = cur;
            }
            cur = 0;
            continue;
        }
        if (ch == '\r') {
            continue;
        }
        const int32_t gw = static_cast<int32_t>(ctx.font_widths[ch] ? ctx.font_widths[ch] : 6u);
        cur += gw;
    }
    return (cur > best) ? cur : best;
}

} // namespace rn_internal
