#pragma once

#include "Types.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace Transdersal::Math {
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kDegToRad = kPi / 180.0f;
inline constexpr float kRadToDeg = 180.0f / kPi;

inline float ToRadians(float degrees) noexcept { return degrees * kDegToRad; }
inline float ToDegrees(float radians) noexcept { return radians * kRadToDeg; }

inline Vec3 Add(const Vec3& a, const Vec3& b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 Scale(const Vec3& v, float s) noexcept { return {v.x * s, v.y * s, v.z * s}; }
inline Vec3 Mul(const Vec3& a, const Vec3& b) noexcept { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline float Dot(const Vec3& a, const Vec3& b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float LengthSq(const Vec3& v) noexcept { return Dot(v, v); }
inline float Length(const Vec3& v) noexcept { return std::sqrt(LengthSq(v)); }

inline Vec3 Normalize(const Vec3& v, const Vec3& fallback = {0.0f, 1.0f, 0.0f}) noexcept {
    const float lenSq = LengthSq(v);
    if (lenSq <= 1e-12f) return fallback;
    const float inv = 1.0f / std::sqrt(lenSq);
    return {v.x * inv, v.y * inv, v.z * inv};
}

inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) noexcept {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

inline Vec3 Min(const Vec3& a, const Vec3& b) noexcept {
    return {(std::min)(a.x, b.x), (std::min)(a.y, b.y), (std::min)(a.z, b.z)};
}

inline Vec3 Max(const Vec3& a, const Vec3& b) noexcept {
    return {(std::max)(a.x, b.x), (std::max)(a.y, b.y), (std::max)(a.z, b.z)};
}

inline bool IsFinite(const Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Row-major 4x4 matrix using DirectX left-handed row-vector convention (v' = v * M).
struct Mat4 {
    float m[4][4]{
        {1, 0, 0, 0},
        {0, 1, 0, 0},
        {0, 0, 1, 0},
        {0, 0, 0, 1}
    };

    static Mat4 Identity() noexcept { return Mat4{}; }

    static Mat4 Multiply(const Mat4& a, const Mat4& b) noexcept {
        Mat4 out{};
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                out.m[r][c] = a.m[r][0] * b.m[0][c] + a.m[r][1] * b.m[1][c]
                    + a.m[r][2] * b.m[2][c] + a.m[r][3] * b.m[3][c];
            }
        }
        return out;
    }

    // Matches DirectXMath XMMatrixRotationRollPitchYaw(pitch, yaw, roll) row-vector LH convention: Rz * Rx * Ry.
    static Mat4 RotationRollPitchYaw(float pitchRad, float yawRad, float rollRad) noexcept {
        const float cp = std::cos(pitchRad), sp = std::sin(pitchRad);
        const float cy = std::cos(yawRad), sy = std::sin(yawRad);
        const float cr = std::cos(rollRad), sr = std::sin(rollRad);

        Mat4 rx{};
        rx.m[1][1] = cp;  rx.m[1][2] = sp;
        rx.m[2][1] = -sp; rx.m[2][2] = cp;

        Mat4 ry{};
        ry.m[0][0] = cy; ry.m[0][2] = -sy;
        ry.m[2][0] = sy; ry.m[2][2] = cy;

        Mat4 rz{};
        rz.m[0][0] = cr;  rz.m[0][1] = sr;
        rz.m[1][0] = -sr; rz.m[1][1] = cr;

        return Multiply(Multiply(rz, rx), ry);
    }

    static Mat4 Translation(const Vec3& t) noexcept {
        Mat4 out{};
        out.m[3][0] = t.x;
        out.m[3][1] = t.y;
        out.m[3][2] = t.z;
        return out;
    }

    static Mat4 Scaling(const Vec3& s) noexcept {
        Mat4 out{};
        out.m[0][0] = s.x;
        out.m[1][1] = s.y;
        out.m[2][2] = s.z;
        return out;
    }

    static Mat4 TRS(const Vec3& location, const Vec3& rotationDeg, const Vec3& scale) noexcept {
        const Mat4 s = Scaling(scale);
        const Mat4 r = RotationRollPitchYaw(ToRadians(rotationDeg.x), ToRadians(rotationDeg.y), ToRadians(rotationDeg.z));
        const Mat4 t = Translation(location);
        return Multiply(Multiply(s, r), t);
    }

    static bool Inverse(const Mat4& mat, Mat4& outInverse) noexcept {
        const float* a = &mat.m[0][0];
        float inv[16]{};

        inv[0] = a[5]*a[10]*a[15] - a[5]*a[11]*a[14] - a[9]*a[6]*a[15] + a[9]*a[7]*a[14] + a[13]*a[6]*a[11] - a[13]*a[7]*a[10];
        inv[4] = -a[4]*a[10]*a[15] + a[4]*a[11]*a[14] + a[8]*a[6]*a[15] - a[8]*a[7]*a[14] - a[12]*a[6]*a[11] + a[12]*a[7]*a[10];
        inv[8] = a[4]*a[9]*a[15] - a[4]*a[11]*a[13] - a[8]*a[5]*a[15] + a[8]*a[7]*a[13] + a[12]*a[5]*a[11] - a[12]*a[7]*a[9];
        inv[12] = -a[4]*a[9]*a[14] + a[4]*a[10]*a[13] + a[8]*a[5]*a[14] - a[8]*a[6]*a[13] - a[12]*a[5]*a[10] + a[12]*a[6]*a[9];

        inv[1] = -a[1]*a[10]*a[15] + a[1]*a[11]*a[14] + a[9]*a[2]*a[15] - a[9]*a[3]*a[14] - a[13]*a[2]*a[11] + a[13]*a[3]*a[10];
        inv[5] = a[0]*a[10]*a[15] - a[0]*a[11]*a[14] - a[8]*a[2]*a[15] + a[8]*a[3]*a[14] + a[12]*a[2]*a[11] - a[12]*a[3]*a[10];
        inv[9] = -a[0]*a[9]*a[15] + a[0]*a[11]*a[13] + a[8]*a[1]*a[15] - a[8]*a[3]*a[13] - a[12]*a[1]*a[11] + a[12]*a[3]*a[9];
        inv[13] = a[0]*a[9]*a[14] - a[0]*a[10]*a[13] - a[8]*a[1]*a[14] + a[8]*a[2]*a[13] + a[12]*a[1]*a[10] - a[12]*a[2]*a[9];

        inv[2] = a[1]*a[6]*a[15] - a[1]*a[7]*a[14] - a[5]*a[2]*a[15] + a[5]*a[3]*a[14] + a[13]*a[2]*a[7] - a[13]*a[3]*a[6];
        inv[6] = -a[0]*a[6]*a[15] + a[0]*a[7]*a[14] + a[4]*a[2]*a[15] - a[4]*a[3]*a[14] - a[12]*a[2]*a[7] + a[12]*a[3]*a[6];
        inv[10] = a[0]*a[5]*a[15] - a[0]*a[7]*a[13] - a[4]*a[1]*a[15] + a[4]*a[3]*a[13] + a[12]*a[1]*a[7] - a[12]*a[3]*a[5];
        inv[14] = -a[0]*a[5]*a[14] + a[0]*a[6]*a[13] + a[4]*a[1]*a[14] - a[4]*a[2]*a[13] - a[12]*a[1]*a[6] + a[12]*a[2]*a[5];

        inv[3] = -a[1]*a[6]*a[11] + a[1]*a[7]*a[10] + a[5]*a[2]*a[11] - a[5]*a[3]*a[10] - a[9]*a[2]*a[7] + a[9]*a[3]*a[6];
        inv[7] = a[0]*a[6]*a[11] - a[0]*a[7]*a[10] - a[4]*a[2]*a[11] + a[4]*a[3]*a[10] + a[8]*a[2]*a[7] - a[8]*a[3]*a[6];
        inv[11] = -a[0]*a[5]*a[11] + a[0]*a[7]*a[9] + a[4]*a[1]*a[11] - a[4]*a[3]*a[9] - a[8]*a[1]*a[7] + a[8]*a[3]*a[5];
        inv[15] = a[0]*a[5]*a[10] - a[0]*a[6]*a[9] - a[4]*a[1]*a[10] + a[4]*a[2]*a[9] + a[8]*a[1]*a[6] - a[8]*a[2]*a[5];

        const float det = a[0]*inv[0] + a[1]*inv[4] + a[2]*inv[8] + a[3]*inv[12];
        if (!std::isfinite(det) || std::abs(det) < 1e-8f) return false;
        const float invDet = 1.0f / det;
        float* out = &outInverse.m[0][0];
        for (int i = 0; i < 16; ++i) out[i] = inv[i] * invDet;
        return true;
    }

    static Vec3 SanitizeScale(const Vec3& s) noexcept {
        auto fix = [](float v) {
            if (!std::isfinite(v)) return 1.0f;
            if (std::abs(v) < 1e-4f) return v < 0.0f ? -1e-4f : 1e-4f;
            return v;
        };
        return {fix(s.x), fix(s.y), fix(s.z)};
    }

    static void DecomposeTRS(const Mat4& mat, Vec3& outLocation, Vec3& outRotationDeg, Vec3& outScale) noexcept {
        outLocation = {mat.m[3][0], mat.m[3][1], mat.m[3][2]};
        const Vec3 r0{mat.m[0][0], mat.m[0][1], mat.m[0][2]};
        const Vec3 r1{mat.m[1][0], mat.m[1][1], mat.m[1][2]};
        const Vec3 r2{mat.m[2][0], mat.m[2][1], mat.m[2][2]};

        float sx = Length(r0), sy = Length(r1), sz = Length(r2);
        const float det3 = Dot(r0, Cross(r1, r2));
        if (det3 < 0.0f) sz = -sz;

        outScale = {sx, sy, sz};
        if (std::abs(sx) < 1e-6f || std::abs(sy) < 1e-6f || std::abs(sz) < 1e-6f) {
            outRotationDeg = {0.0f, 0.0f, 0.0f};
            return;
        }
        const float n00 = r0.x / sx, n01 = r0.y / sx, n02 = r0.z / sx;
        const float n11 = r1.y / sy;
        const float n20 = r2.x / sz, n21 = r2.y / sz, n22 = r2.z / sz;

        const float sinPitch = (std::clamp)(-n21, -1.0f, 1.0f);
        const float pitch = std::asin(sinPitch);
        const float cp = std::cos(pitch);
        float yaw = 0.0f, roll = 0.0f;
        if (std::abs(cp) > 1e-4f) {
            yaw = std::atan2(n20, n22);
            roll = std::atan2(n01, n11);
        } else {
            yaw = std::atan2(-n02, n00);
            roll = 0.0f;
        }
        outRotationDeg = {ToDegrees(pitch), ToDegrees(yaw), ToDegrees(roll)};
    }

    Vec3 TransformPoint(const Vec3& p) const noexcept {
        const float w = p.x * m[0][3] + p.y * m[1][3] + p.z * m[2][3] + m[3][3];
        const float invW = std::abs(w) > 1e-6f ? (1.0f / w) : 1.0f;
        return {
            (p.x * m[0][0] + p.y * m[1][0] + p.z * m[2][0] + m[3][0]) * invW,
            (p.x * m[0][1] + p.y * m[1][1] + p.z * m[2][1] + m[3][1]) * invW,
            (p.x * m[0][2] + p.y * m[1][2] + p.z * m[2][2] + m[3][2]) * invW
        };
    }

    Vec3 TransformDirection(const Vec3& d) const noexcept {
        return {
            d.x * m[0][0] + d.y * m[1][0] + d.z * m[2][0],
            d.x * m[0][1] + d.y * m[1][1] + d.z * m[2][1],
            d.x * m[0][2] + d.y * m[1][2] + d.z * m[2][2]
        };
    }
};

inline Bounds3 TransformBounds(const Bounds3& localBounds, const Mat4& world) noexcept {
    const Vec3 corners[8] = {
        {localBounds.minimum.x, localBounds.minimum.y, localBounds.minimum.z},
        {localBounds.maximum.x, localBounds.minimum.y, localBounds.minimum.z},
        {localBounds.minimum.x, localBounds.maximum.y, localBounds.minimum.z},
        {localBounds.maximum.x, localBounds.maximum.y, localBounds.minimum.z},
        {localBounds.minimum.x, localBounds.minimum.y, localBounds.maximum.z},
        {localBounds.maximum.x, localBounds.minimum.y, localBounds.maximum.z},
        {localBounds.minimum.x, localBounds.maximum.y, localBounds.maximum.z},
        {localBounds.maximum.x, localBounds.maximum.y, localBounds.maximum.z}
    };
    Bounds3 result{};
    result.minimum = world.TransformPoint(corners[0]);
    result.maximum = result.minimum;
    for (int i = 1; i < 8; ++i) {
        const Vec3 pt = world.TransformPoint(corners[i]);
        result.minimum = Min(result.minimum, pt);
        result.maximum = Max(result.maximum, pt);
    }
    return result;
}

inline bool IntersectRayBounds(const Vec3& origin, const Vec3& dir, const Bounds3& bounds, float& outDistance) noexcept {
    float tmin = 0.0f;
    float tmax = (std::numeric_limits<float>::max)();
    const float o[3] = {origin.x, origin.y, origin.z};
    const float d[3] = {dir.x, dir.y, dir.z};
    const float bmin[3] = {bounds.minimum.x, bounds.minimum.y, bounds.minimum.z};
    const float bmax[3] = {bounds.maximum.x, bounds.maximum.y, bounds.maximum.z};
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-6f) {
            if (o[i] < bmin[i] || o[i] > bmax[i]) return false;
        } else {
            float invD = 1.0f / d[i];
            float t1 = (bmin[i] - o[i]) * invD;
            float t2 = (bmax[i] - o[i]) * invD;
            if (t1 > t2) std::swap(t1, t2);
            tmin = (std::max)(tmin, t1);
            tmax = (std::min)(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    outDistance = tmin;
    return true;
}

inline bool IntersectRaySphere(const Vec3& origin, const Vec3& dir, const Vec3& center, float radius, float& outDistance) noexcept {
    const Vec3 oc = Sub(origin, center);
    const float a = Dot(dir, dir);
    const float halfB = Dot(oc, dir);
    const float c = Dot(oc, oc) - radius * radius;
    const float disc = halfB * halfB - a * c;
    if (disc < 0.0f) return false;
    const float sqrtDisc = std::sqrt(disc);
    float t = (-halfB - sqrtDisc) / a;
    if (t < 0.0f) t = (-halfB + sqrtDisc) / a;
    if (t < 0.0f) return false;
    outDistance = t;
    return true;
}

inline bool IntersectRayTriangle(const Vec3& origin, const Vec3& dir,
    const Vec3& v0, const Vec3& v1, const Vec3& v2, float& outDistance) noexcept {
    const Vec3 e1 = Sub(v1, v0);
    const Vec3 e2 = Sub(v2, v0);
    const Vec3 pvec = Cross(dir, e2);
    const float det = Dot(e1, pvec);
    if (std::abs(det) < 1e-6f) return false;
    const float invDet = 1.0f / det;
    const Vec3 tvec = Sub(origin, v0);
    const float u = Dot(tvec, pvec) * invDet;
    if (u < 0.0f || u > 1.0f) return false;
    const Vec3 qvec = Cross(tvec, e1);
    const float v = Dot(dir, qvec) * invDet;
    if (v < 0.0f || u + v > 1.0f) return false;
    const float t = Dot(e2, qvec) * invDet;
    if (t < 0.0f) return false;
    outDistance = t;
    return true;
}
}
