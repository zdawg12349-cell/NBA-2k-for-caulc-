// RetroHoops45 - camera implementation
#include "camera.h"

using namespace m3d;

namespace gfx {

void Camera::update() {
    float sy, cyw, sp, cp;
    fsincos(yaw, &sy, &cyw);
    fsincos(pitch, &sp, &cp);
    fwd = Vec3(sy * cp, sp, cyw * cp);
    right = Vec3(-cyw, 0, sy);           // fwd x worldUp, normalised (no roll)
    up = right.cross(fwd);
    view.m[0][0] = right.x; view.m[0][1] = right.y; view.m[0][2] = right.z;
    view.m[1][0] = up.x;    view.m[1][1] = up.y;    view.m[1][2] = up.z;
    view.m[2][0] = fwd.x;   view.m[2][1] = fwd.y;   view.m[2][2] = fwd.z;
    view.m[0][3] = -right.dot(eye);
    view.m[1][3] = -up.dot(eye);
    view.m[2][3] = -fwd.dot(eye);
    float t = fsin(fovY * 0.5f) / fcos(fovY * 0.5f);
    focal = (vh * 0.5f) / t;
    cx = vw * 0.5f;
    cy = vh * 0.5f;
}

void Camera::lookAt(const Vec3& eyePos, const Vec3& target) {
    eye = eyePos;
    Vec3 d = target - eyePos;
    float h = fsqrt(d.x * d.x + d.z * d.z);
    yaw = fatan2(d.x, d.z);
    pitch = fatan2(d.y, h);
    update();
}

bool Camera::project(const Vec3& p, float* sx, float* sy, float* z) const {
    Vec3 v = view.transform(p);
    if (v.z < NEAR_Z) return false;
    float iz = 1.0f / v.z;
    *sx = cx + focal * v.x * iz;
    *sy = cy - focal * v.y * iz;
    *z = v.z;
    return true;
}

bool Camera::sphereVisible(const Vec3& c, float r) const {
    Vec3 v = view.transform(c);
    if (v.z + r < NEAR_Z) return false;
    if (v.z - r > 90.0f) return false;
    // side planes: |x| <= z * (cx/focal) with radius margin
    float kx = cx / focal, ky = cy / focal;
    float nx = fsqrt(1 + kx * kx), ny = fsqrt(1 + ky * ky);
    if (v.x - r * nx > v.z * kx) return false;
    if (-v.x - r * nx > v.z * kx) return false;
    if (v.y - r * ny > v.z * ky) return false;
    if (-v.y - r * ny > v.z * ky) return false;
    return true;
}

} // namespace gfx
