#include "internal.hpp"

#include <algorithm>
#include <cmath>

namespace rn_internal {

namespace {

constexpr int kNorm[6][3] = {
    {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}
};
constexpr float kDirShade[6] = {0.5f, 1.0f, 0.8f, 0.8f, 0.6f, 0.6f};
constexpr float kAoCurve[4]  = {0.45f, 0.65f, 0.82f, 1.0f};

// Corner coordinates (0=min, 1=max) in CCW outward winding; UVs are always TL, BL, BR, TR.
constexpr uint8_t kFaceCorners[6][4][3] = {
    {{0, 0, 1}, {0, 0, 0}, {1, 0, 0}, {1, 0, 1}}, // NEG_Y
    {{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}}, // POS_Y
    {{1, 1, 0}, {1, 0, 0}, {0, 0, 0}, {0, 1, 0}}, // NEG_Z
    {{0, 1, 1}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}}, // POS_Z
    {{0, 1, 0}, {0, 0, 0}, {0, 0, 1}, {0, 1, 1}}, // NEG_X
    {{1, 1, 1}, {1, 0, 1}, {1, 0, 0}, {1, 1, 0}}, // POS_X
};

inline uint16_t to_uv16(float v) noexcept {
    return static_cast<uint16_t>(std::clamp(v, 0.0f, 1.0f) * 65535.0f + 0.5f);
}

inline uint8_t to_u8(float v) noexcept {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

inline int16_t resolve_tile(const MeshBuilder& mb, const rn_block_style& st,
                            uint8_t id, uint8_t meta, rn_face face) noexcept {
    return mb.view->resolve_tile ? mb.view->resolve_tile(id, meta, face) : st.tiles[face];
}

inline bool is_opaque_at(const MeshBuilder& mb, int x, int y, int z) noexcept {
    return (mb.styles[sample_block(*mb.view, x, y, z)].flags & RN_BF_OPAQUE) != 0;
}

inline bool should_cull_face(const MeshBuilder& mb, const rn_block_style& st,
                             uint8_t id, int x, int y, int z, rn_face f) noexcept {
    const uint8_t nb = sample_block(*mb.view, x + kNorm[f][0], y + kNorm[f][1], z + kNorm[f][2]);
    return (mb.styles[nb].flags & RN_BF_OPAQUE) != 0 || (((st.flags & RN_BF_CULL_SELF) != 0) && nb == id);
}

void get_biome_rgb(const MeshBuilder& mb, int lx, int lz, uint32_t bf,
                   rn_face face, bool is_cube, bool is_overlay,
                   uint8_t& r, uint8_t& g, uint8_t& b) noexcept {
    const rn_chunk_slice& center = mb.view->neighbors[4];
    const size_t hidx = height_idx(lx, lz);
    uint32_t rgb = 0xFFFFFFu;
    if ((bf & RN_BF_FOLIAGE_TINT) != 0) {
        rgb = center.foliage_tint ? center.foliage_tint[hidx] : 0x59AE30u;
    } else if ((bf & RN_BF_GRASS_TINT) != 0 && (is_overlay || !is_cube || face == RN_FACE_POS_Y)) {
        rgb = center.grass_tint ? center.grass_tint[hidx] : 0x79C05Au;
    }
    r = static_cast<uint8_t>((rgb >> 16) & 0xFFu);
    g = static_cast<uint8_t>((rgb >> 8) & 0xFFu);
    b = static_cast<uint8_t>(rgb & 0xFFu);
}

void push_quad(MeshBuilder& mb, uint32_t bf, const float p[4][3],
               int16_t tile, float su0, float sv0, float su1, float sv1,
               uint8_t r, uint8_t g, uint8_t b, const float ao_f[4],
               const uint8_t sky[4], const uint8_t blk[4],
               bool double_sided, bool force_cutout = false) {
    float u0, v0, u1, v1;
    tile_uv_bounds(tile, u0, v0, u1, v1);
    const float du = u1 - u0, dv = v1 - v0;
    const uint16_t u_lo = to_uv16(u0 + du * std::clamp(su0, 0.0f, 1.0f));
    const uint16_t u_hi = to_uv16(u0 + du * std::clamp(su1, 0.0f, 1.0f));
    const uint16_t v_lo = to_uv16(v0 + dv * std::clamp(sv0, 0.0f, 1.0f));
    const uint16_t v_hi = to_uv16(v0 + dv * std::clamp(sv1, 0.0f, 1.0f));
    const uint16_t qu[4] = {u_lo, u_lo, u_hi, u_hi};
    const uint16_t qv[4] = {v_lo, v_hi, v_hi, v_lo};
    const uint8_t  vf    = static_cast<uint8_t>((((bf & RN_BF_CUTOUT) || force_cutout) ? 1u : 0u) |
                                                ((bf & RN_BF_EMISSIVE) ? 2u : 0u));
    rn_vertex verts[4]{};
    for (int i = 0; i < 4; ++i) {
        verts[i] = rn_vertex{p[i][0], p[i][1], p[i][2], qu[i], qv[i],
                             r, g, b, to_u8(ao_f[i]), sky[i], blk[i], vf, 0u};
    }

    std::vector<rn_vertex>& dst = (bf & RN_BF_TRANSLUCENT) ? mb.trans : mb.solid;
    const bool flip = (ao_f[0] + ao_f[2]) < (ao_f[1] + ao_f[3]);
    static constexpr int kIdx[2][6] = {{0, 1, 2, 0, 2, 3}, {1, 2, 3, 1, 3, 0}};
    const int* tri = kIdx[flip ? 1 : 0];
    for (int i = 0; i < 6; ++i) dst.push_back(verts[tri[i]]);
    if (double_sided) {
        for (int i = 5; i >= 0; --i) dst.push_back(verts[tri[i]]);
    }
}

void compute_face_ao_light(const MeshBuilder& mb, int lx, int ly, int lz, rn_face f,
                           bool smooth_ao, float out_ao[4],
                           uint8_t out_sky[4], uint8_t out_blk[4]) noexcept {
    const int nx = kNorm[f][0], ny = kNorm[f][1], nz = kNorm[f][2];
    const float   shade    = kDirShade[f];
    const uint8_t base_sky = sample_sky_light(*mb.view, lx + nx, ly + ny, lz + nz);
    const uint8_t base_blk = sample_block_light(*mb.view, lx + nx, ly + ny, lz + nz);

    if (!smooth_ao) {
        for (int c = 0; c < 4; ++c) {
            out_ao[c] = shade; out_sky[c] = base_sky; out_blk[c] = base_blk;
        }
        return;
    }

    for (int c = 0; c < 4; ++c) {
        int t[2][3] = {{0, 0, 0}, {0, 0, 0}};
        int ti = 0;
        for (int a = 0; a < 3; ++a) {
            if (kNorm[f][a] == 0) t[ti++][a] = kFaceCorners[f][c][a] ? 1 : -1;
        }
        const int ox[3] = {lx + nx + t[0][0], lx + nx + t[1][0], lx + nx + t[0][0] + t[1][0]};
        const int oy[3] = {ly + ny + t[0][1], ly + ny + t[1][1], ly + ny + t[0][1] + t[1][1]};
        const int oz[3] = {lz + nz + t[0][2], lz + nz + t[1][2], lz + nz + t[0][2] + t[1][2]};

        const bool occ[3] = {
            is_opaque_at(mb, ox[0], oy[0], oz[0]),
            is_opaque_at(mb, ox[1], oy[1], oz[1]),
            is_opaque_at(mb, ox[2], oy[2], oz[2]),
        };
        const int lvl = (occ[0] && occ[1]) ? 0 : (3 - (occ[0] + occ[1] + occ[2]));
        out_ao[c] = shade * kAoCurve[lvl];

        int sky_sum = base_sky, blk_sum = base_blk, cnt = 1;
        for (int k = 0; k < 3; ++k) {
            if (k == 2 && occ[0] && occ[1]) continue;
            if (!occ[k]) {
                sky_sum += sample_sky_light(*mb.view, ox[k], oy[k], oz[k]);
                blk_sum += sample_block_light(*mb.view, ox[k], oy[k], oz[k]);
                ++cnt;
            }
        }
        out_sky[c] = static_cast<uint8_t>((sky_sum + cnt / 2) / cnt);
        out_blk[c] = static_cast<uint8_t>((blk_sum + cnt / 2) / cnt);
    }
}

void face_sub_uv(rn_face f, float x0, float y0, float z0, float x1, float y1, float z1,
                 float& su0, float& sv0, float& su1, float& sv1) noexcept {
    switch (f) {
    case RN_FACE_POS_Y: su0 = x0;        sv0 = z0;        su1 = x1;        sv1 = z1;        break;
    case RN_FACE_NEG_Y: su0 = x0;        sv0 = 1.0f - z1; su1 = x1;        sv1 = 1.0f - z0; break;
    case RN_FACE_POS_Z: su0 = x0;        sv0 = 1.0f - y1; su1 = x1;        sv1 = 1.0f - y0; break;
    case RN_FACE_NEG_Z: su0 = 1.0f - x1; sv0 = 1.0f - y1; su1 = 1.0f - x0; sv1 = 1.0f - y0; break;
    case RN_FACE_POS_X: su0 = 1.0f - z1; sv0 = 1.0f - y1; su1 = 1.0f - z0; sv1 = 1.0f - y0; break;
    case RN_FACE_NEG_X: su0 = z0;        sv0 = 1.0f - y1; su1 = z1;        sv1 = 1.0f - y0; break;
    }
}

void emit_box(MeshBuilder& mb, int lx, int ly, int lz,
              float x0, float y0, float z0, float x1, float y1, float z1,
              const rn_block_style& st, uint8_t id, uint8_t meta,
              uint8_t cull_mask, bool full_cube) {
    const float fx = static_cast<float>(lx), fy = static_cast<float>(ly), fz = static_cast<float>(lz);
    for (int fi = 0; fi < 6; ++fi) {
        const rn_face f = static_cast<rn_face>(fi);
        if ((cull_mask & (1u << fi)) && should_cull_face(mb, st, id, lx, ly, lz, f)) continue;
        const int16_t tile = resolve_tile(mb, st, id, meta, f);
        if (tile == RN_TEX_NONE || tile < 0) continue;

        float p[4][3];
        for (int c = 0; c < 4; ++c) {
            p[c][0] = fx + (kFaceCorners[fi][c][0] ? x1 : x0);
            p[c][1] = fy + (kFaceCorners[fi][c][1] ? y1 : y0);
            p[c][2] = fz + (kFaceCorners[fi][c][2] ? z1 : z0);
        }
        float ao[4]; uint8_t sky[4], blk[4];
        compute_face_ao_light(mb, lx, ly, lz, f, full_cube && mb.smooth, ao, sky, blk);

        float su0 = 0.0f, sv0 = 0.0f, su1 = 1.0f, sv1 = 1.0f;
        face_sub_uv(f, x0, y0, z0, x1, y1, z1, su0, sv0, su1, sv1);

        uint8_t r, g, b;
        get_biome_rgb(mb, lx, lz, st.flags, f, full_cube, false, r, g, b);
        push_quad(mb, st.flags, p, tile, su0, sv0, su1, sv1, r, g, b, ao, sky, blk, false);

        if (full_cube && mb.fancy && (st.flags & RN_BF_SIDE_OVERLAY) &&
            fi >= RN_FACE_NEG_Z && st.overlay_tile != RN_TEX_NONE && st.overlay_tile >= 0) {
            for (int c = 0; c < 4; ++c) {
                p[c][0] += static_cast<float>(kNorm[fi][0]) * 0.0005f;
                p[c][2] += static_cast<float>(kNorm[fi][2]) * 0.0005f;
            }
            get_biome_rgb(mb, lx, lz, st.flags, f, true, true, r, g, b);
            push_quad(mb, st.flags, p, st.overlay_tile, su0, sv0, su1, sv1, r, g, b, ao, sky, blk, false, true);
        }
    }
}

void emit_rot_box(MeshBuilder& mb, int lx, int ly, int lz, int dir,
                  float x0, float y0, float z0, float x1, float y1, float z1,
                  const rn_block_style& st, uint8_t id, uint8_t meta) {
    float rx0 = x0, rz0 = z0, rx1 = x1, rz1 = z1;
    switch (dir & 3) {
    case 1: rx0 = 1.0f - z1; rz0 = x0;        rx1 = 1.0f - z0; rz1 = x1;        break;
    case 2: rx0 = 1.0f - x1; rz0 = 1.0f - z1; rx1 = 1.0f - x0; rz1 = 1.0f - z0; break;
    case 3: rx0 = z0;        rz0 = 1.0f - x1; rx1 = z1;        rz1 = 1.0f - x0; break;
    default: break;
    }
    emit_box(mb, lx, ly, lz, rx0, y0, rz0, rx1, y1, rz1, st, id, meta, 0u, false);
}

void emit_dir_box(MeshBuilder& mb, int lx, int ly, int lz, int dir,
                  float d0, float d1, float w0, float w1,
                  const rn_block_style& st, uint8_t id, uint8_t meta) {
    switch (dir) {
    case 0: emit_box(mb, lx, ly, lz, w0, 1.0f - d1, w0, w1, 1.0f - d0, w1, st, id, meta, 0u, false); break;
    case 1: emit_box(mb, lx, ly, lz, w0, d0,        w0, w1, d1,        w1, st, id, meta, 0u, false); break;
    case 2: emit_box(mb, lx, ly, lz, w0, w0, 1.0f - d1, w1, w1, 1.0f - d0, st, id, meta, 0u, false); break;
    case 3: emit_box(mb, lx, ly, lz, w0, w0, d0,        w1, w1, d1,        st, id, meta, 0u, false); break;
    case 4: emit_box(mb, lx, ly, lz, 1.0f - d1, w0, w0, 1.0f - d0, w1, w1, st, id, meta, 0u, false); break;
    default:emit_box(mb, lx, ly, lz, d0,        w0, w0, d1,        w1, w1, st, id, meta, 0u, false); break;
    }
}

void emit_tilted_box(MeshBuilder& mb, int lx, int ly, int lz,
                     float bx, float by, float bz, float hw, float h,
                     float tx_off, float tz_off,
                     const rn_block_style& st, uint8_t id, uint8_t meta) {
    const int16_t tile = resolve_tile(mb, st, id, meta, RN_FACE_POS_Z);
    if (tile == RN_TEX_NONE || tile < 0) return;
    const float fx = static_cast<float>(lx), fy = static_cast<float>(ly), fz = static_cast<float>(lz);
    const uint8_t s = sample_sky_light(*mb.view, lx, ly, lz);
    const uint8_t k = sample_block_light(*mb.view, lx, ly, lz);
    const uint8_t sky[4] = {s, s, s, s}, blk[4] = {k, k, k, k};
    for (int fi = 0; fi < 6; ++fi) {
        float p[4][3];
        for (int c = 0; c < 4; ++c) {
            const bool top = (kFaceCorners[fi][c][1] != 0);
            p[c][0] = fx + bx + (kFaceCorners[fi][c][0] ? hw : -hw) + (top ? tx_off : 0.0f);
            p[c][1] = fy + by + (top ? h : 0.0f);
            p[c][2] = fz + bz + (kFaceCorners[fi][c][2] ? hw : -hw) + (top ? tz_off : 0.0f);
        }
        const float d = kDirShade[fi];
        const float ao[4] = {d, d, d, d};
        const float sv0 = (fi == RN_FACE_NEG_Y) ? 0.875f : 0.375f;
        const float sv1 = (fi == RN_FACE_POS_Y) ? 0.50f  : 1.0f;
        push_quad(mb, st.flags, p, tile, 0.4375f, sv0, 0.5625f, sv1, 255, 255, 255, ao, sky, blk, false);
    }
}

void emit_plane(MeshBuilder& mb, int lx, int ly, int lz, const float p[4][3],
                const rn_block_style& st, uint8_t id, uint8_t meta, rn_face face,
                float shade, bool dbl, bool force_cutout, uint8_t r, uint8_t g, uint8_t b) {
    const int16_t tile = resolve_tile(mb, st, id, meta, face);
    if (tile == RN_TEX_NONE || tile < 0) return;
    const uint8_t s = sample_sky_light(*mb.view, lx, ly, lz);
    const uint8_t k = sample_block_light(*mb.view, lx, ly, lz);
    const uint8_t sky[4] = {s, s, s, s}, blk[4] = {k, k, k, k};
    const float   ao[4]  = {shade, shade, shade, shade};
    push_quad(mb, st.flags, p, tile, 0.0f, 0.0f, 1.0f, 1.0f, r, g, b, ao, sky, blk, dbl, force_cutout);
}

float fluid_corner_height(const MeshBuilder& mb, int x, int y, int z, uint8_t id) noexcept {
    int cnt = 0; float sum = 0.0f;
    for (int dx = -1; dx <= 0; ++dx) {
        for (int dz = -1; dz <= 0; ++dz) {
            const int nx = x + dx, nz = z + dz;
            if (sample_block(*mb.view, nx, y + 1, nz) == id) return 1.0f;
            const uint8_t nb = sample_block(*mb.view, nx, y, nz);
            if (nb == id) {
                const uint8_t m = sample_meta(*mb.view, nx, y, nz);
                const float drop = (m >= 8) ? (1.0f / 9.0f) : (static_cast<float>((m & 7u) + 1u) / 9.0f);
                if (m >= 8 || m == 0) { sum += drop * 10.0f; cnt += 10; }
                sum += drop; ++cnt;
            } else if ((mb.styles[nb].flags & RN_BF_OPAQUE) == 0) {
                sum += 1.0f; ++cnt;
            }
        }
    }
    return (cnt > 0) ? (1.0f - sum / static_cast<float>(cnt)) : 1.0f;
}

void emit_fluid(MeshBuilder& mb, int lx, int ly, int lz,
                const rn_block_style& st, uint8_t id, uint8_t meta) {
    const float fx = static_cast<float>(lx), fy = static_cast<float>(ly), fz = static_cast<float>(lz);
    const uint8_t above = sample_block(*mb.view, lx, ly + 1, lz);
    const float h00 = (above == id) ? 1.0f : fluid_corner_height(mb, lx,     ly, lz,     id);
    const float h01 = (above == id) ? 1.0f : fluid_corner_height(mb, lx,     ly, lz + 1, id);
    const float h11 = (above == id) ? 1.0f : fluid_corner_height(mb, lx + 1, ly, lz + 1, id);
    const float h10 = (above == id) ? 1.0f : fluid_corner_height(mb, lx + 1, ly, lz,     id);

    if (above != id) {
        const float top[4][3] = {
            {fx, fy + h00, fz}, {fx, fy + h01, fz + 1.0f},
            {fx + 1.0f, fy + h11, fz + 1.0f}, {fx + 1.0f, fy + h10, fz}
        };
        emit_plane(mb, lx, ly, lz, top, st, id, meta, RN_FACE_POS_Y, 1.0f, true, false, 255, 255, 255);
    }
    if (!should_cull_face(mb, st, id, lx, ly, lz, RN_FACE_NEG_Y)) {
        const float bot[4][3] = {
            {fx, fy, fz + 1.0f}, {fx, fy, fz}, {fx + 1.0f, fy, fz}, {fx + 1.0f, fy, fz + 1.0f}
        };
        emit_plane(mb, lx, ly, lz, bot, st, id, meta, RN_FACE_NEG_Y, 0.5f, false, false, 255, 255, 255);
    }
    struct SideDef { rn_face f; float x0, z0, x1, z1, ha, hb; };
    const SideDef sides[4] = {
        {RN_FACE_NEG_Z, fx + 1.0f, fz,        fx,        fz,        h10, h00},
        {RN_FACE_POS_Z, fx,        fz + 1.0f, fx + 1.0f, fz + 1.0f, h01, h11},
        {RN_FACE_NEG_X, fx,        fz,        fx,        fz + 1.0f, h00, h01},
        {RN_FACE_POS_X, fx + 1.0f, fz + 1.0f, fx + 1.0f, fz,        h11, h10},
    };
    for (const SideDef& sd : sides) {
        const uint8_t nb = sample_block(*mb.view, lx + kNorm[sd.f][0], ly, lz + kNorm[sd.f][2]);
        if (nb == id || (mb.styles[nb].flags & RN_BF_OPAQUE)) continue;
        const float p[4][3] = {
            {sd.x0, fy + sd.ha, sd.z0}, {sd.x0, fy, sd.z0},
            {sd.x1, fy, sd.z1},         {sd.x1, fy + sd.hb, sd.z1}
        };
        emit_plane(mb, lx, ly, lz, p, st, id, meta, sd.f, kDirShade[sd.f], false, false, 255, 255, 255);
    }
}

} // namespace

void mesh_emit_block(MeshBuilder& mb, int lx, int ly, int lz, uint8_t id, uint8_t meta) {
    const rn_block_style& st = mb.styles[id];
    const float fx = static_cast<float>(lx), fy = static_cast<float>(ly), fz = static_cast<float>(lz);
    uint8_t tr = 255, tg = 255, tb = 255;
    get_biome_rgb(mb, lx, lz, st.flags, RN_FACE_POS_Y, false, false, tr, tg, tb);

    switch (st.shape) {
    case RN_SHAPE_CUBE: {
        const bool unset = (st.min_x == 0.0f && st.min_y == 0.0f && st.min_z == 0.0f &&
                            st.max_x == 0.0f && st.max_y == 0.0f && st.max_z == 0.0f);
        const float x0 = unset ? 0.0f : st.min_x, y0 = unset ? 0.0f : st.min_y, z0 = unset ? 0.0f : st.min_z;
        const float x1 = unset ? 1.0f : st.max_x, y1 = unset ? 1.0f : st.max_y, z1 = unset ? 1.0f : st.max_z;
        const bool full = (x0 <= 0.0f && y0 <= 0.0f && z0 <= 0.0f && x1 >= 1.0f && y1 >= 1.0f && z1 >= 1.0f);
        const uint8_t mask = static_cast<uint8_t>(
            ((y0 <= 0.0f) ? (1u << 0) : 0u) | ((y1 >= 1.0f) ? (1u << 1) : 0u) |
            ((z0 <= 0.0f) ? (1u << 2) : 0u) | ((z1 >= 1.0f) ? (1u << 3) : 0u) |
            ((x0 <= 0.0f) ? (1u << 4) : 0u) | ((x1 >= 1.0f) ? (1u << 5) : 0u));
        emit_box(mb, lx, ly, lz, x0, y0, z0, x1, y1, z1, st, id, meta, mask, full);
        break;
    }
    case RN_SHAPE_CROSS: {
        const float q0[4][3] = {{fx + 0.15f, fy + 1.0f, fz + 0.15f}, {fx + 0.15f, fy, fz + 0.15f},
                                {fx + 0.85f, fy, fz + 0.85f}, {fx + 0.85f, fy + 1.0f, fz + 0.85f}};
        const float q1[4][3] = {{fx + 0.15f, fy + 1.0f, fz + 0.85f}, {fx + 0.15f, fy, fz + 0.85f},
                                {fx + 0.85f, fy, fz + 0.15f}, {fx + 0.85f, fy + 1.0f, fz + 0.15f}};
        emit_plane(mb, lx, ly, lz, q0, st, id, meta, RN_FACE_POS_Z, 1.0f, true, true, tr, tg, tb);
        emit_plane(mb, lx, ly, lz, q1, st, id, meta, RN_FACE_POS_Z, 1.0f, true, true, tr, tg, tb);
        break;
    }
    case RN_SHAPE_TORCH: {
        float bx = 0.5f, by = 0.0f, bz = 0.5f, tx = 0.0f, tz = 0.0f;
        if      (meta == 1) { bx = 0.1f; by = 0.2f; tx =  0.22f; }
        else if (meta == 2) { bx = 0.9f; by = 0.2f; tx = -0.22f; }
        else if (meta == 3) { bz = 0.1f; by = 0.2f; tz =  0.22f; }
        else if (meta == 4) { bz = 0.9f; by = 0.2f; tz = -0.22f; }
        emit_tilted_box(mb, lx, ly, lz, bx, by, bz, 0.0625f, 0.625f, tx, tz, st, id, meta);
        break;
    }
    case RN_SHAPE_FIRE: {
        const float pl[4][4][3] = {
            {{fx + 0.1f, fy + 1.0f, fz + 0.1f}, {fx + 0.1f, fy, fz + 0.1f}, {fx + 0.9f, fy, fz + 0.9f}, {fx + 0.9f, fy + 1.0f, fz + 0.9f}},
            {{fx + 0.1f, fy + 1.0f, fz + 0.9f}, {fx + 0.1f, fy, fz + 0.9f}, {fx + 0.9f, fy, fz + 0.1f}, {fx + 0.9f, fy + 1.0f, fz + 0.1f}},
            {{fx + 0.3f, fy + 1.0f, fz},        {fx,        fy, fz},        {fx,        fy, fz + 1.0f}, {fx + 0.3f, fy + 1.0f, fz + 1.0f}},
            {{fx + 0.7f, fy + 1.0f, fz + 1.0f}, {fx + 1.0f, fy, fz + 1.0f}, {fx + 1.0f, fy, fz},        {fx + 0.7f, fy + 1.0f, fz}},
        };
        for (int i = 0; i < 4; ++i) emit_plane(mb, lx, ly, lz, pl[i], st, id, meta, RN_FACE_POS_Z, 1.0f, true, true, 255, 255, 255);
        break;
    }
    case RN_SHAPE_FLUID:
        emit_fluid(mb, lx, ly, lz, st, id, meta);
        break;
    case RN_SHAPE_WIRE: {
        const float y = fy + 0.015625f;
        const float q[4][3] = {{fx, y, fz}, {fx, y, fz + 1.0f}, {fx + 1.0f, y, fz + 1.0f}, {fx + 1.0f, y, fz}};
        const uint8_t pwr = meta & 0x0Fu;
        emit_plane(mb, lx, ly, lz, q, st, id, meta, RN_FACE_POS_Y, 1.0f, false, true,
                   static_cast<uint8_t>((pwr == 0) ? 77u : (77u + pwr * 11u)), 0u, 0u);
        break;
    }
    case RN_SHAPE_CROPS: {
        const float pl[4][4][3] = {
            {{fx + 0.25f, fy + 1.0f, fz},        {fx + 0.25f, fy, fz},        {fx + 0.25f, fy, fz + 1.0f}, {fx + 0.25f, fy + 1.0f, fz + 1.0f}},
            {{fx + 0.75f, fy + 1.0f, fz},        {fx + 0.75f, fy, fz},        {fx + 0.75f, fy, fz + 1.0f}, {fx + 0.75f, fy + 1.0f, fz + 1.0f}},
            {{fx,        fy + 1.0f, fz + 0.25f}, {fx,        fy, fz + 0.25f}, {fx + 1.0f, fy, fz + 0.25f}, {fx + 1.0f, fy + 1.0f, fz + 0.25f}},
            {{fx,        fy + 1.0f, fz + 0.75f}, {fx,        fy, fz + 0.75f}, {fx + 1.0f, fy, fz + 0.75f}, {fx + 1.0f, fy + 1.0f, fz + 0.75f}},
        };
        for (int i = 0; i < 4; ++i) emit_plane(mb, lx, ly, lz, pl[i], st, id, meta, RN_FACE_POS_Z, 1.0f, true, true, 255, 255, 255);
        break;
    }
    case RN_SHAPE_DOOR:
        emit_rot_box(mb, lx, ly, lz, ((meta & 3u) + ((meta & 4u) ? 1 : 0)) & 3,
                     0.0f, 0.0f, 0.0f, 0.1875f, 1.0f, 1.0f, st, id, meta);
        break;
    case RN_SHAPE_LADDER: {
        float q[4][3] = {{fx, fy + 1.0f, fz + 0.95f}, {fx, fy, fz + 0.95f},
                         {fx + 1.0f, fy, fz + 0.95f}, {fx + 1.0f, fy + 1.0f, fz + 0.95f}};
        if      (meta == 3) { for (int c = 0; c < 4; ++c) q[c][2] = fz + 0.05f; }
        else if (meta == 4) { q[0][0]=q[1][0]=q[2][0]=q[3][0]=fx+0.95f; q[0][2]=q[1][2]=fz; q[2][2]=q[3][2]=fz+1.0f; }
        else if (meta == 5) { q[0][0]=q[1][0]=q[2][0]=q[3][0]=fx+0.05f; q[0][2]=q[1][2]=fz; q[2][2]=q[3][2]=fz+1.0f; }
        emit_plane(mb, lx, ly, lz, q, st, id, meta, RN_FACE_POS_Z, 0.8f, true, true, 255, 255, 255);
        break;
    }
    case RN_SHAPE_RAIL: {
        const float y = fy + 0.0625f;
        const float base[4][3] = {
            {fx,        y + ((meta == 3 || meta == 4) ? 1.0f : 0.0f), fz},
            {fx,        y + ((meta == 3 || meta == 5) ? 1.0f : 0.0f), fz + 1.0f},
            {fx + 1.0f, y + ((meta == 2 || meta == 5) ? 1.0f : 0.0f), fz + 1.0f},
            {fx + 1.0f, y + ((meta == 2 || meta == 4) ? 1.0f : 0.0f), fz},
        };
        int rot = 0;
        if (meta == 1 || meta == 2 || meta == 3 || meta == 9) rot = 1;
        else if (meta == 8) rot = 2;
        else if (meta == 7) rot = 3;
        float q[4][3]{};
        for (int c = 0; c < 4; ++c) {
            const int src = (c + rot) & 3;
            q[c][0] = base[src][0]; q[c][1] = base[src][1]; q[c][2] = base[src][2];
        }
        emit_plane(mb, lx, ly, lz, q, st, id, meta, RN_FACE_POS_Y, 1.0f, true, true, 255, 255, 255);
        break;
    }
    case RN_SHAPE_STAIRS: {
        static constexpr int kStairDir[4] = {0, 2, 1, 3};
        emit_box(mb, lx, ly, lz, 0.0f, 0.0f, 0.0f, 1.0f, 0.5f, 1.0f, st, id, meta, 0u, false);
        emit_rot_box(mb, lx, ly, lz, kStairDir[meta & 3], 0.5f, 0.5f, 0.0f, 1.0f, 1.0f, 1.0f, st, id, meta);
        break;
    }
    case RN_SHAPE_FENCE: {
        emit_box(mb, lx, ly, lz, 0.375f, 0.0f, 0.375f, 0.625f, 1.0f, 0.625f, st, id, meta, 0u, false);
        // Rotated dirs: 0=-X, 1=-Z, 2=+X, 3=+Z (matching emit_rot_box around Y)
        static constexpr int kDirs[4][2] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}};
        for (int d = 0; d < 4; ++d) {
            const uint8_t nb = sample_block(*mb.view, lx + kDirs[d][0], ly, lz + kDirs[d][1]);
            if (mb.styles[nb].shape == RN_SHAPE_FENCE) {
                emit_rot_box(mb, lx, ly, lz, d, 0.0f, 0.375f, 0.4375f, 0.5f, 0.5625f, 0.5625f, st, id, meta);
                emit_rot_box(mb, lx, ly, lz, d, 0.0f, 0.75f,  0.4375f, 0.5f, 0.9375f, 0.5625f, st, id, meta);
            }
        }
        break;
    }
    case RN_SHAPE_LEVER:
        emit_box(mb, lx, ly, lz, 0.3125f, 0.0f, 0.25f, 0.6875f, 0.1875f, 0.75f, st, id, meta, 0u, false);
        emit_tilted_box(mb, lx, ly, lz, 0.5f, 0.125f, 0.5f, 0.0625f, 0.5f,
                        (meta & 8u) ? 0.25f : -0.25f, 0.0f, st, id, meta);
        break;
    case RN_SHAPE_CACTUS:
        emit_box(mb, lx, ly, lz, 0.0625f, 0.0f, 0.0625f, 0.9375f, 1.0f, 0.9375f, st, id, meta, 0x03u, false);
        break;
    case RN_SHAPE_BED:
        emit_box(mb, lx, ly, lz, 0.0f, 0.0f, 0.0f, 1.0f, 0.5625f, 1.0f, st, id, meta, 0u, false);
        break;
    case RN_SHAPE_REPEATER: {
        const int dir = meta & 3;
        const float off = static_cast<float>((meta >> 2) & 3) * 0.125f;
        emit_box(mb, lx, ly, lz, 0.0f, 0.0f, 0.0f, 1.0f, 0.125f, 1.0f, st, id, meta, 0u, false);
        emit_rot_box(mb, lx, ly, lz, dir, 0.4375f, 0.125f, 0.125f,       0.5625f, 0.4375f, 0.25f,       st, id, meta);
        emit_rot_box(mb, lx, ly, lz, dir, 0.4375f, 0.125f, 0.375f + off, 0.5625f, 0.4375f, 0.5f + off, st, id, meta);
        break;
    }
    case RN_SHAPE_PISTON_BASE: {
        const int dir = (meta & 7) % 6;
        if (meta & 8u) emit_dir_box(mb, lx, ly, lz, dir, 0.0f, 0.75f, 0.0f, 1.0f, st, id, meta);
        else           emit_box(mb, lx, ly, lz, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, st, id, meta, 0x3Fu, true);
        break;
    }
    case RN_SHAPE_PISTON_HEAD: {
        const int dir = (meta & 7) % 6;
        emit_dir_box(mb, lx, ly, lz, dir, 0.75f, 1.0f, 0.0f,   1.0f,   st, id, meta);
        emit_dir_box(mb, lx, ly, lz, dir, 0.0f,  0.75f, 0.375f, 0.625f, st, id, meta);
        break;
    }
    default: break;
    }
}

} // namespace rn_internal
