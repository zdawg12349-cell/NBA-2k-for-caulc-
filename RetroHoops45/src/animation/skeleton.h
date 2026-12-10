// RetroHoops45 - 15-bone articulated skeleton
//
// Player space: +z forward, +x the player's LEFT, +y up. Each bone has a local
// Euler rotation (pitch about x, yaw about y, roll about z; applied Y*X*Z).
// Sign conventions (bind pose = standing, arms hanging, legs straight):
//   arm/thigh forward swing  = negative pitch    elbow / knee bend: elbow -, knee +
//   chest/head lean forward  = positive pitch    left arm out sideways = +roll
//   right arm out sideways   = -roll             positive yaw turns toward +x (left)
#pragma once
#include "../engine/math3d.h"

namespace anim {

enum Bone {
    PELVIS, CHEST, HEAD,
    L_UARM, L_FARM, L_HAND,
    R_UARM, R_FARM, R_HAND,
    L_THIGH, L_SHIN, L_FOOT,
    R_THIGH, R_SHIN, R_FOOT,
    NUM_BONES
};

extern const int8_t PARENT[NUM_BONES];
extern const int8_t MIRROR[NUM_BONES];   // left <-> right partner
const char* boneName(int b);

// Joint position relative to the parent joint at bind (2.0 m reference body)
m3d::Vec3 bindOffset(int bone);

struct Pose {
    float rot[NUM_BONES][3];   // pitch, yaw, roll (radians)
    m3d::Vec3 root;            // pelvis translation from bind (player space, metres)
};

void neutral(Pose& p);
void blend(Pose& out, const Pose& a, const Pose& b, float t);          // out may alias a or b
void blendMasked(Pose& out, const Pose& base, const Pose& layer, float t, uint32_t boneMask);
void mirrorPose(Pose& p);                                               // swap sides
// Upper body = chest, head, both arms
constexpr uint32_t MASK_UPPER = (1u << CHEST) | (1u << HEAD) | (1u << L_UARM) | (1u << L_FARM) | (1u << L_HAND) |
                                (1u << R_UARM) | (1u << R_FARM) | (1u << R_HAND);
constexpr uint32_t MASK_ARMS = (1u << L_UARM) | (1u << L_FARM) | (1u << L_HAND) | (1u << R_UARM) | (1u << R_FARM) | (1u << R_HAND);
constexpr uint32_t MASK_ALL = (1u << NUM_BONES) - 1;

// Forward kinematics. playerWorld includes position, facing and uniform scale.
void computeMatrices(const Pose& p, const m3d::Mat34& playerWorld, m3d::Mat34* out);

// Useful points in world space after computeMatrices
m3d::Vec3 handPoint(const m3d::Mat34* bones, bool left);   // palm centre
m3d::Vec3 headTop(const m3d::Mat34* bones);
m3d::Vec3 footPoint(const m3d::Mat34* bones, bool left);

} // namespace anim
