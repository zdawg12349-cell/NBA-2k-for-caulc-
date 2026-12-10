// RetroHoops45 - 3D math (float for gameplay/physics, fixed-point helpers for rendering)
//
// The TI-Nspire CX II CPU (ARM926EJ-S) has no FPU: every float op is a libgcc
// soft-float call (~25-60 cycles). Gameplay/physics volume is small enough to use
// floats; the per-vertex/per-pixel paths in the renderer use the fixed-point types
// below instead.
#pragma once
#include <stdint.h>

namespace m3d {

constexpr float PI = 3.14159265358979f;
constexpr float TWO_PI = 6.28318530717959f;
constexpr float DEG = PI / 180.0f;

// Table based sin/cos (1024 entries + linear interpolation). Deterministic on all
// platforms and much faster than newlib's sinf on soft-float hardware.
float fsin(float a);
float fcos(float a);
void fsincos(float a, float* s, float* c);
float fsqrt(float x);          // sqrtf wrapper (newlib, correct rounding)
float finvsqrt(float x);
float fatan2(float y, float x); // polynomial approximation (max err ~0.005 rad)
float facos(float x);

inline float fabs_(float x) { return x < 0 ? -x : x; }
inline float fmin_(float a, float b) { return a < b ? a : b; }
inline float fmax_(float a, float b) { return a > b ? a : b; }
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline int clampi(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
inline float signf(float x) { return x < 0 ? -1.0f : 1.0f; }
// wrap angle to [-PI, PI)
float wrapAngle(float a);
// move angle a toward b by at most step (shortest way)
float approachAngle(float a, float b, float step);
float approach(float a, float b, float step);

struct Vec2 {
    float x, z;
    Vec2() : x(0), z(0) {}
    Vec2(float x_, float z_) : x(x_), z(z_) {}
    Vec2 operator+(const Vec2& o) const { return Vec2(x + o.x, z + o.z); }
    Vec2 operator-(const Vec2& o) const { return Vec2(x - o.x, z - o.z); }
    Vec2 operator*(float s) const { return Vec2(x * s, z * s); }
    Vec2& operator+=(const Vec2& o) { x += o.x; z += o.z; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; z -= o.z; return *this; }
    Vec2& operator*=(float s) { x *= s; z *= s; return *this; }
    float dot(const Vec2& o) const { return x * o.x + z * o.z; }
    float len2() const { return x * x + z * z; }
    float len() const { return fsqrt(len2()); }
    Vec2 norm() const { float l = len(); return l > 1e-6f ? Vec2(x / l, z / l) : Vec2(0, 0); }
    float cross(const Vec2& o) const { return x * o.z - z * o.x; }
};

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator-() const { return Vec3(-x, -y, -z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const { return Vec3(y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x); }
    float len2() const { return x * x + y * y + z * z; }
    float len() const { return fsqrt(len2()); }
    Vec3 norm() const { float l = len(); return l > 1e-7f ? Vec3(x / l, y / l, z / l) : Vec3(0, 0, 0); }
    Vec2 xz() const { return Vec2(x, z); }
};

inline Vec3 v3(const Vec2& v, float y) { return Vec3(v.x, y, v.z); }
inline Vec3 lerp3(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

// Row-major 3x4 affine matrix: rows are (r00 r01 r02 t0), ...
// p' = R * p + t
struct Mat34 {
    float m[3][4];
    static Mat34 identity();
    static Mat34 translation(const Vec3& t);
    static Mat34 rotX(float a);
    static Mat34 rotY(float a);
    static Mat34 rotZ(float a);
    static Mat34 scale(float sx, float sy, float sz);
    // Euler YXZ (yaw, then pitch, then roll) - the order used by the skeleton
    static Mat34 eulerYXZ(float yaw, float pitch, float roll);
    Mat34 operator*(const Mat34& o) const;
    Vec3 transform(const Vec3& p) const {
        return Vec3(m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
                    m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
                    m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]);
    }
    Vec3 rotate(const Vec3& p) const {
        return Vec3(m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z,
                    m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z,
                    m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z);
    }
    Vec3 origin() const { return Vec3(m[0][3], m[1][3], m[2][3]); }
    void setOrigin(const Vec3& o) { m[0][3] = o.x; m[1][3] = o.y; m[2][3] = o.z; }
    Mat34 inverseRigid() const; // for rotation+translation (no scale)
};

// ---------------------------------------------------------------- fixed point
// Q16 matrix used by the vertex pipeline (rotation*scale in Q16, translation in Q10 metres)
struct FxMat {
    int32_t r[3][3]; // Q16
    int32_t t[3];    // Q10
};
FxMat toFx(const Mat34& m);

constexpr int Q10 = 1024;
inline int32_t toQ10(float f) { return (int32_t)(f * 1024.0f + (f >= 0 ? 0.5f : -0.5f)); }

} // namespace m3d
