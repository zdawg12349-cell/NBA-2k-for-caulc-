// RetroHoops45 - skeleton forward kinematics and pose maths
#include "skeleton.h"
#include <string.h>

using namespace m3d;

namespace anim {

const int8_t PARENT[NUM_BONES] = {
    -1, PELVIS, CHEST,
    CHEST, L_UARM, L_FARM,
    CHEST, R_UARM, R_FARM,
    PELVIS, L_THIGH, L_SHIN,
    PELVIS, R_THIGH, R_SHIN,
};

const int8_t MIRROR[NUM_BONES] = {
    PELVIS, CHEST, HEAD,
    R_UARM, R_FARM, R_HAND,
    L_UARM, L_FARM, L_HAND,
    R_THIGH, R_SHIN, R_FOOT,
    L_THIGH, L_SHIN, L_FOOT,
};

static const char* const NAMES[NUM_BONES] = {
    "pelvis", "chest", "head", "luarm", "lfarm", "lhand", "ruarm", "rfarm", "rhand",
    "lthigh", "lshin", "lfoot", "rthigh", "rshin", "rfoot",
};
const char* boneName(int b) { return (b >= 0 && b < NUM_BONES) ? NAMES[b] : "?"; }

static const float OFFS[NUM_BONES][3] = {
    {0, 1.02f, 0},          // pelvis (hip centre)
    {0, 0.10f, 0},          // chest (lower spine)
    {0, 0.56f, 0},          // head (top of neck)
    {0.205f, 0.48f, 0},     // left shoulder
    {0, -0.32f, 0},         // left elbow
    {0, -0.28f, 0},         // left wrist
    {-0.205f, 0.48f, 0},    // right shoulder
    {0, -0.32f, 0},
    {0, -0.28f, 0},
    {0.105f, -0.04f, 0},    // left hip joint
    {0, -0.47f, 0},         // left knee
    {0, -0.46f, 0},         // left ankle
    {-0.105f, -0.04f, 0},
    {0, -0.47f, 0},
    {0, -0.46f, 0},
};

Vec3 bindOffset(int b) { return Vec3(OFFS[b][0], OFFS[b][1], OFFS[b][2]); }

void neutral(Pose& p) {
    for (int i = 0; i < NUM_BONES; ++i) p.rot[i][0] = p.rot[i][1] = p.rot[i][2] = 0;
    p.root = Vec3(0, 0, 0);
}

void blend(Pose& out, const Pose& a, const Pose& b, float t) {
    for (int i = 0; i < NUM_BONES; ++i)
        for (int k = 0; k < 3; ++k) out.rot[i][k] = a.rot[i][k] + (b.rot[i][k] - a.rot[i][k]) * t;
    out.root = a.root + (b.root - a.root) * t;
}

void blendMasked(Pose& out, const Pose& base, const Pose& layer, float t, uint32_t mask) {
    for (int i = 0; i < NUM_BONES; ++i) {
        if (mask & (1u << i))
            for (int k = 0; k < 3; ++k) out.rot[i][k] = base.rot[i][k] + (layer.rot[i][k] - base.rot[i][k]) * t;
        else if (&out != &base)
            for (int k = 0; k < 3; ++k) out.rot[i][k] = base.rot[i][k];
    }
    if (mask & 1u) out.root = base.root + (layer.root - base.root) * t;
    else out.root = base.root;
}

void mirrorPose(Pose& p) {
    Pose q = p;
    for (int i = 0; i < NUM_BONES; ++i) {
        int m = MIRROR[i];
        q.rot[i][0] = p.rot[m][0];     // pitch unchanged
        q.rot[i][1] = -p.rot[m][1];    // yaw and roll flip
        q.rot[i][2] = -p.rot[m][2];
    }
    q.root.x = -p.root.x;
    p = q;
}

void computeMatrices(const Pose& p, const Mat34& world, Mat34* out) {
    for (int i = 0; i < NUM_BONES; ++i) {
        Mat34 local = Mat34::eulerYXZ(p.rot[i][1], p.rot[i][0], p.rot[i][2]);
        Vec3 o = bindOffset(i);
        if (i == PELVIS) o += p.root;
        local.setOrigin(o);
        out[i] = (PARENT[i] < 0) ? world * local : out[PARENT[i]] * local;
    }
}

Vec3 handPoint(const Mat34* b, bool left) { return b[left ? L_HAND : R_HAND].transform(Vec3(0, -0.085f, 0.01f)); }
Vec3 headTop(const Mat34* b) { return b[HEAD].transform(Vec3(0, 0.29f, 0)); }
Vec3 footPoint(const Mat34* b, bool left) { return b[left ? L_FOOT : R_FOOT].transform(Vec3(0, -0.05f, 0.06f)); }

} // namespace anim
