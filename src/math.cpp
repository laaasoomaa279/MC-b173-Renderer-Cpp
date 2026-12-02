#include "internal.hpp"

#include <cmath>

namespace rn_internal {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Mat4d {
    double m[16]{};
};

Mat4d mat4d_mul(const Mat4d& a, const Mat4d& b) noexcept {
    Mat4d out{};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            }
            out.m[col * 4 + row] = sum;
        }
    }
    return out;
}

Mat4d mat4d_rotate_x(double deg) noexcept {
    const double rad = deg * (kPi / 180.0);
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    Mat4d out{};
    out.m[0] = 1.0;
    out.m[5] = c;
    out.m[6] = s;
    out.m[9] = -s;
    out.m[10] = c;
    out.m[15] = 1.0;
    return out;
}

Mat4d mat4d_rotate_y(double deg) noexcept {
    const double rad = deg * (kPi / 180.0);
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    Mat4d out{};
    out.m[0] = c;
    out.m[2] = -s;
    out.m[5] = 1.0;
    out.m[8] = s;
    out.m[10] = c;
    out.m[15] = 1.0;
    return out;
}

Mat4d mat4d_rotate_z(double deg) noexcept {
    const double rad = deg * (kPi / 180.0);
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    Mat4d out{};
    out.m[0] = c;
    out.m[1] = s;
    out.m[4] = -s;
    out.m[5] = c;
    out.m[10] = 1.0;
    out.m[15] = 1.0;
    return out;
}

void normalize_plane(Vec4& p) noexcept {
    const float len = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
    if (len > 1e-8f) {
        const float inv = 1.0f / len;
        p.x *= inv;
        p.y *= inv;
        p.z *= inv;
        p.w *= inv;
    } else {
        p = Vec4{0.0f, 0.0f, 0.0f, 0.0f};
    }
}

} // namespace

Mat4 mat4_identity() noexcept {
    Mat4 out{};
    out.m[0] = 1.0f;
    out.m[5] = 1.0f;
    out.m[10] = 1.0f;
    out.m[15] = 1.0f;
    return out;
}

Mat4 mat4_mul(const Mat4& a, const Mat4& b) noexcept {
    Mat4 out{};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            }
            out.m[col * 4 + row] = sum;
        }
    }
    return out;
}

Mat4 mat4_perspective(float fov_deg, float aspect, float z_near, float z_far) noexcept {
    if (!(fov_deg > 0.0f && fov_deg < 180.0f) || !(aspect > 0.0f) ||
        !(z_near > 0.0f) || !(z_far > z_near)) {
        return mat4_identity();
    }
    const float rad = fov_deg * static_cast<float>(kPi / 180.0);
    const float f = 1.0f / std::tan(rad * 0.5f);
    const float inv_nf = 1.0f / (z_near - z_far);

    Mat4 out{};
    out.m[0] = f / aspect;
    out.m[5] = f;
    out.m[10] = (z_far + z_near) * inv_nf;
    out.m[11] = -1.0f;
    out.m[14] = (2.0f * z_far * z_near) * inv_nf;
    return out;
}

Mat4 mat4_ortho(float left, float right, float bottom, float top, float z_near, float z_far) noexcept {
    const float rl = right - left;
    const float tb = top - bottom;
    const float fn = z_far - z_near;
    if (rl == 0.0f || tb == 0.0f || fn == 0.0f ||
        !std::isfinite(rl) || !std::isfinite(tb) || !std::isfinite(fn)) {
        return mat4_identity();
    }
    Mat4 out{};
    out.m[0] = 2.0f / rl;
    out.m[5] = 2.0f / tb;
    out.m[10] = -2.0f / fn;
    out.m[12] = -(right + left) / rl;
    out.m[13] = -(top + bottom) / tb;
    out.m[14] = -(z_far + z_near) / fn;
    out.m[15] = 1.0f;
    return out;
}

Mat4 mat4_translate(float x, float y, float z) noexcept {
    Mat4 out = mat4_identity();
    out.m[12] = x;
    out.m[13] = y;
    out.m[14] = z;
    return out;
}

Mat4 mat4_rotate_x(float deg) noexcept {
    const float rad = deg * static_cast<float>(kPi / 180.0);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    Mat4 out = mat4_identity();
    out.m[5] = c;
    out.m[6] = s;
    out.m[9] = -s;
    out.m[10] = c;
    return out;
}

Mat4 mat4_rotate_y(float deg) noexcept {
    const float rad = deg * static_cast<float>(kPi / 180.0);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    Mat4 out = mat4_identity();
    out.m[0] = c;
    out.m[2] = -s;
    out.m[8] = s;
    out.m[10] = c;
    return out;
}

Mat4 mat4_rotate_z(float deg) noexcept {
    const float rad = deg * static_cast<float>(kPi / 180.0);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    Mat4 out = mat4_identity();
    out.m[0] = c;
    out.m[1] = s;
    out.m[4] = -s;
    out.m[5] = c;
    return out;
}

Mat4 mat4_scale(float sx, float sy, float sz) noexcept {
    Mat4 out{};
    out.m[0] = sx;
    out.m[5] = sy;
    out.m[10] = sz;
    out.m[15] = 1.0f;
    return out;
}

Mat4 mat4_view_from_camera(const rn_camera& cam) noexcept {
    const Mat4d ry = mat4d_rotate_y(static_cast<double>(cam.yaw_deg));
    const Mat4d rx = mat4d_rotate_x(static_cast<double>(cam.pitch_deg));
    const Mat4d rz = mat4d_rotate_z(static_cast<double>(cam.roll_deg));
    const Mat4d r = mat4d_mul(rz, mat4d_mul(rx, ry));

    const double nx = -cam.x;
    const double ny = -cam.y;
    const double nz = -cam.z;

    Mat4 out{};
    for (int i = 0; i < 16; ++i) {
        out.m[i] = static_cast<float>(r.m[i]);
    }
    out.m[12] = static_cast<float>(r.m[0] * nx + r.m[4] * ny + r.m[8] * nz);
    out.m[13] = static_cast<float>(r.m[1] * nx + r.m[5] * ny + r.m[9] * nz);
    out.m[14] = static_cast<float>(r.m[2] * nx + r.m[6] * ny + r.m[10] * nz);
    out.m[15] = 1.0f;
    return out;
}

void frustum_extract(const Mat4& vp, Frustum& out) noexcept {
    const float r0x = vp.m[0], r0y = vp.m[4], r0z = vp.m[8],  r0w = vp.m[12];
    const float r1x = vp.m[1], r1y = vp.m[5], r1z = vp.m[9],  r1w = vp.m[13];
    const float r2x = vp.m[2], r2y = vp.m[6], r2z = vp.m[10], r2w = vp.m[14];
    const float r3x = vp.m[3], r3y = vp.m[7], r3z = vp.m[11], r3w = vp.m[15];

    out.planes[0] = Vec4{r3x + r0x, r3y + r0y, r3z + r0z, r3w + r0w}; // Left
    out.planes[1] = Vec4{r3x - r0x, r3y - r0y, r3z - r0z, r3w - r0w}; // Right
    out.planes[2] = Vec4{r3x + r1x, r3y + r1y, r3z + r1z, r3w + r1w}; // Bottom
    out.planes[3] = Vec4{r3x - r1x, r3y - r1y, r3z - r1z, r3w - r1w}; // Top
    out.planes[4] = Vec4{r3x + r2x, r3y + r2y, r3z + r2z, r3w + r2w}; // Near
    out.planes[5] = Vec4{r3x - r2x, r3y - r2y, r3z - r2z, r3w - r2w}; // Far

    for (int i = 0; i < 6; ++i) {
        normalize_plane(out.planes[i]);
    }
}

bool frustum_intersects_aabb(const Frustum& f, float min_x, float min_y, float min_z,
                             float max_x, float max_y, float max_z) noexcept {
    for (int i = 0; i < 6; ++i) {
        const Vec4& p = f.planes[i];
        const float px = (p.x >= 0.0f) ? max_x : min_x;
        const float py = (p.y >= 0.0f) ? max_y : min_y;
        const float pz = (p.z >= 0.0f) ? max_z : min_z;
        if (p.x * px + p.y * py + p.z * pz + p.w < 0.0f) {
            return false;
        }
    }
    return true;
}

} // namespace rn_internal
