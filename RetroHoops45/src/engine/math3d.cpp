// RetroHoops45 - 3D math implementation
#include "math3d.h"
#include <math.h>

namespace m3d {

static float s_sinTab[1025];
static bool s_tabInit = false;

static void initTab() {
    for (int i = 0; i <= 1024; ++i) s_sinTab[i] = (float)sin((double)i * (2.0 * 3.14159265358979323846 / 1024.0));
    s_tabInit = true;
}

float fsin(float a) {
    if (!s_tabInit) initTab();
    float f = a * (1024.0f / TWO_PI);
    // floor without libm
    int i = (int)f;
    if (f < 0 && (float)i != f) --i;
    float frac = f - (float)i;
    int idx = i & 1023;
    return s_sinTab[idx] + (s_sinTab[idx + 1] - s_sinTab[idx]) * frac;
}

float fcos(float a) { return fsin(a + PI * 0.5f); }

void fsincos(float a, float* s, float* c) { *s = fsin(a); *c = fsin(a + PI * 0.5f); }

float fsqrt(float x) { return x <= 0 ? 0.0f : sqrtf(x); }
float finvsqrt(float x) { return x <= 1e-12f ? 0.0f : 1.0f / sqrtf(x); }

float fatan2(float y, float x) {
    // Polynomial atan approximation, max error ~0.0038 rad.
    float ax = fabs_(x), ay = fabs_(y);
    if (ax < 1e-9f && ay < 1e-9f) return 0.0f;
    float mn = ax < ay ? ax : ay, mx = ax < ay ? ay : ax;
    float a = mn / mx;
    float s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = 1.57079637f - r;
    if (x < 0) r = 3.14159274f - r;
    if (y < 0) r = -r;
    return r;
}

float facos(float x) {
    x = clampf(x, -1.0f, 1.0f);
    return fatan2(fsqrt(1.0f - x * x), x);
}

float wrapAngle(float a) {
    while (a >= PI) a -= TWO_PI;
    while (a < -PI) a += TWO_PI;
    return a;
}

float approachAngle(float a, float b, float step) {
    float d = wrapAngle(b - a);
    if (d > step) d = step;
    else if (d < -step) d = -step;
    return wrapAngle(a + d);
}

float approach(float a, float b, float step) {
    if (a < b) { a += step; if (a > b) a = b; }
    else { a -= step; if (a < b) a = b; }
    return a;
}

Mat34 Mat34::identity() {
    Mat34 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j) r.m[i][j] = (i == j) ? 1.0f : 0.0f;
    return r;
}
Mat34 Mat34::translation(const Vec3& t) {
    Mat34 r = identity();
    r.m[0][3] = t.x; r.m[1][3] = t.y; r.m[2][3] = t.z;
    return r;
}
Mat34 Mat34::rotX(float a) {
    float s, c; fsincos(a, &s, &c);
    Mat34 r = identity();
    r.m[1][1] = c; r.m[1][2] = -s;
    r.m[2][1] = s; r.m[2][2] = c;
    return r;
}
Mat34 Mat34::rotY(float a) {
    float s, c; fsincos(a, &s, &c);
    Mat34 r = identity();
    r.m[0][0] = c; r.m[0][2] = s;
    r.m[2][0] = -s; r.m[2][2] = c;
    return r;
}
Mat34 Mat34::rotZ(float a) {
    float s, c; fsincos(a, &s, &c);
    Mat34 r = identity();
    r.m[0][0] = c; r.m[0][1] = -s;
    r.m[1][0] = s; r.m[1][1] = c;
    return r;
}
Mat34 Mat34::scale(float sx, float sy, float sz) {
    Mat34 r = identity();
    r.m[0][0] = sx; r.m[1][1] = sy; r.m[2][2] = sz;
    return r;
}
Mat34 Mat34::eulerYXZ(float yaw, float pitch, float roll) {
    // R = Ry(yaw) * Rx(pitch) * Rz(roll), expanded
    float sy, cy, sp, cp, sr, cr;
    fsincos(yaw, &sy, &cy);
    fsincos(pitch, &sp, &cp);
    fsincos(roll, &sr, &cr);
    Mat34 r;
    r.m[0][0] = cy * cr + sy * sp * sr; r.m[0][1] = -cy * sr + sy * sp * cr; r.m[0][2] = sy * cp; r.m[0][3] = 0;
    r.m[1][0] = cp * sr;                r.m[1][1] = cp * cr;                 r.m[1][2] = -sp;     r.m[1][3] = 0;
    r.m[2][0] = -sy * cr + cy * sp * sr; r.m[2][1] = sy * sr + cy * sp * cr; r.m[2][2] = cy * cp; r.m[2][3] = 0;
    return r;
}
Mat34 Mat34::operator*(const Mat34& o) const {
    Mat34 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) {
            float v = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
            if (j == 3) v += m[i][3];
            r.m[i][j] = v;
        }
    }
    return r;
}
Mat34 Mat34::inverseRigid() const {
    Mat34 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = m[j][i];
    for (int i = 0; i < 3; ++i)
        r.m[i][3] = -(r.m[i][0] * m[0][3] + r.m[i][1] * m[1][3] + r.m[i][2] * m[2][3]);
    return r;
}

FxMat toFx(const Mat34& m) {
    FxMat f;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            float v = m.m[i][j] * 65536.0f;
            f.r[i][j] = (int32_t)(v + (v >= 0 ? 0.5f : -0.5f));
        }
        f.t[i] = toQ10(m.m[i][3]);
    }
    return f;
}

} // namespace m3d
