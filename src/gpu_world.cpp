#include "internal.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace rn_internal {

namespace {

void destroy_gpu_chunk(rn_ctx& ctx, GpuChunk& c) noexcept {
    if (c.solid_vao != 0) ctx.gl.DeleteVertexArrays(1, &c.solid_vao);
    if (c.solid_vbo != 0) ctx.gl.DeleteBuffers(1, &c.solid_vbo);
    if (c.trans_vao != 0) ctx.gl.DeleteVertexArrays(1, &c.trans_vao);
    if (c.trans_vbo != 0) ctx.gl.DeleteBuffers(1, &c.trans_vbo);
    ctx.chunk_vram_bytes = (ctx.chunk_vram_bytes >= c.vram_bytes)
                         ? (ctx.chunk_vram_bytes - c.vram_bytes) : 0;
    c = GpuChunk{};
}

bool upload_mesh_stream(rn_ctx& ctx, const rn_vertex* verts, size_t count,
                        GLuint& out_vao, GLuint& out_vbo, GLsizei& out_count,
                        size_t& out_bytes) noexcept {
    out_vao = 0;
    out_vbo = 0;
    out_count = 0;
    out_bytes = 0;
    if (count == 0) {
        return true;
    }
    if (!verts) {
        set_error("%s", "Chunk mesh vertex pointer is NULL with non-zero count");
        return false;
    }

    ctx.gl.GenVertexArrays(1, &out_vao);
    ctx.gl.GenBuffers(1, &out_vbo);
    if (out_vao == 0 || out_vbo == 0) {
        if (out_vao != 0) { ctx.gl.DeleteVertexArrays(1, &out_vao); out_vao = 0; }
        if (out_vbo != 0) { ctx.gl.DeleteBuffers(1, &out_vbo); out_vbo = 0; }
        set_error("%s", "Failed to generate VAO/VBO for chunk mesh");
        return false;
    }

    const size_t bytes = count * sizeof(rn_vertex);
    ctx.gl.BindVertexArray(out_vao);
    ctx.gl.BindBuffer(glc::kArrayBuffer, out_vbo);
    ctx.gl.BufferData(glc::kArrayBuffer, static_cast<GLsizeiptr>(bytes), verts, glc::kStaticDraw);

    constexpr GLsizei kStride = static_cast<GLsizei>(sizeof(rn_vertex));
    ctx.gl.EnableVertexAttribArray(0);
    ctx.gl.VertexAttribPointer(0, 3, glc::kFloat, glc::kFalse, kStride,
                               reinterpret_cast<const void*>(offsetof(rn_vertex, x)));
    ctx.gl.EnableVertexAttribArray(1);
    ctx.gl.VertexAttribPointer(1, 2, glc::kUnsignedShort, glc::kTrue, kStride,
                               reinterpret_cast<const void*>(offsetof(rn_vertex, u)));
    ctx.gl.EnableVertexAttribArray(2);
    ctx.gl.VertexAttribPointer(2, 4, glc::kUnsignedByte, glc::kTrue, kStride,
                               reinterpret_cast<const void*>(offsetof(rn_vertex, r)));
    ctx.gl.EnableVertexAttribArray(3);
    ctx.gl.VertexAttribIPointer(3, 4, glc::kUnsignedByte, kStride,
                                reinterpret_cast<const void*>(offsetof(rn_vertex, sky)));

    ctx.gl.BindVertexArray(0);
    ctx.gl.BindBuffer(glc::kArrayBuffer, 0);

    out_count = static_cast<GLsizei>(count);
    out_bytes = bytes;
    return true;
}

struct VisibleChunk {
    const GpuChunk* chunk;
    float           dist_sq;
    float           rel_x;
    float           rel_y;
    float           rel_z;
};

} // namespace

bool upload_chunk(rn_ctx& ctx, int32_t cx, int32_t cz, const rn_mesh* mesh) {
    drop_chunk(ctx, cx, cz);
    if (!mesh || (mesh->solid_count == 0 && mesh->trans_count == 0)) {
        return true;
    }

    GpuChunk gc{};
    gc.cx = cx;
    gc.cz = cz;
    size_t solid_bytes = 0;
    size_t trans_bytes = 0;

    if (!upload_mesh_stream(ctx, mesh->solid_verts, mesh->solid_count,
                            gc.solid_vao, gc.solid_vbo, gc.solid_count, solid_bytes) ||
        !upload_mesh_stream(ctx, mesh->trans_verts, mesh->trans_count,
                            gc.trans_vao, gc.trans_vbo, gc.trans_count, trans_bytes)) {
        destroy_gpu_chunk(ctx, gc);
        return false;
    }

    gc.vram_bytes = solid_bytes + trans_bytes;
    ctx.chunk_vram_bytes += gc.vram_bytes;
    ctx.chunks.emplace(chunk_key(cx, cz), gc);
    return true;
}

void drop_chunk(rn_ctx& ctx, int32_t cx, int32_t cz) {
    const auto it = ctx.chunks.find(chunk_key(cx, cz));
    if (it == ctx.chunks.end()) {
        return;
    }
    destroy_gpu_chunk(ctx, it->second);
    ctx.chunks.erase(it);
}

void clear_chunks(rn_ctx& ctx) {
    for (auto& kv : ctx.chunks) {
        destroy_gpu_chunk(ctx, kv.second);
    }
    ctx.chunks.clear();
    ctx.chunk_vram_bytes = 0;
}

void draw_world(rn_ctx& ctx, rn_tex terrain_tex) {
    if (!ctx.in_frame || terrain_tex == 0 || ctx.chunks.empty()) {
        return;
    }

    std::vector<VisibleChunk> visible;
    visible.reserve(ctx.chunks.size());

    for (const auto& kv : ctx.chunks) {
        const GpuChunk& gc = kv.second;
        const double rel_x = static_cast<double>(gc.cx) * static_cast<double>(RN_CHUNK_WIDTH) - ctx.cam.x;
        const double rel_y = -ctx.cam.y;
        const double rel_z = static_cast<double>(gc.cz) * static_cast<double>(RN_CHUNK_DEPTH) - ctx.cam.z;
        const float min_x = static_cast<float>(rel_x);
        const float min_y = static_cast<float>(rel_y);
        const float min_z = static_cast<float>(rel_z);
        if (!frustum_intersects_aabb(ctx.frustum, min_x, min_y, min_z,
                                     min_x + static_cast<float>(RN_CHUNK_WIDTH),
                                     min_y + static_cast<float>(RN_CHUNK_HEIGHT),
                                     min_z + static_cast<float>(RN_CHUNK_DEPTH))) {
            ++ctx.cur_stats.chunks_culled;
            continue;
        }
        const double dx = rel_x + 8.0;
        const double dz = rel_z + 8.0;
        visible.push_back(VisibleChunk{&gc, static_cast<float>(dx * dx + dz * dz),
                                       min_x, min_y, min_z});
    }

    if (visible.empty()) {
        return;
    }
    ctx.cur_stats.chunks_drawn += static_cast<uint32_t>(visible.size());

    float fog_start = ctx.opt.fog_start;
    float fog_end = ctx.opt.fog_end;
    if (ctx.env.submersion == RN_SUBMERGE_WATER) {
        fog_start = 0.0f;
        fog_end = std::min(fog_end, 24.0f);
    } else if (ctx.env.submersion == RN_SUBMERGE_LAVA) {
        fog_start = 0.0f;
        fog_end = std::min(fog_end, 6.0f);
    }

    ctx.gl.UseProgram(ctx.world_sh.prog);
    ctx.gl.ActiveTexture(glc::kTexture0);
    ctx.gl.BindTexture(glc::kTexture2D, terrain_tex);
    ctx.gl.Uniform1i(ctx.world_sh.u_tex, 0);
    ctx.gl.UniformMatrix4fv(ctx.world_sh.u_vp, 1, glc::kFalse, ctx.vp.m);
    ctx.gl.Uniform1f(ctx.world_sh.u_sky_brightness, ctx.env.sky_brightness);
    ctx.gl.Uniform3f(ctx.world_sh.u_fog_color, ctx.fog_color.x, ctx.fog_color.y, ctx.fog_color.z);
    ctx.gl.Uniform1f(ctx.world_sh.u_fog_start, fog_start);
    ctx.gl.Uniform1f(ctx.world_sh.u_fog_end, fog_end);
    ctx.gl.Uniform1f(ctx.world_sh.u_brightness, ctx.opt.brightness);

    auto draw_pass = [&](bool translucent) {
        ctx.gl.Uniform1i(ctx.world_sh.u_pass_mode, translucent ? 1 : 0);
        for (const VisibleChunk& vc : visible) {
            const GLuint vao = translucent ? vc.chunk->trans_vao : vc.chunk->solid_vao;
            const GLsizei count = translucent ? vc.chunk->trans_count : vc.chunk->solid_count;
            if (count <= 0) {
                continue;
            }
            ctx.gl.Uniform3f(ctx.world_sh.u_chunk_origin, vc.rel_x, vc.rel_y, vc.rel_z);
            ctx.gl.BindVertexArray(vao);
            ctx.gl.DrawArrays(glc::kTriangles, 0, count);
            ++ctx.cur_stats.draw_calls;
            ctx.cur_stats.triangles += static_cast<uint32_t>(count / 3);
        }
    };

    // Pass 1: Solid + Cutout (front-to-back)
    std::sort(visible.begin(), visible.end(), [](const VisibleChunk& a, const VisibleChunk& b) {
        return a.dist_sq < b.dist_sq;
    });
    ctx.gl.Enable(glc::kDepthTest);
    ctx.gl.DepthMask(glc::kTrue);
    ctx.gl.Disable(glc::kBlend);
    ctx.gl.Enable(glc::kCullFace);
    ctx.gl.CullFace(glc::kBack);
    ctx.gl.FrontFace(glc::kCcw);
    draw_pass(false);

    // Pass 2: Translucent (back-to-front)
    const bool has_trans = std::any_of(visible.begin(), visible.end(), [](const VisibleChunk& vc) {
        return vc.chunk->trans_count > 0;
    });
    if (has_trans) {
        std::sort(visible.begin(), visible.end(), [](const VisibleChunk& a, const VisibleChunk& b) {
            return a.dist_sq > b.dist_sq;
        });
        ctx.gl.Enable(glc::kBlend);
        ctx.gl.BlendFunc(glc::kSrcAlpha, glc::kOneMinusSrcAlpha);
        ctx.gl.DepthMask(glc::kFalse);
        ctx.gl.Disable(glc::kCullFace);
        draw_pass(true);
    }

    ctx.gl.DepthMask(glc::kTrue);
    ctx.gl.Enable(glc::kCullFace);
    ctx.gl.Disable(glc::kBlend);
    ctx.gl.BindVertexArray(0);
}

} // namespace rn_internal
