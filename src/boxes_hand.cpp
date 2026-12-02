#include "internal.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace rn_internal {

namespace {

constexpr float kPi = 3.14159265358979323846f;

inline Vec3 xform_point(const Mat4& m, float x, float y, float z) noexcept {
    return Vec3{
        m.m[0] * x + m.m[4] * y + m.m[8]  * z + m.m[12],
        m.m[1] * x + m.m[5] * y + m.m[9]  * z + m.m[13],
        m.m[2] * x + m.m[6] * y + m.m[10] * z + m.m[14]
    };
}

inline uint8_t scale_u8(uint8_t c, float f) noexcept {
    const float v = static_cast<float>(c) * f;
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 255.0f) + 0.5f);
}

void push_quad(std::vector<BoxVertex>& out, const BoxVertex& a, const BoxVertex& b,
               const BoxVertex& c, const BoxVertex& d) {
    out.push_back(a);
    out.push_back(b);
    out.push_back(c);
    out.push_back(a);
    out.push_back(c);
    out.push_back(d);
}

void emit_face_xform(std::vector<BoxVertex>& out, const Mat4& m,
                     const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3,
                     float u0, float v0, float u1, float v1,
                     uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                     uint8_t sky, uint8_t blk, float shade) {
    const Vec3 w0 = xform_point(m, p0.x, p0.y, p0.z);
    const Vec3 w1 = xform_point(m, p1.x, p1.y, p1.z);
    const Vec3 w2 = xform_point(m, p2.x, p2.y, p2.z);
    const Vec3 w3 = xform_point(m, p3.x, p3.y, p3.z);
    const uint8_t sr = scale_u8(r, shade);
    const uint8_t sg = scale_u8(g, shade);
    const uint8_t sb = scale_u8(b, shade);
    push_quad(out,
              BoxVertex{w0.x, w0.y, w0.z, u0, v1, sr, sg, sb, a, sky, blk, 0, 0},
              BoxVertex{w1.x, w1.y, w1.z, u1, v1, sr, sg, sb, a, sky, blk, 0, 0},
              BoxVertex{w2.x, w2.y, w2.z, u1, v0, sr, sg, sb, a, sky, blk, 0, 0},
              BoxVertex{w3.x, w3.y, w3.z, u0, v0, sr, sg, sb, a, sky, blk, 0, 0});
}

void emit_cube(std::vector<BoxVertex>& out, const Mat4& model,
               float sx, float sy, float sz,
               const float face_uv[6][4], const uint32_t face_rgba[6],
               uint8_t sky, uint8_t blk) {
    const float hx = sx * 0.5f;
    const float hy = sy * 0.5f;
    const float hz = sz * 0.5f;

    struct FaceDesc {
        Vec3  v0, v1, v2, v3;
        float shade;
    };
    const FaceDesc faces[6] = {
        {Vec3{-hx, -hy, -hz}, Vec3{ hx, -hy, -hz}, Vec3{ hx, -hy,  hz}, Vec3{-hx, -hy,  hz}, 0.5f}, // NEG_Y
        {Vec3{-hx,  hy,  hz}, Vec3{ hx,  hy,  hz}, Vec3{ hx,  hy, -hz}, Vec3{-hx,  hy, -hz}, 1.0f}, // POS_Y
        {Vec3{ hx, -hy, -hz}, Vec3{-hx, -hy, -hz}, Vec3{-hx,  hy, -hz}, Vec3{ hx,  hy, -hz}, 0.8f}, // NEG_Z
        {Vec3{-hx, -hy,  hz}, Vec3{ hx, -hy,  hz}, Vec3{ hx,  hy,  hz}, Vec3{-hx,  hy,  hz}, 0.8f}, // POS_Z
        {Vec3{-hx, -hy, -hz}, Vec3{-hx, -hy,  hz}, Vec3{-hx,  hy,  hz}, Vec3{-hx,  hy, -hz}, 0.6f}, // NEG_X
        {Vec3{ hx, -hy,  hz}, Vec3{ hx, -hy, -hz}, Vec3{ hx,  hy, -hz}, Vec3{ hx,  hy,  hz}, 0.6f}, // POS_X
    };

    for (int f = 0; f < 6; ++f) {
        uint8_t r = 255, g = 255, b = 255, a = 255;
        unpack_rgba(face_rgba[f], r, g, b, a);
        emit_face_xform(out, model,
                        faces[f].v0, faces[f].v1, faces[f].v2, faces[f].v3,
                        face_uv[f][0], face_uv[f][1], face_uv[f][2], face_uv[f][3],
                        r, g, b, a, sky, blk, faces[f].shade);
    }
}

void upload_and_draw_boxes(rn_ctx& ctx, const Mat4& mvp, rn_tex tex,
                           float fog_start, float fog_end,
                           const std::vector<BoxVertex>& verts) {
    if (verts.empty()) {
        return;
    }
    const size_t bytes = verts.size() * sizeof(BoxVertex);
    ctx.gl.UseProgram(ctx.box_sh.prog);
    ctx.gl.UniformMatrix4fv(ctx.box_sh.u_mvp, 1, glc::kFalse, mvp.m);
    ctx.gl.Uniform1i(ctx.box_sh.u_tex, 0);
    ctx.gl.Uniform1i(ctx.box_sh.u_use_tex, tex != 0 ? 1 : 0);
    ctx.gl.Uniform3f(ctx.box_sh.u_fog_color, ctx.fog_color.x, ctx.fog_color.y, ctx.fog_color.z);
    ctx.gl.Uniform1f(ctx.box_sh.u_fog_start, fog_start);
    ctx.gl.Uniform1f(ctx.box_sh.u_fog_end, fog_end);
    ctx.gl.Uniform1f(ctx.box_sh.u_sky_brightness, ctx.env.sky_brightness);
    ctx.gl.Uniform1f(ctx.box_sh.u_brightness, ctx.opt.brightness);

    ctx.gl.ActiveTexture(glc::kTexture0);
    ctx.gl.BindTexture(glc::kTexture2D, tex);

    ctx.gl.BindVertexArray(ctx.box_buf.vao);
    ctx.gl.BindBuffer(glc::kArrayBuffer, ctx.box_buf.vbo);
    ctx.gl.BufferData(glc::kArrayBuffer, static_cast<GLsizeiptr>(bytes), verts.data(), glc::kStreamDraw);
    if (bytes > ctx.box_buf.capacity) {
        ctx.box_buf.capacity = bytes;
    }

    ctx.gl.DrawArrays(glc::kTriangles, 0, static_cast<GLsizei>(verts.size()));
    ++ctx.cur_stats.draw_calls;
    ctx.cur_stats.triangles += static_cast<uint32_t>(verts.size() / 3);
    ctx.gl.BindVertexArray(0);
}

} // namespace

void draw_boxes(rn_ctx& ctx, rn_tex tex, const rn_box* boxes, size_t count) {
    if (!ctx.in_frame || !boxes || count == 0) {
        return;
    }

    ctx.scratch_boxes.clear();
    const Vec3 cam_right{ctx.view.m[0], ctx.view.m[4], ctx.view.m[8]};
    const Vec3 cam_up{ctx.view.m[1], ctx.view.m[5], ctx.view.m[9]};

    for (size_t i = 0; i < count; ++i) {
        const rn_box& b = boxes[i];
        const float bx = static_cast<float>(static_cast<double>(b.x) - ctx.cam.x);
        const float by = static_cast<float>(static_cast<double>(b.y) - ctx.cam.y);
        const float bz = static_cast<float>(static_cast<double>(b.z) - ctx.cam.z);
        if (b.billboard) {
            uint8_t cr = 255, cg = 255, cb = 255, ca = 255;
            unpack_rgba(b.rgba, cr, cg, cb, ca);
            const float hx = b.size_x * 0.5f;
            const float hy = b.size_y * 0.5f;
            const Vec3 rx{cam_right.x * hx, cam_right.y * hx, cam_right.z * hx};
            const Vec3 uy{cam_up.x * hy, cam_up.y * hy, cam_up.z * hy};
            const BoxVertex v0{bx - rx.x - uy.x, by - rx.y - uy.y, bz - rx.z - uy.z,
                               b.u0, b.v1, cr, cg, cb, ca, b.sky_light, b.block_light, 0, 0};
            const BoxVertex v1{bx + rx.x - uy.x, by + rx.y - uy.y, bz + rx.z - uy.z,
                               b.u1, b.v1, cr, cg, cb, ca, b.sky_light, b.block_light, 0, 0};
            const BoxVertex v2{bx + rx.x + uy.x, by + rx.y + uy.y, bz + rx.z + uy.z,
                               b.u1, b.v0, cr, cg, cb, ca, b.sky_light, b.block_light, 0, 0};
            const BoxVertex v3{bx - rx.x + uy.x, by - rx.y + uy.y, bz - rx.z + uy.z,
                               b.u0, b.v0, cr, cg, cb, ca, b.sky_light, b.block_light, 0, 0};
            push_quad(ctx.scratch_boxes, v0, v1, v2, v3);
        } else {
            const Mat4 r = mat4_mul(mat4_rotate_y(b.rot_y),
                                    mat4_mul(mat4_rotate_x(b.rot_x), mat4_rotate_z(b.rot_z)));
            const Mat4 model = mat4_mul(mat4_translate(bx, by, bz), r);
            float face_uv[6][4]{};
            uint32_t face_rgba[6]{};
            for (int f = 0; f < 6; ++f) {
                face_uv[f][0] = b.u0;
                face_uv[f][1] = b.v0;
                face_uv[f][2] = b.u1;
                face_uv[f][3] = b.v1;
                face_rgba[f] = b.rgba;
            }
            emit_cube(ctx.scratch_boxes, model, b.size_x, b.size_y, b.size_z,
                      face_uv, face_rgba, b.sky_light, b.block_light);
        }
    }

    float fog_start = ctx.opt.fog_start;
    float fog_end = ctx.opt.fog_end;
    if (ctx.env.submersion == RN_SUBMERGE_WATER) {
        fog_start = 0.0f;
        fog_end = std::min(fog_end, 24.0f);
    } else if (ctx.env.submersion == RN_SUBMERGE_LAVA) {
        fog_start = 0.0f;
        fog_end = std::min(fog_end, 6.0f);
    }

    ctx.gl.Enable(glc::kDepthTest);
    ctx.gl.Enable(glc::kCullFace);
    ctx.gl.Enable(glc::kBlend);
    ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
    upload_and_draw_boxes(ctx, ctx.vp, tex, fog_start, fog_end, ctx.scratch_boxes);
    ctx.gl.Disable(glc::kBlend);
}

void draw_hand(rn_ctx& ctx, rn_tex terrain_tex, rn_tex items_tex, rn_tex skin_tex,
               const rn_hand_state& hand) {
    if (!ctx.in_frame || ctx.width <= 0 || ctx.height <= 0) {
        return;
    }

    ctx.gl.Clear(glc::kDepthBufferBit);

    const float aspect = static_cast<float>(ctx.width) / static_cast<float>(ctx.height);
    const float fov = (ctx.opt.fov_deg > 1.0f && ctx.opt.fov_deg < 179.0f) ? ctx.opt.fov_deg : 70.0f;
    const Mat4 hand_proj = mat4_perspective(fov, aspect, 0.05f, 16.0f);

    const float swing = std::clamp(hand.swing_progress, 0.0f, 1.0f);
    const float equip = std::clamp(hand.equip_progress, 0.0f, 1.0f);
    const float s_sq   = std::sin(swing * swing * kPi);
    const float s_sqrt = std::sin(std::sqrt(swing) * kPi);
    const float s_lin  = std::sin(swing * kPi);
    const float s_2pi  = std::sin(std::sqrt(swing) * 2.0f * kPi);
    const float equip_y = -(1.0f - equip) * 0.6f;

    ctx.scratch_boxes.clear();

    if (hand.kind == RN_HAND_EMPTY) {
        Mat4 m = mat4_translate(hand.bob_x - 0.3f * s_sqrt + 0.64f,
                                hand.bob_y + 0.4f * s_2pi - 0.60f + equip_y,
                                -0.4f * s_lin - 0.72f);
        m = mat4_mul(m, mat4_rotate_y(45.0f + s_sqrt * 70.0f));
        m = mat4_mul(m, mat4_rotate_z(-s_sq * 20.0f));
        m = mat4_mul(m, mat4_translate(-1.0f, 3.6f, 3.5f));
        m = mat4_mul(m, mat4_rotate_z(120.0f));
        m = mat4_mul(m, mat4_rotate_x(200.0f));
        m = mat4_mul(m, mat4_rotate_y(-135.0f));
        m = mat4_mul(m, mat4_translate(5.6f, 0.0f, 0.0f));
        m = mat4_mul(m, mat4_scale(0.0625f, 0.0625f, 0.0625f));
        m = mat4_mul(m, mat4_translate(-6.0f, 6.0f, 0.0f));

        const Mat4 mvp = mat4_mul(hand_proj, m);

        constexpr float inv_w = 1.0f / 64.0f;
        constexpr float inv_h = 1.0f / 32.0f;
        float face_uv[6][4]{};
        auto set_uv = [&](int f, float u0, float v0, float u1, float v1) {
            face_uv[f][0] = u0 * inv_w;
            face_uv[f][1] = v0 * inv_h;
            face_uv[f][2] = u1 * inv_w;
            face_uv[f][3] = v1 * inv_h;
        };

        // In ModelBiped space (-hy = shoulder y0, +hy = fist y1), flip v0/v1 on sides so fist is at +hy.
        set_uv(RN_FACE_NEG_Y, 44.0f, 16.0f, 48.0f, 20.0f);
        set_uv(RN_FACE_POS_Y, 48.0f, 16.0f, 52.0f, 20.0f);
        set_uv(RN_FACE_NEG_Z, 44.0f, 32.0f, 48.0f, 20.0f);
        set_uv(RN_FACE_POS_Z, 52.0f, 32.0f, 56.0f, 20.0f);
        set_uv(RN_FACE_NEG_X, 40.0f, 32.0f, 44.0f, 20.0f);
        set_uv(RN_FACE_POS_X, 48.0f, 32.0f, 52.0f, 20.0f);

        const uint32_t arm_col = (skin_tex == 0) ? 0xD8A888FFu : 0xFFFFFFFFu;
        const uint32_t face_rgba[6] = {arm_col, arm_col, arm_col, arm_col, arm_col, arm_col};

        emit_cube(ctx.scratch_boxes, mat4_identity(), 4.0f, 12.0f, 4.0f,
                  face_uv, face_rgba, hand.sky_light, hand.block_light);

        ctx.gl.Enable(glc::kDepthTest);
        ctx.gl.DepthMask(glc::kTrue);
        ctx.gl.Enable(glc::kCullFace);
        ctx.gl.Disable(glc::kBlend);
        upload_and_draw_boxes(ctx, mvp, skin_tex, 1e6f, 2e6f, ctx.scratch_boxes);
        return;
    }

    Mat4 m = mat4_translate(0.56f + hand.bob_x - s_sqrt * 0.4f,
                            -0.52f + hand.bob_y + equip_y + s_2pi * 0.2f,
                            -0.72f - s_lin * 0.2f);
    m = mat4_mul(m, mat4_rotate_y(45.0f - s_sq * 20.0f));
    m = mat4_mul(m, mat4_rotate_z(-s_sqrt * 20.0f));
    m = mat4_mul(m, mat4_rotate_x(-s_sqrt * 80.0f));

    if (hand.kind == RN_HAND_BLOCK) {
        const Mat4 mvp = mat4_mul(hand_proj, m);
        const rn_block_style& st = ctx.styles[hand.block_id];
        float face_uv[6][4]{};
        uint32_t face_rgba[6]{};
        for (int f = 0; f < 6; ++f) {
            int16_t tile = st.tiles[f];
            if (tile == RN_TEX_NONE) tile = st.tiles[RN_FACE_POS_Y];
            if (tile >= 0) tile_uv_bounds(tile, face_uv[f][0], face_uv[f][1], face_uv[f][2], face_uv[f][3]);
            const bool foliage = (st.flags & RN_BF_FOLIAGE_TINT) != 0;
            const bool grass_top = ((st.flags & RN_BF_GRASS_TINT) != 0) && (f == RN_FACE_POS_Y);
            face_rgba[f] = foliage ? 0x59AE30FFu : (grass_top ? 0x79C05AFFu : 0xFFFFFFFFu);
        }
        emit_cube(ctx.scratch_boxes, mat4_identity(), 0.40f, 0.40f, 0.40f,
                  face_uv, face_rgba, hand.sky_light, hand.block_light);

        if (ctx.opt.fancy_graphics && (st.flags & RN_BF_SIDE_OVERLAY) != 0 && st.overlay_tile >= 0) {
            float ou0 = 0.0f, ov0 = 0.0f, ou1 = 0.0f, ov1 = 0.0f;
            tile_uv_bounds(st.overlay_tile, ou0, ov0, ou1, ov1);
            constexpr float h = 0.20f;
            constexpr float o = 0.201f;
            const Mat4 id = mat4_identity();
            emit_face_xform(ctx.scratch_boxes, id, Vec3{ h, -h, -o}, Vec3{-h, -h, -o},
                            Vec3{-h,  h, -o}, Vec3{ h,  h, -o}, ou0, ov0, ou1, ov1,
                            0x79u, 0xC0u, 0x5Au, 0xFFu, hand.sky_light, hand.block_light, 0.8f);
            emit_face_xform(ctx.scratch_boxes, id, Vec3{-h, -h,  o}, Vec3{ h, -h,  o},
                            Vec3{ h,  h,  o}, Vec3{-h,  h,  o}, ou0, ov0, ou1, ov1,
                            0x79u, 0xC0u, 0x5Au, 0xFFu, hand.sky_light, hand.block_light, 0.8f);
            emit_face_xform(ctx.scratch_boxes, id, Vec3{-o, -h, -h}, Vec3{-o, -h,  h},
                            Vec3{-o,  h,  h}, Vec3{-o,  h, -h}, ou0, ov0, ou1, ov1,
                            0x79u, 0xC0u, 0x5Au, 0xFFu, hand.sky_light, hand.block_light, 0.6f);
            emit_face_xform(ctx.scratch_boxes, id, Vec3{ o, -h,  h}, Vec3{ o, -h, -h},
                            Vec3{ o,  h, -h}, Vec3{ o,  h,  h}, ou0, ov0, ou1, ov1,
                            0x79u, 0xC0u, 0x5Au, 0xFFu, hand.sky_light, hand.block_light, 0.6f);
        }

        ctx.gl.Enable(glc::kDepthTest);
        ctx.gl.DepthMask(glc::kTrue);
        ctx.gl.Enable(glc::kCullFace);
        const bool needs_blend = (st.flags & (RN_BF_CUTOUT | RN_BF_TRANSLUCENT | RN_BF_SIDE_OVERLAY)) != 0;
        if (needs_blend) {
            ctx.gl.Enable(glc::kBlend);
            ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
        } else {
            ctx.gl.Disable(glc::kBlend);
        }
        upload_and_draw_boxes(ctx, mvp, terrain_tex, 1e6f, 2e6f, ctx.scratch_boxes);
        if (needs_blend) {
            ctx.gl.Disable(glc::kBlend);
        }
        return;
    }

    if (hand.kind == RN_HAND_ITEM) {
        m = mat4_mul(m, mat4_scale(0.4f, 0.4f, 0.4f));
        m = mat4_mul(m, mat4_translate(0.0f, 0.12f, 0.0f));
        m = mat4_mul(m, mat4_scale(1.5f, 1.5f, 1.5f));
        m = mat4_mul(m, mat4_rotate_y(50.0f));
        m = mat4_mul(m, mat4_rotate_z(335.0f));
        m = mat4_mul(m, mat4_translate(-0.5f, -0.25f, 0.0f));

        const Mat4 mvp = mat4_mul(hand_proj, m);
        float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
        if (hand.item_tile >= 0) {
            tile_uv_bounds(hand.item_tile, u0, v0, u1, v1);
        }

        constexpr float kThick = 0.0625f;
        const Mat4 id = mat4_identity();
        emit_face_xform(ctx.scratch_boxes, id, Vec3{0.0f, 0.0f, 0.0f}, Vec3{1.0f, 0.0f, 0.0f},
                        Vec3{1.0f, 1.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f},
                        u0, v0, u1, v1, 255, 255, 255, 255, hand.sky_light, hand.block_light, 1.0f);
        emit_face_xform(ctx.scratch_boxes, id, Vec3{1.0f, 0.0f, -kThick}, Vec3{0.0f, 0.0f, -kThick},
                        Vec3{0.0f, 1.0f, -kThick}, Vec3{1.0f, 1.0f, -kThick},
                        u1, v0, u0, v1, 255, 255, 255, 255, hand.sky_light, hand.block_light, 1.0f);

        for (int k = 0; k < 16; ++k) {
            const float f0 = static_cast<float>(k) / 16.0f;
            const float f1 = static_cast<float>(k + 1) / 16.0f;
            const float fc = (static_cast<float>(k) + 0.5f) / 16.0f;
            const float uc = u0 + (u1 - u0) * fc;
            const float vc = v1 + (v0 - v1) * fc;

            emit_face_xform(ctx.scratch_boxes, id, Vec3{f0, 0.0f, -kThick}, Vec3{f0, 0.0f, 0.0f},
                            Vec3{f0, 1.0f, 0.0f}, Vec3{f0, 1.0f, -kThick},
                            uc, v0, uc, v1, 255, 255, 255, 255, hand.sky_light, hand.block_light, 0.6f);
            emit_face_xform(ctx.scratch_boxes, id, Vec3{f1, 0.0f, 0.0f}, Vec3{f1, 0.0f, -kThick},
                            Vec3{f1, 1.0f, -kThick}, Vec3{f1, 1.0f, 0.0f},
                            uc, v0, uc, v1, 255, 255, 255, 255, hand.sky_light, hand.block_light, 0.6f);
            emit_face_xform(ctx.scratch_boxes, id, Vec3{0.0f, f0, -kThick}, Vec3{1.0f, f0, -kThick},
                            Vec3{1.0f, f0, 0.0f}, Vec3{0.0f, f0, 0.0f},
                            u0, vc, u1, vc, 255, 255, 255, 255, hand.sky_light, hand.block_light, 0.5f);
            emit_face_xform(ctx.scratch_boxes, id, Vec3{0.0f, f1, 0.0f}, Vec3{1.0f, f1, 0.0f},
                            Vec3{1.0f, f1, -kThick}, Vec3{0.0f, f1, -kThick},
                            u0, vc, u1, vc, 255, 255, 255, 255, hand.sky_light, hand.block_light, 1.0f);
        }

        ctx.gl.Enable(glc::kDepthTest);
        ctx.gl.DepthMask(glc::kTrue);
        ctx.gl.Enable(glc::kCullFace);
        ctx.gl.Enable(glc::kBlend);
        ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
        upload_and_draw_boxes(ctx, mvp, items_tex, 1e6f, 2e6f, ctx.scratch_boxes);
        ctx.gl.Disable(glc::kBlend);
    }
}

} // namespace rn_internal
