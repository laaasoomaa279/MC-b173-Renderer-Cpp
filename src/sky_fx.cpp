#include "internal.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace rn_internal {

namespace {

constexpr float kPi = 3.14159265358979323846f;

inline float lerpf(float a, float b, float t) noexcept { return a + (b - a) * t; }

inline Vec3 lerp3(const Vec3& a, const Vec3& b, float t) noexcept {
    return Vec3{lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t)};
}

inline uint8_t to_u8(float v) noexcept {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

template <typename VertT>
void upload_and_draw(rn_ctx& ctx, DynBuffer& buf, const std::vector<VertT>& verts, GLenum mode) {
    if (verts.empty()) return;
    const size_t bytes = verts.size() * sizeof(VertT);
    ctx.gl.BindVertexArray(buf.vao);
    ctx.gl.BindBuffer(glc::kArrayBuffer, buf.vbo);
    ctx.gl.BufferData(glc::kArrayBuffer, static_cast<GLsizeiptr>(bytes), verts.data(), glc::kStreamDraw);
    if (bytes > buf.capacity) buf.capacity = bytes;
    ctx.gl.DrawArrays(mode, 0, static_cast<GLsizei>(verts.size()));
    ++ctx.cur_stats.draw_calls;
    if (mode == glc::kTriangles) {
        ctx.cur_stats.triangles += static_cast<uint32_t>(verts.size() / 3);
    }
}

void compute_sky_fog_colors(const rn_sky_env& env, Vec3& out_sky, Vec3& out_fog) noexcept {
    if (env.dimension == -1) {
        out_sky = Vec3{0.20f, 0.03f, 0.03f};
        out_fog = out_sky;
    } else {
        const float cos_a = std::cos(env.time_of_day * 2.0f * kPi);
        const float day = std::clamp(cos_a * 2.0f + 0.5f, 0.0f, 1.0f);
        Vec3 sky = lerp3(Vec3{0.01f, 0.01f, 0.04f}, Vec3{0.48f, 0.70f, 1.00f}, day);
        Vec3 fog = lerp3(Vec3{0.03f, 0.04f, 0.08f}, Vec3{0.72f, 0.84f, 1.00f}, day);

        const float rain = std::clamp(env.rain_strength, 0.0f, 1.0f);
        const float thunder = std::clamp(env.thunder_strength, 0.0f, 1.0f);
        if (rain > 0.0f) {
            sky = lerp3(sky, Vec3{0.32f * day + 0.04f, 0.35f * day + 0.04f, 0.40f * day + 0.06f}, rain * 0.75f);
            fog = lerp3(fog, Vec3{0.42f * day + 0.05f, 0.45f * day + 0.05f, 0.50f * day + 0.07f}, rain * 0.75f);
        }
        if (thunder > 0.0f) {
            const float dark = 1.0f - 0.35f * thunder;
            sky = Vec3{sky.x * dark, sky.y * dark, sky.z * dark};
            fog = Vec3{fog.x * dark, fog.y * dark, fog.z * dark};
        }
        if (std::abs(cos_a) < 0.4f) {
            const float sunset = (1.0f - std::abs(cos_a) / 0.4f) * (1.0f - rain * 0.8f);
            fog = lerp3(fog, Vec3{0.88f, 0.36f, 0.18f}, sunset * 0.45f);
        }
        out_sky = sky;
        out_fog = fog;
    }

    if (env.submersion == RN_SUBMERGE_WATER) {
        out_fog = Vec3{0.05f, 0.14f, 0.35f};
        out_sky = out_fog;
    } else if (env.submersion == RN_SUBMERGE_LAVA) {
        out_fog = Vec3{0.60f, 0.12f, 0.02f};
        out_sky = out_fog;
    }
}

void push_sky_quad(std::vector<SkyVertex>& out, const SkyVertex& a, const SkyVertex& b,
                   const SkyVertex& c, const SkyVertex& d) {
    out.push_back(a); out.push_back(b); out.push_back(c);
    out.push_back(a); out.push_back(c); out.push_back(d);
}

void push_box_quad(std::vector<BoxVertex>& out, const BoxVertex& a, const BoxVertex& b,
                   const BoxVertex& c, const BoxVertex& d) {
    out.push_back(a); out.push_back(b); out.push_back(c);
    out.push_back(a); out.push_back(c); out.push_back(d);
}

void build_sky_dome_and_stars(const rn_ctx& ctx, float r, const Vec3& sky_col, const Vec3& fog_col,
                              std::vector<SkyVertex>& out) {
    out.clear();
    const uint8_t sr = to_u8(sky_col.x), sg = to_u8(sky_col.y), sb = to_u8(sky_col.z);
    const uint8_t fr = to_u8(fog_col.x), fg = to_u8(fog_col.y), fb = to_u8(fog_col.z);

    constexpr int kSlices = 16;
    constexpr float kEl[4] = {0.99f, 0.55f, 0.12f, -0.18f};
    const uint8_t rr[4] = {sr, to_u8(lerpf(sky_col.x, fog_col.x, 0.45f)), fr, fr};
    const uint8_t rg[4] = {sg, to_u8(lerpf(sky_col.y, fog_col.y, 0.45f)), fg, fg};
    const uint8_t rb[4] = {sb, to_u8(lerpf(sky_col.z, fog_col.z, 0.45f)), fb, fb};

    const SkyVertex zenith{0.0f, r, 0.0f, 0.0f, 0.0f, sr, sg, sb, 255};
    for (int s = 0; s < kSlices; ++s) {
        const float a0 = static_cast<float>(s) * (2.0f * kPi / kSlices);
        const float a1 = static_cast<float>(s + 1) * (2.0f * kPi / kSlices);
        const float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
        const float y0 = std::sin(kEl[0]) * r, rad0 = std::cos(kEl[0]) * r;
        out.push_back(zenith);
        out.push_back(SkyVertex{c0 * rad0, y0, s0 * rad0, 0, 0, rr[0], rg[0], rb[0], 255});
        out.push_back(SkyVertex{c1 * rad0, y0, s1 * rad0, 0, 0, rr[0], rg[0], rb[0], 255});

        for (int k = 0; k < 3; ++k) {
            const float ya = std::sin(kEl[k]) * r, ra = std::cos(kEl[k]) * r;
            const float yb = std::sin(kEl[k + 1]) * r, rb_rad = std::cos(kEl[k + 1]) * r;
            push_sky_quad(out,
                          SkyVertex{c0 * ra, ya, s0 * ra, 0, 0, rr[k], rg[k], rb[k], 255},
                          SkyVertex{c1 * ra, ya, s1 * ra, 0, 0, rr[k], rg[k], rb[k], 255},
                          SkyVertex{c1 * rb_rad, yb, s1 * rb_rad, 0, 0, rr[k + 1], rg[k + 1], rb[k + 1], 255},
                          SkyVertex{c0 * rb_rad, yb, s0 * rb_rad, 0, 0, rr[k + 1], rg[k + 1], rb[k + 1], 255});
        }
    }

    const float cel = ctx.env.time_of_day * 2.0f * kPi;
    const float cos_a = std::cos(cel);
    const float rain = std::clamp(ctx.env.rain_strength, 0.0f, 1.0f);
    if (std::abs(cos_a) < 0.4f && rain < 0.99f) {
        const float glow = (1.0f - std::abs(cos_a) / 0.4f) * (1.0f - rain);
        const float sun_sign = (std::sin(cel) >= 0.0f) ? -1.0f : 1.0f;
        const SkyVertex ctr{sun_sign * r * 0.92f, 0.0f, 0.0f, 0, 0, 255, 110, 45, to_u8(glow * 0.72f)};
        for (int i = 0; i < 12; ++i) {
            const float p0 = static_cast<float>(i) * (2.0f * kPi / 12.0f);
            const float p1 = static_cast<float>(i + 1) * (2.0f * kPi / 12.0f);
            out.push_back(ctr);
            out.push_back(SkyVertex{sun_sign * r * 0.65f, std::sin(p0) * r * 0.55f, std::cos(p0) * r * 0.55f, 0, 0, 220, 75, 35, 0});
            out.push_back(SkyVertex{sun_sign * r * 0.65f, std::sin(p1) * r * 0.55f, std::cos(p1) * r * 0.55f, 0, 0, 220, 75, 35, 0});
        }
    }

    const float star_alpha = std::clamp((-cos_a - 0.1f) * 2.0f, 0.0f, 1.0f) * (1.0f - rain);
    if (star_alpha > 0.01f) {
        uint32_t rng = 10842u;
        auto next_f = [&rng]() noexcept -> float {
            rng = rng * 1664525u + 1013904223u;
            return static_cast<float>((rng >> 8) & 0xFFFFu) / 65535.0f;
        };
        const float cc = std::cos(cel), ss = std::sin(cel), dist = r * 0.96f;
        const uint8_t sa = to_u8(star_alpha);
        for (int i = 0; i < 400; ++i) {
            float dx = next_f() * 2.0f - 1.0f, dy = next_f() * 2.0f - 1.0f, dz = next_f() * 2.0f - 1.0f;
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 >= 1.0f || d2 < 0.01f) continue;
            const float inv = 1.0f / std::sqrt(d2);
            dx *= inv; dy *= inv; dz *= inv;
            const float rx = dx * cc - dy * ss, ry = dx * ss + dy * cc, rz = dz;
            if (ry < -0.1f) continue;
            float tx = -rz, tz = rx;
            const float tlen = std::sqrt(tx * tx + tz * tz);
            if (tlen < 1e-4f) { tx = 1.0f; tz = 0.0f; } else { tx /= tlen; tz /= tlen; }
            const float bx = ry * tz, by = rz * tx - rx * tz, bz = -ry * tx;
            const float sz = (0.14f + next_f() * 0.14f) * (r / 80.0f);
            const float cx = rx * dist, cy = ry * dist, cz = rz * dist;
            push_sky_quad(out,
                          SkyVertex{cx - tx * sz - bx * sz, cy - by * sz, cz - tz * sz - bz * sz, 0, 0, 255, 255, 255, sa},
                          SkyVertex{cx + tx * sz - bx * sz, cy - by * sz, cz + tz * sz - bz * sz, 0, 0, 255, 255, 255, sa},
                          SkyVertex{cx + tx * sz + bx * sz, cy + by * sz, cz + tz * sz + bz * sz, 0, 0, 255, 255, 255, sa},
                          SkyVertex{cx - tx * sz + bx * sz, cy + by * sz, cz - tz * sz + bz * sz, 0, 0, 255, 255, 255, sa});
        }
    }
}

void build_celestial_quad(float dx, float dy, float t1x, float t1y, float dist, float h,
                          uint8_t a, std::vector<SkyVertex>& out) {
    out.clear();
    const float cx = dx * dist, cy = dy * dist;
    push_sky_quad(out,
                  SkyVertex{cx - t1x * h, cy - t1y * h, -h, 0.0f, 0.0f, a, a, a, a},
                  SkyVertex{cx + t1x * h, cy + t1y * h, -h, 1.0f, 0.0f, a, a, a, a},
                  SkyVertex{cx + t1x * h, cy + t1y * h,  h, 1.0f, 1.0f, a, a, a, a},
                  SkyVertex{cx - t1x * h, cy - t1y * h,  h, 0.0f, 1.0f, a, a, a, a});
}

void build_clouds(const rn_ctx& ctx, float day_bright, std::vector<SkyVertex>& out) {
    out.clear();
    const float cy = 108.0f - static_cast<float>(ctx.cam.y);
    const float rain = std::clamp(ctx.env.rain_strength, 0.0f, 1.0f);
    const float shade = lerpf(0.18f + 0.82f * day_bright, 0.35f, rain * 0.6f);
    const uint8_t cr = to_u8(shade), cg = to_u8(shade), cb = to_u8(shade * 1.02f), ca = 210;
    const uint8_t br = to_u8(shade * 0.72f);
    const uint8_t xr = to_u8(shade * 0.90f);
    const uint8_t zr = to_u8(shade * 0.80f);

    const double cloud_x = ctx.cam.x + static_cast<double>(ctx.env.cloud_time);
    const double cloud_z = ctx.cam.z;
    constexpr double kCloudSpanD = 3072.0;
    const double wrap_x = cloud_x - std::floor(cloud_x / kCloudSpanD) * kCloudSpanD;
    const double wrap_z = cloud_z - std::floor(cloud_z / kCloudSpanD) * kCloudSpanD;
    constexpr double kScaleD = 1.0 / kCloudSpanD;

    if (!ctx.opt.fancy_graphics) {
        constexpr float kSpan = 128.0f;
        const float u0 = static_cast<float>((wrap_x - static_cast<double>(kSpan)) * kScaleD);
        const float u1 = static_cast<float>((wrap_x + static_cast<double>(kSpan)) * kScaleD);
        const float v0 = static_cast<float>((wrap_z - static_cast<double>(kSpan)) * kScaleD);
        const float v1 = static_cast<float>((wrap_z + static_cast<double>(kSpan)) * kScaleD);
        push_sky_quad(out,
                      SkyVertex{-kSpan, cy, -kSpan, u0, v0, cr, cg, cb, ca},
                      SkyVertex{ kSpan, cy, -kSpan, u1, v0, cr, cg, cb, ca},
                      SkyVertex{ kSpan, cy,  kSpan, u1, v1, cr, cg, cb, ca},
                      SkyVertex{-kSpan, cy,  kSpan, u0, v1, cr, cg, cb, ca});
        return;
    }

    constexpr float kStep = 12.0f, kThick = 4.0f;
    constexpr double kStepD = 12.0;
    const float sx = static_cast<float>(std::floor(cloud_x / kStepD) * kStepD - cloud_x);
    const float sz = static_cast<float>(std::floor(cloud_z / kStepD) * kStepD - cloud_z);
    for (int gz = -10; gz < 10; ++gz) {
        for (int gx = -10; gx < 10; ++gx) {
            const float x0 = sx + static_cast<float>(gx) * kStep, x1 = x0 + kStep;
            const float z0 = sz + static_cast<float>(gz) * kStep, z1 = z0 + kStep;
            const float u0 = static_cast<float>((wrap_x + static_cast<double>(x0)) * kScaleD);
            const float u1 = static_cast<float>((wrap_x + static_cast<double>(x1)) * kScaleD);
            const float v0 = static_cast<float>((wrap_z + static_cast<double>(z0)) * kScaleD);
            const float v1 = static_cast<float>((wrap_z + static_cast<double>(z1)) * kScaleD);
            push_sky_quad(out, SkyVertex{x0, cy, z0, u0, v0, br, br, br, ca}, SkyVertex{x1, cy, z0, u1, v0, br, br, br, ca},
                          SkyVertex{x1, cy, z1, u1, v1, br, br, br, ca}, SkyVertex{x0, cy, z1, u0, v1, br, br, br, ca});
            push_sky_quad(out, SkyVertex{x0, cy + kThick, z1, u0, v1, cr, cg, cb, ca}, SkyVertex{x1, cy + kThick, z1, u1, v1, cr, cg, cb, ca},
                          SkyVertex{x1, cy + kThick, z0, u1, v0, cr, cg, cb, ca}, SkyVertex{x0, cy + kThick, z0, u0, v0, cr, cg, cb, ca});
            if (gx != 0) {
                const float wx = (gx > 0) ? x0 : x1, wu = (gx > 0) ? u0 : u1;
                const float za = (gx > 0) ? z0 : z1, zb = (gx > 0) ? z1 : z0;
                const float va = (gx > 0) ? v0 : v1, vb = (gx > 0) ? v1 : v0;
                push_sky_quad(out, SkyVertex{wx, cy, za, wu, va, xr, xr, xr, ca}, SkyVertex{wx, cy, zb, wu, vb, xr, xr, xr, ca},
                              SkyVertex{wx, cy + kThick, zb, wu, vb, xr, xr, xr, ca}, SkyVertex{wx, cy + kThick, za, wu, va, xr, xr, xr, ca});
            }
            if (gz != 0) {
                const float wz = (gz > 0) ? z0 : z1, wv = (gz > 0) ? v0 : v1;
                const float xa = (gz > 0) ? x1 : x0, xb = (gz > 0) ? x0 : x1;
                const float ua = (gz > 0) ? u1 : u0, ub = (gz > 0) ? u0 : u1;
                push_sky_quad(out, SkyVertex{xa, cy, wz, ua, wv, zr, zr, zr, ca}, SkyVertex{xb, cy, wz, ub, wv, zr, zr, zr, ca},
                              SkyVertex{xb, cy + kThick, wz, ub, wv, zr, zr, zr, ca}, SkyVertex{xa, cy + kThick, wz, ua, wv, zr, zr, zr, ca});
            }
        }
    }
}

void set_box_shader_uniforms(rn_ctx& ctx, float sky_bright, float gamma_bias) {
    float fog_start = ctx.opt.fog_start;
    float fog_end = ctx.opt.fog_end;
    if (ctx.env.submersion == RN_SUBMERGE_WATER) {
        fog_start = 0.0f;
        fog_end = std::min(fog_end, 24.0f);
    } else if (ctx.env.submersion == RN_SUBMERGE_LAVA) {
        fog_start = 0.0f;
        fog_end = std::min(fog_end, 6.0f);
    }
    ctx.gl.UseProgram(ctx.box_sh.prog);
    ctx.gl.UniformMatrix4fv(ctx.box_sh.u_mvp, 1, glc::kFalse, ctx.vp.m);
    ctx.gl.Uniform1i(ctx.box_sh.u_tex, 0);
    ctx.gl.Uniform1i(ctx.box_sh.u_use_tex, 1);
    ctx.gl.Uniform3f(ctx.box_sh.u_fog_color, ctx.fog_color.x, ctx.fog_color.y, ctx.fog_color.z);
    ctx.gl.Uniform1f(ctx.box_sh.u_fog_start, fog_start);
    ctx.gl.Uniform1f(ctx.box_sh.u_fog_end, fog_end);
    ctx.gl.Uniform1f(ctx.box_sh.u_sky_brightness, sky_bright);
    ctx.gl.Uniform1f(ctx.box_sh.u_brightness, gamma_bias);
}

} // namespace

void frame_begin(rn_ctx& ctx, const rn_camera& cam, const rn_sky_env& env) {
    ctx.cur_stats = rn_frame_stats{};
    if (ctx.width <= 0 || ctx.height <= 0) {
        ctx.in_frame = false;
        return;
    }
    ctx.cam = cam;
    ctx.env = env;
    ctx.in_frame = true;

    ctx.view = mat4_view_from_camera(cam);
    ctx.view.m[12] = ctx.view.m[13] = ctx.view.m[14] = 0.0f;
    const float aspect = static_cast<float>(ctx.width) / static_cast<float>(ctx.height);
    const float fov = (ctx.opt.fov_deg > 1.0f && ctx.opt.fov_deg < 179.0f) ? ctx.opt.fov_deg : 70.0f;
    const float z_near = cam.near_plane > 0.0f ? cam.near_plane : 0.05f;
    const float z_far = cam.far_plane > 1.0f ? cam.far_plane : 256.0f;
    ctx.proj = mat4_perspective(fov, aspect, z_near, z_far);
    ctx.vp = mat4_mul(ctx.proj, ctx.view);
    frustum_extract(ctx.vp, ctx.frustum);

    Vec3 sky_col{}, fog_col{};
    compute_sky_fog_colors(env, sky_col, fog_col);
    ctx.fog_color = fog_col;

    ctx.gl.Viewport(0, 0, ctx.width, ctx.height);
    ctx.gl.ClearColor(sky_col.x, sky_col.y, sky_col.z, 1.0f);
    ctx.gl.Clear(glc::kColorBufferBit | glc::kDepthBufferBit);
}

void draw_sky(rn_ctx& ctx, rn_tex sun_tex, rn_tex moon_tex, rn_tex clouds_tex) {
    if (!ctx.in_frame || ctx.env.dimension != 0) return;

    Mat4 view_rot = ctx.view;
    view_rot.m[12] = view_rot.m[13] = view_rot.m[14] = 0.0f;
    const Mat4 mvp_sky = mat4_mul(ctx.proj, view_rot);
    const float z_far = ctx.cam.far_plane > 1.0f ? ctx.cam.far_plane : 256.0f;
    const float r = std::clamp(z_far * 0.6f, 16.0f, 80.0f);

    Vec3 sky_col{}, fog_col{};
    compute_sky_fog_colors(ctx.env, sky_col, fog_col);

    ctx.gl.Enable(glc::kDepthTest);
    ctx.gl.DepthMask(glc::kFalse);
    ctx.gl.Disable(glc::kCullFace);
    ctx.gl.Enable(glc::kBlend);
    ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
    ctx.gl.UseProgram(ctx.sky_sh.prog);
    ctx.gl.UniformMatrix4fv(ctx.sky_sh.u_mvp, 1, glc::kFalse, mvp_sky.m);
    ctx.gl.Uniform1i(ctx.sky_sh.u_tex, 0);

    build_sky_dome_and_stars(ctx, r, sky_col, fog_col, ctx.scratch_sky);
    ctx.gl.Uniform1i(ctx.sky_sh.u_use_tex, 0);
    upload_and_draw(ctx, ctx.sky_buf, ctx.scratch_sky, glc::kTriangles);

    const float cel = ctx.env.time_of_day * 2.0f * kPi;
    const float sx = -std::sin(cel), sy = std::cos(cel), tx = std::cos(cel), ty = std::sin(cel);
    const uint8_t ca = to_u8(1.0f - std::clamp(ctx.env.rain_strength, 0.0f, 1.0f) * 0.85f);
    ctx.gl.ActiveTexture(glc::kTexture0);
    ctx.gl.Uniform1i(ctx.sky_sh.u_use_tex, 1);

    if (sun_tex != 0 || moon_tex != 0) {
        ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOne);
    }
    if (sun_tex != 0) {
        build_celestial_quad(sx, sy, tx, ty, r * 0.90f, r * 0.14f, ca, ctx.scratch_sky);
        ctx.gl.BindTexture(glc::kTexture2D, sun_tex);
        upload_and_draw(ctx, ctx.sky_buf, ctx.scratch_sky, glc::kTriangles);
    }
    if (moon_tex != 0) {
        build_celestial_quad(-sx, -sy, -tx, -ty, r * 0.90f, r * 0.11f, ca, ctx.scratch_sky);
        ctx.gl.BindTexture(glc::kTexture2D, moon_tex);
        upload_and_draw(ctx, ctx.sky_buf, ctx.scratch_sky, glc::kTriangles);
    }
    ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
    if (clouds_tex != 0) {
        ctx.gl.DepthMask(ctx.opt.fancy_graphics ? glc::kTrue : glc::kFalse);
        build_clouds(ctx, std::clamp(std::cos(cel) * 0.5f + 0.5f, 0.0f, 1.0f), ctx.scratch_sky);
        ctx.gl.BindTexture(glc::kTexture2D, clouds_tex);
        upload_and_draw(ctx, ctx.sky_buf, ctx.scratch_sky, glc::kTriangles);
    }

    ctx.gl.BindVertexArray(0);
    ctx.gl.DepthMask(glc::kTrue);
    ctx.gl.Enable(glc::kCullFace);
    ctx.gl.Disable(glc::kBlend);
}

void draw_weather(rn_ctx& ctx, rn_tex rain_tex, rn_tex snow_tex, const rn_weather_view& w) {
    if (!ctx.in_frame || ctx.env.rain_strength <= 0.01f || ctx.env.dimension != 0 ||
        !w.heightmap || w.size_x <= 0 || w.size_z <= 0) {
        return;
    }

    std::vector<BoxVertex> rain_verts, snow_verts;
    const uint8_t rain_a = to_u8(std::clamp(ctx.env.rain_strength, 0.0f, 1.0f) * 0.78f);
    const uint8_t snow_a = to_u8(std::clamp(ctx.env.rain_strength, 0.0f, 1.0f) * 0.88f);

    for (int32_t iz = 0; iz < w.size_z; ++iz) {
        for (int32_t ix = 0; ix < w.size_x; ++ix) {
            const size_t idx = static_cast<size_t>(iz) * static_cast<size_t>(w.size_x) + static_cast<size_t>(ix);
            const uint8_t kind = w.is_snow ? w.is_snow[idx] : 0u;
            if (kind == 2u) continue;
            const float wx = static_cast<float>(static_cast<double>(w.origin_x + ix) - ctx.cam.x);
            const float wz = static_cast<float>(static_cast<double>(w.origin_z + iz) - ctx.cam.z);
            const float y_bot = static_cast<float>(std::max(static_cast<double>(w.heightmap[idx]), ctx.cam.y - 16.0) - ctx.cam.y);
            const float y_top = 16.0f;
            if (y_top <= y_bot) continue;

            const bool is_snow = (kind == 1u);
            const float v0 = is_snow ? (-w.anim_time * 0.8f) : (-w.anim_time * 3.5f);
            const float v1 = v0 + (is_snow ? ((y_top - y_bot) * 0.35f) : ((y_top - y_bot) * 0.5f));
            const float u0 = is_snow ? (std::sin(w.anim_time * 1.5f + static_cast<float>(w.origin_x + ix) * 0.5f) * 0.25f) : 0.0f;
            const float u1 = u0 + 1.0f;
            const uint8_t a = is_snow ? snow_a : rain_a;
            std::vector<BoxVertex>& dst = is_snow ? snow_verts : rain_verts;
            const float x0 = wx + 0.15f, x1 = wx + 0.85f, z0 = wz + 0.15f, z1 = wz + 0.85f;
            auto plane = [&](float ax, float az, float bx, float bz) {
                push_box_quad(dst, BoxVertex{ax, y_bot, az, u0, v1, 255, 255, 255, a, 15, 0, 0, 0},
                              BoxVertex{bx, y_bot, bz, u1, v1, 255, 255, 255, a, 15, 0, 0, 0},
                              BoxVertex{bx, y_top, bz, u1, v0, 255, 255, 255, a, 15, 0, 0, 0},
                              BoxVertex{ax, y_top, az, u0, v0, 255, 255, 255, a, 15, 0, 0, 0});
            };
            plane(x0, z0, x1, z1);
            plane(x1, z0, x0, z1);
        }
    }

    set_box_shader_uniforms(ctx, ctx.env.sky_brightness, ctx.opt.brightness);
    ctx.gl.Enable(glc::kDepthTest);
    ctx.gl.Enable(glc::kBlend);
    ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
    ctx.gl.DepthMask(glc::kFalse);
    ctx.gl.Disable(glc::kCullFace);
    ctx.gl.ActiveTexture(glc::kTexture0);
    if (!rain_verts.empty() && rain_tex != 0) {
        ctx.gl.BindTexture(glc::kTexture2D, rain_tex);
        upload_and_draw(ctx, ctx.box_buf, rain_verts, glc::kTriangles);
    }
    if (!snow_verts.empty() && snow_tex != 0) {
        ctx.gl.BindTexture(glc::kTexture2D, snow_tex);
        upload_and_draw(ctx, ctx.box_buf, snow_verts, glc::kTriangles);
    }
    ctx.gl.BindVertexArray(0);
    ctx.gl.DepthMask(glc::kTrue);
    ctx.gl.Enable(glc::kCullFace);
    ctx.gl.Disable(glc::kBlend);
}

void draw_selection(rn_ctx& ctx, const rn_aabb& box, rn_tex terrain_tex, int32_t crack_stage) {
    if (!ctx.in_frame) return;

    constexpr double kPad = 0.002;
    auto rel = [](float v, double c, double p) noexcept -> float {
        return static_cast<float>(static_cast<double>(v) - c + p);
    };
    const float x0 = rel(box.min_x, ctx.cam.x, -kPad), y0 = rel(box.min_y, ctx.cam.y, -kPad), z0 = rel(box.min_z, ctx.cam.z, -kPad);
    const float x1 = rel(box.max_x, ctx.cam.x,  kPad), y1 = rel(box.max_y, ctx.cam.y,  kPad), z1 = rel(box.max_z, ctx.cam.z,  kPad);
    const float corners[8][3] = {
        {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1},
        {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}
    };
    static constexpr int kEdges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}
    };
    ctx.scratch_sky.clear();
    for (const auto& e : kEdges) {
        ctx.scratch_sky.push_back(SkyVertex{corners[e[0]][0], corners[e[0]][1], corners[e[0]][2], 0, 0, 0, 0, 0, 255});
        ctx.scratch_sky.push_back(SkyVertex{corners[e[1]][0], corners[e[1]][1], corners[e[1]][2], 0, 0, 0, 0, 0, 255});
    }

    ctx.gl.UseProgram(ctx.sky_sh.prog);
    ctx.gl.UniformMatrix4fv(ctx.sky_sh.u_mvp, 1, glc::kFalse, ctx.vp.m);
    ctx.gl.Uniform1i(ctx.sky_sh.u_use_tex, 0);
    ctx.gl.Enable(glc::kDepthTest);
    ctx.gl.Enable(glc::kBlend);
    ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
    ctx.gl.LineWidth(1.0f);
    upload_and_draw(ctx, ctx.line_buf, ctx.scratch_sky, glc::kLines);

    if (crack_stage >= 0 && crack_stage <= 9 && terrain_tex != 0) {
        float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
        tile_uv_bounds(static_cast<int16_t>(RN_CRACK_BASE_TILE + crack_stage), u0, v0, u1, v1);
        static constexpr int kFaces[6][4] = {
            {7, 6, 5, 4}, {0, 1, 2, 3}, {1, 0, 4, 5}, {3, 2, 6, 7}, {0, 3, 7, 4}, {2, 1, 5, 6}
        };
        auto cv = [&](int idx, float u, float v) noexcept -> BoxVertex {
            return BoxVertex{corners[idx][0], corners[idx][1], corners[idx][2], u, v, 255, 255, 255, 255, 15, 15, 0, 0};
        };
        ctx.scratch_boxes.clear();
        for (const auto& f : kFaces) {
            push_box_quad(ctx.scratch_boxes, cv(f[0], u0, v1), cv(f[1], u1, v1), cv(f[2], u1, v0), cv(f[3], u0, v0));
        }
        set_box_shader_uniforms(ctx, 1.0f, 1.0f);
        ctx.gl.ActiveTexture(glc::kTexture0);
        ctx.gl.BindTexture(glc::kTexture2D, terrain_tex);
        ctx.gl.Enable(glc::kPolygonOffsetFill);
        ctx.gl.PolygonOffset(-1.0f, -1.0f);
        ctx.gl.BlendFunc(glc::kDstColor, glc::kSrcColor);
        ctx.gl.Enable(glc::kDepthTest);
        ctx.gl.DepthMask(glc::kFalse);
        upload_and_draw(ctx, ctx.box_buf, ctx.scratch_boxes, glc::kTriangles);
        ctx.gl.DepthMask(glc::kTrue);
        ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
        ctx.gl.Disable(glc::kPolygonOffsetFill);
    }

    ctx.gl.BindVertexArray(0);
    ctx.gl.Disable(glc::kBlend);
}

} // namespace rn_internal
