#include "renderer.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #cond); \
            std::abort();                                                      \
        }                                                                      \
    } while (0)

namespace {

inline size_t test_bidx(int x, int y, int z) noexcept {
    return static_cast<size_t>((x * RN_CHUNK_DEPTH + z) * RN_CHUNK_HEIGHT + y);
}

inline size_t test_hidx(int x, int z) noexcept {
    return static_cast<size_t>(z * RN_CHUNK_WIDTH + x);
}

struct ChunkBuf {
    std::vector<uint8_t>  blocks;
    std::vector<uint8_t>  meta;
    std::vector<uint8_t>  sky;
    std::vector<uint8_t>  blk;
    std::vector<uint32_t> grass;
    std::vector<uint32_t> foliage;

    ChunkBuf()
        : blocks(RN_CHUNK_BLOCKS_SIZE, 0u),
          meta(RN_CHUNK_NIBBLE_SIZE, 0u),
          sky(RN_CHUNK_NIBBLE_SIZE, 0xFFu),
          blk(RN_CHUNK_NIBBLE_SIZE, 0u),
          grass(RN_CHUNK_AREA, 0x79C05Au),
          foliage(RN_CHUNK_AREA, 0x59AE30u) {}

    void set_block(int x, int y, int z, uint8_t id, uint8_t m = 0) {
        const size_t idx = test_bidx(x, y, z);
        blocks[idx] = id;
        const size_t byte_i = idx >> 1;
        if (idx & 1u) {
            meta[byte_i] = static_cast<uint8_t>((meta[byte_i] & 0x0Fu) | ((m & 0x0Fu) << 4));
        } else {
            meta[byte_i] = static_cast<uint8_t>((meta[byte_i] & 0xF0u) | (m & 0x0Fu));
        }
    }

    rn_chunk_slice slice() const noexcept {
        return rn_chunk_slice{
            blocks.data(), meta.data(), sky.data(), blk.data(), grass.data(), foliage.data()
        };
    }
};

std::vector<rn_block_style> make_base_styles() {
    std::vector<rn_block_style> s(RN_BLOCK_STYLE_COUNT);
    for (auto& st : s) {
        st.shape        = RN_SHAPE_NONE;
        st.flags        = RN_BF_NONE;
        st.overlay_tile = RN_TEX_NONE;
        for (int f = 0; f < 6; ++f) {
            st.tiles[f] = RN_TEX_NONE;
        }
    }
    // 1: Stone (opaque cube)
    s[1] = rn_block_style{RN_SHAPE_CUBE, RN_BF_OPAQUE, {1, 1, 1, 1, 1, 1}, RN_TEX_NONE, 0, 0, 0, 1, 1, 1};
    // 2: Grass (opaque + grass tint + side overlay)
    s[2] = rn_block_style{RN_SHAPE_CUBE, RN_BF_OPAQUE | RN_BF_GRASS_TINT | RN_BF_SIDE_OVERLAY,
                          {2, 0, 3, 3, 3, 3}, 38, 0, 0, 0, 1, 1, 1};
    // 8: Water (translucent + self-cull cube for cube test, fluid style on ID 9)
    s[8] = rn_block_style{RN_SHAPE_CUBE, RN_BF_TRANSLUCENT | RN_BF_CULL_SELF,
                          {205, 205, 205, 205, 205, 205}, RN_TEX_NONE, 0, 0, 0, 1, 1, 1};
    return s;
}

rn_chunk_view make_view(const ChunkBuf& center) {
    rn_chunk_view v{};
    v.neighbors[4] = center.slice();
    return v;
}

void test_single_and_cube() {
    const auto styles = make_base_styles();
    ChunkBuf c;
    c.set_block(8, 64, 8, 1);
    const rn_chunk_view v = make_view(c);

    rn_mesh mesh{};
    CHECK(rn_build_chunk(styles.data(), &v, true, true, &mesh));
    CHECK(mesh.solid_count == 36);
    CHECK(mesh.trans_count == 0);
    rn_free_mesh(&mesh);
    CHECK(mesh.solid_verts == nullptr && mesh.solid_count == 0);

    // 2x2x2 stone cube -> 24 exterior faces * 6 = 144 verts
    ChunkBuf c2;
    for (int x = 4; x < 6; ++x) {
        for (int y = 64; y < 66; ++y) {
            for (int z = 4; z < 6; ++z) {
                c2.set_block(x, y, z, 1);
            }
        }
    }
    const rn_chunk_view v2 = make_view(c2);
    CHECK(rn_build_chunk(styles.data(), &v2, true, true, &mesh));
    CHECK(mesh.solid_count == 144);
    CHECK(mesh.trans_count == 0);
    rn_free_mesh(&mesh);
}

void test_chunk_boundary_culling() {
    const auto styles = make_base_styles();
    ChunkBuf center, east;
    center.set_block(15, 64, 8, 1);
    east.set_block(0, 64, 8, 1);

    rn_chunk_view v = make_view(center);
    v.neighbors[5] = east.slice(); // dx = +1, dz = 0 -> (0+1)*3 + (1+1) = 5

    rn_mesh mesh{};
    CHECK(rn_build_chunk(styles.data(), &v, false, false, &mesh));
    CHECK(mesh.solid_count == 30);
    CHECK(mesh.trans_count == 0);
    rn_free_mesh(&mesh);
}

void test_smooth_ao() {
    const auto styles = make_base_styles();
    ChunkBuf c;
    c.set_block(1, 1, 1, 1); // Target block, top face at y = 2
    c.set_block(0, 2, 1, 1); // Wall -X on level 2
    c.set_block(1, 2, 0, 1); // Wall -Z on level 2
    const rn_chunk_view v = make_view(c);

    rn_mesh smooth_mesh{}, flat_mesh{};
    CHECK(rn_build_chunk(styles.data(), &v, true, true, &smooth_mesh));
    CHECK(rn_build_chunk(styles.data(), &v, false, true, &flat_mesh));

    auto min_ao_on_top_face = [](const rn_mesh& m) -> uint8_t {
        uint8_t min_ao = 255;
        for (size_t i = 0; i + 2 < m.solid_count; i += 3) {
            bool is_target_top = true;
            for (size_t k = 0; k < 3; ++k) {
                const rn_vertex& vt = m.solid_verts[i + k];
                if (std::fabs(vt.y - 2.0f) > 1e-4f || vt.x < 0.999f || vt.z < 0.999f) {
                    is_target_top = false;
                    break;
                }
            }
            if (!is_target_top) continue;
            for (size_t k = 0; k < 3; ++k) {
                const rn_vertex& vt = m.solid_verts[i + k];
                if (std::fabs(vt.x - 1.0f) < 1e-4f && std::fabs(vt.z - 1.0f) < 1e-4f) {
                    if (vt.ao < min_ao) {
                        min_ao = vt.ao;
                    }
                }
            }
        }
        return min_ao;
    };

    const uint8_t ao_smooth = min_ao_on_top_face(smooth_mesh);
    const uint8_t ao_flat   = min_ao_on_top_face(flat_mesh);
    CHECK(ao_flat == 255);
    CHECK(ao_smooth < ao_flat);

    rn_free_mesh(&smooth_mesh);
    rn_free_mesh(&flat_mesh);
}

void test_translucent_self_cull() {
    const auto styles = make_base_styles();
    ChunkBuf c;
    c.set_block(4, 64, 4, 8);
    c.set_block(5, 64, 4, 8);
    const rn_chunk_view v = make_view(c);

    rn_mesh mesh{};
    CHECK(rn_build_chunk(styles.data(), &v, true, true, &mesh));
    CHECK(mesh.solid_count == 0);
    CHECK(mesh.trans_count == 60);
    rn_free_mesh(&mesh);
}

void test_all_18_shapes() {
    auto styles = make_base_styles();
    for (int sh = RN_SHAPE_CUBE; sh <= RN_SHAPE_PISTON_HEAD; ++sh) {
        const uint8_t id = static_cast<uint8_t>(20 + sh);
        styles[id] = rn_block_style{
            static_cast<rn_shape>(sh),
            static_cast<uint32_t>((sh == RN_SHAPE_FLUID) ? (RN_BF_TRANSLUCENT | RN_BF_LIQUID) : RN_BF_CUTOUT),
            {4, 4, 4, 4, 4, 4},
            RN_TEX_NONE, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f
        };

        ChunkBuf c;
        c.set_block(7, 64, 7, id, static_cast<uint8_t>(sh & 7));
        const rn_chunk_view v = make_view(c);

        rn_mesh mesh{};
        CHECK(rn_build_chunk(styles.data(), &v, true, true, &mesh));
        CHECK(mesh.solid_count + mesh.trans_count > 0);
        CHECK((mesh.solid_count % 3) == 0);
        CHECK((mesh.trans_count % 3) == 0);

        auto check_verts = [](const rn_vertex* verts, size_t count) {
            for (size_t i = 0; i < count; ++i) {
                CHECK(std::isfinite(verts[i].x));
                CHECK(std::isfinite(verts[i].y));
                CHECK(std::isfinite(verts[i].z));
                CHECK(verts[i].x >= -1.0f && verts[i].x <= 17.0f);
                CHECK(verts[i].y >= -1.0f && verts[i].y <= 129.0f);
                CHECK(verts[i].z >= -1.0f && verts[i].z <= 17.0f);
            }
        };
        check_verts(mesh.solid_verts, mesh.solid_count);
        check_verts(mesh.trans_verts, mesh.trans_count);
        rn_free_mesh(&mesh);
    }
}

void test_biome_tint_and_fancy_overlay() {
    const auto styles = make_base_styles();
    ChunkBuf c;
    c.set_block(8, 64, 8, 2);
    c.grass[test_hidx(8, 8)] = 0x33AA44u;
    const rn_chunk_view v = make_view(c);

    rn_mesh fast_mesh{}, fancy_mesh{};
    CHECK(rn_build_chunk(styles.data(), &v, false, false, &fast_mesh));
    CHECK(rn_build_chunk(styles.data(), &v, false, true, &fancy_mesh));

    CHECK(fast_mesh.solid_count == 36);
    CHECK(fancy_mesh.solid_count == 60);
    CHECK(fancy_mesh.solid_count > fast_mesh.solid_count);

    int tinted_count = 0;
    for (size_t i = 0; i < fancy_mesh.solid_count; ++i) {
        const rn_vertex& vt = fancy_mesh.solid_verts[i];
        if (vt.r == 0x33u && vt.g == 0xAAu && vt.b == 0x44u) {
            ++tinted_count;
        }
    }
    CHECK(tinted_count == 30); // 6 top face + 24 side overlay verts

    rn_free_mesh(&fast_mesh);
    rn_free_mesh(&fancy_mesh);
}

void test_fence_b173_parity() {
    auto styles = make_base_styles();
    styles[85] = rn_block_style{RN_SHAPE_FENCE, RN_BF_NONE, {4, 4, 4, 4, 4, 4}, RN_TEX_NONE, 0, 0, 0, 1, 1, 1};
    ChunkBuf center, east;
    center.set_block(15, 64, 8, 85);
    east.set_block(0, 64, 8, 1);

    rn_chunk_view v = make_view(center);
    v.neighbors[5] = east.slice();

    rn_mesh mesh{};
    CHECK(rn_build_chunk(styles.data(), &v, false, false, &mesh));
    CHECK(mesh.solid_count == 36);
    rn_free_mesh(&mesh);

    center.set_block(14, 64, 8, 85);
    CHECK(rn_build_chunk(styles.data(), &v, false, false, &mesh));
    CHECK(mesh.solid_count > 72);
    rn_free_mesh(&mesh);
}

void test_torch_flame_uv() {
    auto styles = make_base_styles();
    styles[50] = rn_block_style{
        RN_SHAPE_TORCH, RN_BF_CUTOUT | RN_BF_EMISSIVE, {80, 80, 80, 80, 80, 80}, RN_TEX_NONE, 0, 0, 0, 1, 1, 1
    };
    ChunkBuf c;
    c.set_block(8, 0, 8, 50, 0);
    const rn_chunk_view v = make_view(c);

    rn_mesh mesh{};
    CHECK(rn_build_chunk(styles.data(), &v, false, false, &mesh));
    CHECK(mesh.solid_count == 36);

    uint16_t top_vmin = 65535, top_vmax = 0, side_vmin = 65535, side_vmax = 0;
    bool found_top = false, found_side = false;
    for (size_t i = 0; i + 2 < mesh.solid_count; i += 3) {
        bool all_top = true, has_bot = false, has_top = false;
        uint16_t vmin = 65535, vmax = 0;
        for (size_t k = 0; k < 3; ++k) {
            const rn_vertex& vt = mesh.solid_verts[i + k];
            if (std::fabs(vt.y - 0.625f) >= 1e-4f) all_top = false;
            if (vt.y < 0.1f) has_bot = true;
            if (vt.y > 0.5f) has_top = true;
            if (vt.v < vmin) vmin = vt.v;
            if (vt.v > vmax) vmax = vt.v;
        }
        if (all_top) {
            found_top = true;
            if (vmin < top_vmin) top_vmin = vmin;
            if (vmax > top_vmax) top_vmax = vmax;
        } else if (has_bot && has_top) {
            found_side = true;
            if (vmin < side_vmin) side_vmin = vmin;
            if (vmax > side_vmax) side_vmax = vmax;
        }
    }
    CHECK(found_top && found_side);
    const uint32_t top_span = static_cast<uint32_t>(top_vmax - top_vmin);
    const uint32_t side_span = static_cast<uint32_t>(side_vmax - side_vmin);
    CHECK(top_span > 0 && side_span > 0 && top_span * 2u < side_span);
    rn_free_mesh(&mesh);
}

void test_invalid_inputs() {
    const auto styles = make_base_styles();
    rn_chunk_view empty_view{};
    rn_mesh mesh{};
    CHECK(!rn_build_chunk(nullptr, &empty_view, true, true, &mesh));
    CHECK(!rn_build_chunk(styles.data(), nullptr, true, true, &mesh));
    CHECK(!rn_build_chunk(styles.data(), &empty_view, true, true, &mesh));
    CHECK(!rn_build_chunk(styles.data(), &empty_view, true, true, nullptr));
    rn_free_mesh(nullptr);
}

} // namespace

int main() {
    test_single_and_cube();
    test_chunk_boundary_culling();
    test_smooth_ao();
    test_translucent_self_cull();
    test_all_18_shapes();
    test_biome_tint_and_fancy_overlay();
    test_fence_b173_parity();
    test_torch_flame_uv();
    test_invalid_inputs();
    std::printf("test_mesher: all tests passed!\n");
    return 0;
}
