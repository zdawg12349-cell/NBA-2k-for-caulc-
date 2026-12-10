// RetroHoops45 - perspective camera (no roll, so floor rows have constant depth)
#pragma once
#include "math3d.h"

namespace gfx {

struct Camera {
    m3d::Vec3 eye;
    float yaw = 0;      // 0 looks along +z, PI along -z
    float pitch = 0;    // positive looks up
    float fovY = 0.9f;  // vertical field of view (radians)
    int vw = 320, vh = 220; // viewport
    // derived by update()
    m3d::Vec3 fwd, right, up;
    m3d::Mat34 view;    // world -> view (x right, y up, z forward)
    float focal = 1;    // pixels
    float cx = 160, cy = 110;
    void update();
    void lookAt(const m3d::Vec3& eyePos, const m3d::Vec3& target);
    // Project a world point. Returns false if behind the near plane.
    bool project(const m3d::Vec3& p, float* sx, float* sy, float* z) const;
    // Sphere visibility test (frustum incl. near plane)
    bool sphereVisible(const m3d::Vec3& c, float r) const;
};

constexpr float NEAR_Z = 0.25f;

} // namespace gfx
