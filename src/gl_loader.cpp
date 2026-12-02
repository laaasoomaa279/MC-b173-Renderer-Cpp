#include "internal.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>

namespace rn_internal {

namespace {

template <typename Fn>
bool load_sym(rn_gl_proc_fn proc, const char* name, Fn& fn) {
    void* raw = proc(name);
    if (!raw) {
        set_error("Missing GL 3.3 Core symbol: %s", name);
        return false;
    }
    std::memcpy(&fn, &raw, sizeof(fn));
    return true;
}

const char* kWorldVert =
    "#version 330 core\n"
    "layout(location=0) in vec3 a_pos;\n"
    "layout(location=1) in vec2 a_uv;\n"
    "layout(location=2) in vec4 a_rgba_ao;\n"
    "layout(location=3) in uvec4 a_light_flags;\n"
    "uniform mat4 u_vp;\n"
    "uniform vec3 u_chunk_origin;\n"
    "out vec2 v_uv; out vec3 v_rgb; out float v_ao;\n"
    "out float v_sky; out float v_blk; flat out uint v_flags;\n"
    "out float v_fog_dist;\n"
    "void main() {\n"
    "    vec3 wp = a_pos + u_chunk_origin;\n"
    "    gl_Position = u_vp * vec4(wp, 1.0);\n"
    "    v_uv = a_uv; v_rgb = a_rgba_ao.rgb; v_ao = a_rgba_ao.a;\n"
    "    v_sky = float(a_light_flags.x); v_blk = float(a_light_flags.y); v_flags = a_light_flags.z;\n"
    "    v_fog_dist = length(wp);\n"
    "}\n";

const char* kWorldFrag =
    "#version 330 core\n"
    "uniform sampler2D u_tex;\n"
    "uniform float u_sky_brightness; uniform vec3 u_fog_color;\n"
    "uniform float u_fog_start; uniform float u_fog_end;\n"
    "uniform float u_brightness; uniform int u_pass_mode;\n"
    "in vec2 v_uv; in vec3 v_rgb; in float v_ao;\n"
    "in float v_sky; in float v_blk; flat in uint v_flags;\n"
    "in float v_fog_dist;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    vec4 tex = texture(u_tex, v_uv);\n"
    "    if ((v_flags & 1u) != 0u && tex.a < 0.5) discard;\n"
    "    float lit = 1.0;\n"
    "    if ((v_flags & 2u) == 0u) {\n"
    "        float sky_l = (v_sky / 15.0) * clamp(u_sky_brightness, 0.0, 1.0);\n"
    "        float blk_l = v_blk / 15.0;\n"
    "        float lvl = clamp(max(sky_l, blk_l), 0.0, 1.0);\n"
    "        float inv = 1.0 - lvl;\n"
    "        float base = ((1.0 - inv) / (inv * 3.0 + 1.0)) * 0.95 + 0.05;\n"
    "        lit = clamp(base + clamp(u_brightness, 0.0, 1.0) * (1.0 - base) * 0.5, 0.05, 1.0);\n"
    "    }\n"
    "    vec3 col = tex.rgb * v_rgb * v_ao * lit;\n"
    "    float fog = clamp((v_fog_dist - u_fog_start) / max(u_fog_end - u_fog_start, 0.0001), 0.0, 1.0);\n"
    "    FragColor = vec4(mix(col, u_fog_color, fog), u_pass_mode == 1 ? tex.a : 1.0);\n"
    "}\n";

const char* kSkyVert =
    "#version 330 core\n"
    "layout(location=0) in vec3 a_pos;\n"
    "layout(location=1) in vec2 a_uv;\n"
    "layout(location=2) in vec4 a_col;\n"
    "uniform mat4 u_mvp;\n"
    "out vec2 v_uv; out vec4 v_col;\n"
    "void main() { gl_Position = u_mvp * vec4(a_pos, 1.0); v_uv = a_uv; v_col = a_col; }\n";

const char* kSkyFrag =
    "#version 330 core\n"
    "uniform sampler2D u_tex; uniform int u_use_tex;\n"
    "in vec2 v_uv; in vec4 v_col; out vec4 FragColor;\n"
    "void main() {\n"
    "    vec4 c = (u_use_tex != 0) ? texture(u_tex, v_uv) * v_col : v_col;\n"
    "    if (c.a < 0.01) discard;\n"
    "    FragColor = c;\n"
    "}\n";

const char* kBoxVert =
    "#version 330 core\n"
    "layout(location=0) in vec3 a_pos;\n"
    "layout(location=1) in vec2 a_uv;\n"
    "layout(location=2) in vec4 a_col;\n"
    "layout(location=3) in uvec4 a_light;\n"
    "uniform mat4 u_mvp;\n"
    "out vec2 v_uv; out vec4 v_col;\n"
    "out float v_sky; out float v_blk; out float v_fog_dist;\n"
    "void main() {\n"
    "    gl_Position = u_mvp * vec4(a_pos, 1.0);\n"
    "    v_uv = a_uv; v_col = a_col;\n"
    "    v_sky = float(a_light.x); v_blk = float(a_light.y);\n"
    "    v_fog_dist = length(a_pos);\n"
    "}\n";

const char* kBoxFrag =
    "#version 330 core\n"
    "uniform sampler2D u_tex; uniform int u_use_tex;\n"
    "uniform vec3 u_fog_color; uniform float u_fog_start; uniform float u_fog_end;\n"
    "uniform float u_sky_brightness; uniform float u_brightness;\n"
    "in vec2 v_uv; in vec4 v_col;\n"
    "in float v_sky; in float v_blk; in float v_fog_dist;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    vec4 base = (u_use_tex != 0) ? texture(u_tex, v_uv) * v_col : v_col;\n"
    "    if (base.a < 0.05) discard;\n"
    "    float sky_l = (v_sky / 15.0) * clamp(u_sky_brightness, 0.0, 1.0);\n"
    "    float blk_l = v_blk / 15.0;\n"
    "    float lvl = clamp(max(sky_l, blk_l), 0.0, 1.0);\n"
    "    float inv = 1.0 - lvl;\n"
    "    float curve = ((1.0 - inv) / (inv * 3.0 + 1.0)) * 0.95 + 0.05;\n"
    "    float lit = clamp(curve + clamp(u_brightness, 0.0, 1.0) * (1.0 - curve) * 0.5, 0.05, 1.0);\n"
    "    vec3 col = base.rgb * lit;\n"
    "    float fog = clamp((v_fog_dist - u_fog_start) / max(u_fog_end - u_fog_start, 0.0001), 0.0, 1.0);\n"
    "    FragColor = vec4(mix(col, u_fog_color, fog), base.a);\n"
    "}\n";

const char* kUiVert =
    "#version 330 core\n"
    "layout(location=0) in vec2 a_pos;\n"
    "layout(location=1) in vec2 a_uv;\n"
    "layout(location=2) in vec4 a_col;\n"
    "uniform mat4 u_mvp;\n"
    "out vec2 v_uv; out vec4 v_col;\n"
    "void main() { gl_Position = u_mvp * vec4(a_pos, 0.0, 1.0); v_uv = a_uv; v_col = a_col; }\n";

const char* kUiFrag =
    "#version 330 core\n"
    "uniform sampler2D u_tex; uniform int u_use_tex;\n"
    "in vec2 v_uv; in vec4 v_col; out vec4 FragColor;\n"
    "void main() { FragColor = (u_use_tex != 0) ? texture(u_tex, v_uv) * v_col : v_col; }\n";

const void* byte_offset(size_t off) noexcept {
    return static_cast<const uint8_t*>(nullptr) + off;
}

GLuint compile_shader(const GlApi& gl, GLenum type, const char* src, const char* label) {
    const GLuint sh = gl.CreateShader(type);
    if (sh == 0) { set_error("glCreateShader failed for %s", label); return 0; }
    gl.ShaderSource(sh, 1, &src, nullptr);
    gl.CompileShader(sh);
    GLint ok = 0;
    gl.GetShaderiv(sh, glc::kCompileStatus, &ok);
    if (ok == 0) {
        GLint log_len = 0;
        gl.GetShaderiv(sh, glc::kInfoLogLength, &log_len);
        std::string log(static_cast<size_t>(log_len > 1 ? log_len : 1), '\0');
        gl.GetShaderInfoLog(sh, static_cast<GLsizei>(log.size()), nullptr, log.data());
        set_error("GLSL compile error (%s): %s", label, log.c_str());
        gl.DeleteShader(sh);
        return 0;
    }
    return sh;
}

GLuint link_program(const GlApi& gl, const char* vs_src, const char* fs_src, const char* label) {
    const GLuint vs = compile_shader(gl, glc::kVertexShader, vs_src, label);
    if (vs == 0) return 0;
    const GLuint fs = compile_shader(gl, glc::kFragmentShader, fs_src, label);
    if (fs == 0) { gl.DeleteShader(vs); return 0; }
    const GLuint prog = gl.CreateProgram();
    if (prog == 0) {
        gl.DeleteShader(vs); gl.DeleteShader(fs);
        set_error("glCreateProgram failed for %s", label);
        return 0;
    }
    gl.AttachShader(prog, vs); gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);
    gl.DeleteShader(vs); gl.DeleteShader(fs);
    GLint ok = 0;
    gl.GetProgramiv(prog, glc::kLinkStatus, &ok);
    if (ok == 0) {
        GLint log_len = 0;
        gl.GetProgramiv(prog, glc::kInfoLogLength, &log_len);
        std::string log(static_cast<size_t>(log_len > 1 ? log_len : 1), '\0');
        gl.GetProgramInfoLog(prog, static_cast<GLsizei>(log.size()), nullptr, log.data());
        set_error("GLSL link error (%s): %s", label, log.c_str());
        gl.DeleteProgram(prog);
        return 0;
    }
    return prog;
}

bool init_simple_shader(const GlApi& gl, SimpleShader& sh, const char* vs, const char* fs,
                        const char* label, bool has_fog) {
    sh.prog = link_program(gl, vs, fs, label);
    if (sh.prog == 0) return false;
    sh.u_mvp = gl.GetUniformLocation(sh.prog, "u_mvp");
    sh.u_tex = gl.GetUniformLocation(sh.prog, "u_tex");
    sh.u_use_tex = gl.GetUniformLocation(sh.prog, "u_use_tex");
    if (has_fog) {
        sh.u_fog_color = gl.GetUniformLocation(sh.prog, "u_fog_color");
        sh.u_fog_start = gl.GetUniformLocation(sh.prog, "u_fog_start");
        sh.u_fog_end = gl.GetUniformLocation(sh.prog, "u_fog_end");
        sh.u_sky_brightness = gl.GetUniformLocation(sh.prog, "u_sky_brightness");
        sh.u_brightness = gl.GetUniformLocation(sh.prog, "u_brightness");
    }
    return true;
}

struct AttribDesc {
    GLuint  idx;
    GLint   size;
    GLenum  type;
    bool    integer;
    GLboolean norm;
    size_t  offset;
};

bool init_dyn_buffer(const GlApi& gl, DynBuffer& buf, GLsizei stride,
                     const AttribDesc* attrs, size_t count) {
    gl.GenVertexArrays(1, &buf.vao);
    gl.GenBuffers(1, &buf.vbo);
    if (buf.vao == 0 || buf.vbo == 0) return false;
    gl.BindVertexArray(buf.vao);
    gl.BindBuffer(glc::kArrayBuffer, buf.vbo);
    for (size_t i = 0; i < count; ++i) {
        const AttribDesc& a = attrs[i];
        gl.EnableVertexAttribArray(a.idx);
        if (a.integer) {
            gl.VertexAttribIPointer(a.idx, a.size, a.type, stride, byte_offset(a.offset));
        } else {
            gl.VertexAttribPointer(a.idx, a.size, a.type, a.norm, stride, byte_offset(a.offset));
        }
    }
    gl.BindVertexArray(0);
    gl.BindBuffer(glc::kArrayBuffer, 0);
    return true;
}

void destroy_dyn_buffer(const GlApi& gl, DynBuffer& buf) {
    if (buf.vbo != 0) gl.DeleteBuffers(1, &buf.vbo);
    if (buf.vao != 0) gl.DeleteVertexArrays(1, &buf.vao);
    buf = DynBuffer{};
}

} // namespace

bool gl_load_api(rn_gl_proc_fn proc, GlApi& out) {
    out = GlApi{};
    if (!proc) {
        set_error("Null GL proc loader");
        return false;
    }
#define RN_LOAD(field, sym) do { if (!load_sym(proc, sym, out.field)) { out = GlApi{}; return false; } } while (0)
    RN_LOAD(GetError, "glGetError"); RN_LOAD(Viewport, "glViewport");
    RN_LOAD(ClearColor, "glClearColor"); RN_LOAD(Clear, "glClear");
    RN_LOAD(Enable, "glEnable"); RN_LOAD(Disable, "glDisable");
    RN_LOAD(DepthFunc, "glDepthFunc"); RN_LOAD(DepthMask, "glDepthMask");
    RN_LOAD(BlendFunc, "glBlendFunc"); RN_LOAD(CullFace, "glCullFace");
    RN_LOAD(FrontFace, "glFrontFace"); RN_LOAD(LineWidth, "glLineWidth");
    RN_LOAD(PolygonOffset, "glPolygonOffset"); RN_LOAD(PixelStorei, "glPixelStorei");
    RN_LOAD(ReadPixels, "glReadPixels"); RN_LOAD(CreateShader, "glCreateShader");
    RN_LOAD(ShaderSource, "glShaderSource"); RN_LOAD(CompileShader, "glCompileShader");
    RN_LOAD(GetShaderiv, "glGetShaderiv"); RN_LOAD(GetShaderInfoLog, "glGetShaderInfoLog");
    RN_LOAD(DeleteShader, "glDeleteShader"); RN_LOAD(CreateProgram, "glCreateProgram");
    RN_LOAD(AttachShader, "glAttachShader"); RN_LOAD(LinkProgram, "glLinkProgram");
    RN_LOAD(GetProgramiv, "glGetProgramiv"); RN_LOAD(GetProgramInfoLog, "glGetProgramInfoLog");
    RN_LOAD(DeleteProgram, "glDeleteProgram"); RN_LOAD(UseProgram, "glUseProgram");
    RN_LOAD(GetUniformLocation, "glGetUniformLocation"); RN_LOAD(Uniform1i, "glUniform1i");
    RN_LOAD(Uniform1f, "glUniform1f"); RN_LOAD(Uniform3f, "glUniform3f");
    RN_LOAD(Uniform4f, "glUniform4f"); RN_LOAD(UniformMatrix4fv, "glUniformMatrix4fv");
    RN_LOAD(GenVertexArrays, "glGenVertexArrays"); RN_LOAD(DeleteVertexArrays, "glDeleteVertexArrays");
    RN_LOAD(BindVertexArray, "glBindVertexArray"); RN_LOAD(GenBuffers, "glGenBuffers");
    RN_LOAD(DeleteBuffers, "glDeleteBuffers"); RN_LOAD(BindBuffer, "glBindBuffer");
    RN_LOAD(BufferData, "glBufferData"); RN_LOAD(EnableVertexAttribArray, "glEnableVertexAttribArray");
    RN_LOAD(VertexAttribPointer, "glVertexAttribPointer"); RN_LOAD(VertexAttribIPointer, "glVertexAttribIPointer");
    RN_LOAD(DrawArrays, "glDrawArrays"); RN_LOAD(GenTextures, "glGenTextures");
    RN_LOAD(DeleteTextures, "glDeleteTextures"); RN_LOAD(ActiveTexture, "glActiveTexture");
    RN_LOAD(BindTexture, "glBindTexture"); RN_LOAD(TexParameteri, "glTexParameteri");
    RN_LOAD(TexImage2D, "glTexImage2D"); RN_LOAD(TexSubImage2D, "glTexSubImage2D");
#undef RN_LOAD
    return true;
}

bool shaders_init(rn_ctx& ctx) {
    const GlApi& gl = ctx.gl;
    ctx.world_sh.prog = link_program(gl, kWorldVert, kWorldFrag, "world");
    if (ctx.world_sh.prog == 0) { shaders_destroy(ctx); return false; }

    ctx.world_sh.u_vp = gl.GetUniformLocation(ctx.world_sh.prog, "u_vp");
    ctx.world_sh.u_chunk_origin = gl.GetUniformLocation(ctx.world_sh.prog, "u_chunk_origin");
    ctx.world_sh.u_tex = gl.GetUniformLocation(ctx.world_sh.prog, "u_tex");
    ctx.world_sh.u_sky_brightness = gl.GetUniformLocation(ctx.world_sh.prog, "u_sky_brightness");
    ctx.world_sh.u_fog_color = gl.GetUniformLocation(ctx.world_sh.prog, "u_fog_color");
    ctx.world_sh.u_fog_start = gl.GetUniformLocation(ctx.world_sh.prog, "u_fog_start");
    ctx.world_sh.u_fog_end = gl.GetUniformLocation(ctx.world_sh.prog, "u_fog_end");
    ctx.world_sh.u_brightness = gl.GetUniformLocation(ctx.world_sh.prog, "u_brightness");
    ctx.world_sh.u_pass_mode = gl.GetUniformLocation(ctx.world_sh.prog, "u_pass_mode");

    if (!init_simple_shader(gl, ctx.sky_sh, kSkyVert, kSkyFrag, "sky", false) ||
        !init_simple_shader(gl, ctx.box_sh, kBoxVert, kBoxFrag, "box", true) ||
        !init_simple_shader(gl, ctx.ui_sh, kUiVert, kUiFrag, "ui", false)) {
        shaders_destroy(ctx);
        return false;
    }

    const AttribDesc sky_attrs[] = {
        {0, 3, glc::kFloat, false, glc::kFalse, offsetof(SkyVertex, x)},
        {1, 2, glc::kFloat, false, glc::kFalse, offsetof(SkyVertex, u)},
        {2, 4, glc::kUnsignedByte, false, glc::kTrue, offsetof(SkyVertex, r)},
    };
    const AttribDesc box_attrs[] = {
        {0, 3, glc::kFloat, false, glc::kFalse, offsetof(BoxVertex, x)},
        {1, 2, glc::kFloat, false, glc::kFalse, offsetof(BoxVertex, u)},
        {2, 4, glc::kUnsignedByte, false, glc::kTrue, offsetof(BoxVertex, r)},
        {3, 4, glc::kUnsignedByte, true, glc::kFalse, offsetof(BoxVertex, sky)},
    };
    const AttribDesc ui_attrs[] = {
        {0, 2, glc::kFloat, false, glc::kFalse, offsetof(UiVertex, x)},
        {1, 2, glc::kFloat, false, glc::kFalse, offsetof(UiVertex, u)},
        {2, 4, glc::kUnsignedByte, false, glc::kTrue, offsetof(UiVertex, r)},
    };
    if (!init_dyn_buffer(gl, ctx.sky_buf, static_cast<GLsizei>(sizeof(SkyVertex)), sky_attrs, 3) ||
        !init_dyn_buffer(gl, ctx.line_buf, static_cast<GLsizei>(sizeof(SkyVertex)), sky_attrs, 3) ||
        !init_dyn_buffer(gl, ctx.box_buf, static_cast<GLsizei>(sizeof(BoxVertex)), box_attrs, 4) ||
        !init_dyn_buffer(gl, ctx.ui_buf, static_cast<GLsizei>(sizeof(UiVertex)), ui_attrs, 3)) {
        set_error("Failed to allocate dynamic GL VAO/VBO buffers");
        shaders_destroy(ctx);
        return false;
    }
    return true;
}

void shaders_destroy(rn_ctx& ctx) {
    const GlApi& gl = ctx.gl;
    auto del_prog = [&](GLuint& p) { if (p != 0 && gl.DeleteProgram) gl.DeleteProgram(p); p = 0; };
    del_prog(ctx.world_sh.prog);
    del_prog(ctx.sky_sh.prog);
    del_prog(ctx.box_sh.prog);
    del_prog(ctx.ui_sh.prog);
    ctx.world_sh = WorldShader{};
    ctx.sky_sh = SimpleShader{};
    ctx.box_sh = SimpleShader{};
    ctx.ui_sh = SimpleShader{};
    if (gl.DeleteBuffers && gl.DeleteVertexArrays) {
        destroy_dyn_buffer(gl, ctx.sky_buf);
        destroy_dyn_buffer(gl, ctx.line_buf);
        destroy_dyn_buffer(gl, ctx.box_buf);
        destroy_dyn_buffer(gl, ctx.ui_buf);
    }
}

rn_tex tex_create(rn_ctx& ctx, const uint8_t* rgba, int32_t w, int32_t h, bool repeat) {
    if (!rgba || w <= 0 || h <= 0) {
        set_error("Invalid texture dimensions or null pixel buffer");
        return 0;
    }
    const GlApi& gl = ctx.gl;
    for (int i = 0; i < 32 && gl.GetError() != glc::kNoError; ++i) {}

    GLuint id = 0;
    gl.GenTextures(1, &id);
    if (id == 0) { set_error("glGenTextures failed"); return 0; }
    const GLint wrap = static_cast<GLint>(repeat ? glc::kRepeat : glc::kClampToEdge);
    gl.BindTexture(glc::kTexture2D, id);
    gl.PixelStorei(glc::kUnpackAlignment, 1);
    gl.TexParameteri(glc::kTexture2D, glc::kTextureMinFilter, static_cast<GLint>(glc::kNearest));
    gl.TexParameteri(glc::kTexture2D, glc::kTextureMagFilter, static_cast<GLint>(glc::kNearest));
    gl.TexParameteri(glc::kTexture2D, glc::kTextureWrapS, wrap);
    gl.TexParameteri(glc::kTexture2D, glc::kTextureWrapT, wrap);
    gl.TexImage2D(glc::kTexture2D, 0, static_cast<GLint>(glc::kRgba8), w, h, 0,
                  glc::kRgba, glc::kUnsignedByte, rgba);
    gl.BindTexture(glc::kTexture2D, 0);

    const GLenum err = gl.GetError();
    if (err != glc::kNoError) {
        gl.DeleteTextures(1, &id);
        set_error("glTexImage2D failed with GL error 0x%X", err);
        return 0;
    }
    const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
    ctx.textures[id] = TexRecord{w, h, bytes};
    ctx.tex_vram_bytes += bytes;
    return id;
}

bool tex_patch(rn_ctx& ctx, rn_tex tex, int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t* rgba) {
    if (tex == 0 || !rgba || w <= 0 || h <= 0 || x < 0 || y < 0) {
        set_error("Invalid rn_tex_patch arguments");
        return false;
    }
    auto it = ctx.textures.find(tex);
    if (it == ctx.textures.end()) {
        set_error("Unknown texture handle in rn_tex_patch");
        return false;
    }
    const TexRecord& rec = it->second;
    if (static_cast<int64_t>(x) + w > rec.width || static_cast<int64_t>(y) + h > rec.height) {
        set_error("rn_tex_patch sub-rectangle out of bounds");
        return false;
    }
    const GlApi& gl = ctx.gl;
    for (int i = 0; i < 32 && gl.GetError() != glc::kNoError; ++i) {}
    gl.BindTexture(glc::kTexture2D, tex);
    gl.PixelStorei(glc::kUnpackAlignment, 1);
    gl.TexSubImage2D(glc::kTexture2D, 0, x, y, w, h, glc::kRgba, glc::kUnsignedByte, rgba);
    gl.BindTexture(glc::kTexture2D, 0);
    const GLenum err = gl.GetError();
    if (err != glc::kNoError) {
        set_error("glTexSubImage2D failed with GL error 0x%X", err);
        return false;
    }
    return true;
}

void tex_free(rn_ctx& ctx, rn_tex tex) {
    if (tex == 0) return;
    auto it = ctx.textures.find(tex);
    if (it != ctx.textures.end()) {
        const size_t bytes = it->second.vram_bytes;
        ctx.tex_vram_bytes = (ctx.tex_vram_bytes >= bytes) ? (ctx.tex_vram_bytes - bytes) : 0u;
        ctx.textures.erase(it);
    }
    GLuint id = tex;
    ctx.gl.DeleteTextures(1, &id);
}

bool capture_screenshot(rn_ctx& ctx, uint8_t* out_rgba, int32_t w, int32_t h) {
    if (!out_rgba || w <= 0 || h <= 0) {
        set_error("Invalid rn_screenshot arguments");
        return false;
    }
    const GlApi& gl = ctx.gl;
    for (int i = 0; i < 32 && gl.GetError() != glc::kNoError; ++i) {}
    gl.PixelStorei(glc::kPackAlignment, 1);
    gl.ReadPixels(0, 0, w, h, glc::kRgba, glc::kUnsignedByte, out_rgba);
    const GLenum err = gl.GetError();
    if (err != glc::kNoError) {
        set_error("glReadPixels failed with GL error 0x%X", err);
        return false;
    }
    const size_t row_bytes = static_cast<size_t>(w) * 4u;
    for (int32_t row = 0; row < h / 2; ++row) {
        uint8_t* top = out_rgba + static_cast<size_t>(row) * row_bytes;
        uint8_t* bot = out_rgba + static_cast<size_t>(h - 1 - row) * row_bytes;
        std::swap_ranges(top, top + row_bytes, bot);
    }
    return true;
}

} // namespace rn_internal
