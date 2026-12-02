#include "internal.hpp"

#include <cstdlib>
#include <cstring>

namespace rn_internal {

namespace {

inline int floor_div16(int v) noexcept {
    return (v >= 0) ? (v >> 4) : -(((-v - 1) >> 4) + 1);
}

inline const rn_chunk_slice* resolve_slice(const rn_chunk_view& view, int x, int y, int z,
                                           size_t& out_bidx) noexcept {
    if (y < 0 || y >= RN_CHUNK_HEIGHT) {
        return nullptr;
    }
    const int dx = floor_div16(x);
    const int dz = floor_div16(z);
    if (dx < -1 || dx > 1 || dz < -1 || dz > 1) {
        return nullptr;
    }
    const rn_chunk_slice& sl = view.neighbors[(dz + 1) * 3 + (dx + 1)];
    if (!sl.blocks) {
        return nullptr;
    }
    const int lx = x - dx * RN_CHUNK_WIDTH;
    const int lz = z - dz * RN_CHUNK_DEPTH;
    out_bidx = block_idx(lx, y, lz);
    return &sl;
}

} // namespace

uint8_t sample_block(const rn_chunk_view& view, int x, int y, int z) noexcept {
    size_t bidx = 0;
    const rn_chunk_slice* sl = resolve_slice(view, x, y, z, bidx);
    return sl ? sl->blocks[bidx] : 0u;
}

uint8_t sample_meta(const rn_chunk_view& view, int x, int y, int z) noexcept {
    size_t bidx = 0;
    const rn_chunk_slice* sl = resolve_slice(view, x, y, z, bidx);
    return (sl && sl->metadata) ? nibble_get_fast(sl->metadata, bidx) : 0u;
}

uint8_t sample_sky_light(const rn_chunk_view& view, int x, int y, int z) noexcept {
    if (y < 0) {
        return 0u;
    }
    if (y >= RN_CHUNK_HEIGHT) {
        return 15u;
    }
    size_t bidx = 0;
    const rn_chunk_slice* sl = resolve_slice(view, x, y, z, bidx);
    return (sl && sl->sky_light) ? nibble_get_fast(sl->sky_light, bidx) : 15u;
}

uint8_t sample_block_light(const rn_chunk_view& view, int x, int y, int z) noexcept {
    size_t bidx = 0;
    const rn_chunk_slice* sl = resolve_slice(view, x, y, z, bidx);
    return (sl && sl->block_light) ? nibble_get_fast(sl->block_light, bidx) : 0u;
}

bool build_chunk_mesh(const rn_block_style* styles, const rn_chunk_view* view,
                      bool smooth, bool fancy, rn_mesh* out) {
    if (!out) {
        return false;
    }
    *out = rn_mesh{};

    if (!styles || !view || !view->neighbors[4].blocks) {
        set_error("%s", "build_chunk_mesh: invalid styles, view, or missing center chunk");
        return false;
    }

    const rn_chunk_slice& center = view->neighbors[4];
    MeshBuilder mb{};
    mb.styles = styles;
    mb.view   = view;
    mb.smooth = smooth;
    mb.fancy  = fancy;
    mb.solid.reserve(4096);
    mb.trans.reserve(512);

    for (int x = 0; x < RN_CHUNK_WIDTH; ++x) {
        for (int z = 0; z < RN_CHUNK_DEPTH; ++z) {
            for (int y = 0; y < RN_CHUNK_HEIGHT; ++y) {
                const size_t  bidx = block_idx(x, y, z);
                const uint8_t id   = center.blocks[bidx];
                if (id == 0 || styles[id].shape == RN_SHAPE_NONE) {
                    continue;
                }
                const uint8_t meta = center.metadata ? nibble_get_fast(center.metadata, bidx) : 0u;
                mesh_emit_block(mb, x, y, z, id, meta);
            }
        }
    }

    if (!mb.solid.empty()) {
        const size_t bytes = mb.solid.size() * sizeof(rn_vertex);
        out->solid_verts = static_cast<rn_vertex*>(std::malloc(bytes));
        if (!out->solid_verts) {
            set_error("%s", "build_chunk_mesh: out of memory allocating solid_verts");
            return false;
        }
        std::memcpy(out->solid_verts, mb.solid.data(), bytes);
        out->solid_count = mb.solid.size();
    }

    if (!mb.trans.empty()) {
        const size_t bytes = mb.trans.size() * sizeof(rn_vertex);
        out->trans_verts = static_cast<rn_vertex*>(std::malloc(bytes));
        if (!out->trans_verts) {
            std::free(out->solid_verts);
            *out = rn_mesh{};
            set_error("%s", "build_chunk_mesh: out of memory allocating trans_verts");
            return false;
        }
        std::memcpy(out->trans_verts, mb.trans.data(), bytes);
        out->trans_count = mb.trans.size();
    }

    return true;
}

void free_chunk_mesh(rn_mesh* mesh) noexcept {
    if (!mesh) {
        return;
    }
    std::free(mesh->solid_verts);
    std::free(mesh->trans_verts);
    *mesh = rn_mesh{};
}

} // namespace rn_internal
