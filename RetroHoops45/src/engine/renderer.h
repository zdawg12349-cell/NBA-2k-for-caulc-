// RetroHoops45 - 3D renderer: meshes, vertex pipeline, perspective floor, lines
//
// Pipeline per mesh: bounding-sphere frustum cull -> model*view (float) ->
// Q16 fixed matrix -> integer vertex transform (Q10 metres) -> projection with one
// integer division per vertex -> outcode trivial accept/reject -> screen-space
// back-face cull -> flat shading from a precomputed 16-step colour ramp ->
// rasterizer. Faces touching the near plane or the guard band take a float
// clipping path (rare).
#pragma once
#include <stdint.h>
#include "math3d.h"
#include "camera.h"
#include "rasterizer.h"

namespace gfx {

struct Ramp { uint16_t c[16]; };
Ramp makeRamp(int r, int g, int b);
Ramp makeRampFlat(int r, int g, int b); // emissive-ish (narrow range)

enum FaceFlags : uint8_t {
    F_DOUBLE = 1,    // no back-face culling
    F_GLASS = 2,     // 50% blended, no depth write
    F_EMISSIVE = 4,  // ignores lighting (shade 13)
    F_NOZWRITE = 8,
    F_DARK = 16,     // shade forced low (shadow side detail)
};

struct MVert { int32_t x, y, z; };          // model space, Q10 metres
struct MFace {
    uint16_t a, b, c;
    uint8_t mat;                              // material slot
    uint8_t flags;
    int16_t nx, ny, nz;                       // unit normal, Q14
};
struct Mesh {
    MVert* v = 0;
    MFace* f = 0;
    uint16_t nv = 0, nf = 0;
    m3d::Vec3 center;                         // bounding sphere (model space)
    float radius = 0;
};

// Skinned mesh: every vertex belongs to one bone; face normals are stored in
// the space of the bone of the face's first vertex. One cull + one call per
// character instead of one per body part.
struct SkinMesh {
    MVert* v = 0;
    uint8_t* vb = 0;          // bone of each vertex
    MFace* f = 0;
    uint16_t nv = 0, nf = 0;
};

constexpr int MAX_MATS = 32;
typedef const Ramp* const* MatTable;          // MAX_MATS entries

// --------------------------------------------------------------- building
class MeshBuilder {
public:
    void begin();
    int vert(const m3d::Vec3& p);
    void tri(int a, int b, int c, int mat, int flags = 0);
    void quad(int a, int b, int c, int d, int mat, int flags = 0); // a,b,c,d CCW seen from front
    // Axis-aligned box. faceMats: -X,+X,-Y,+Y,-Z,+Z (or one material if faceMats==0)
    void box(const m3d::Vec3& mn, const m3d::Vec3& mx, int mat, int flags = 0, const int* faceMats = 0);
    // Box whose bottom (y = y0) is w0 x d0 and top (y = y1) is w1 x d1, centred on cx,cz
    void taper(float cx, float cz, float y0, float y1, float w0, float d0, float w1, float d1,
               int mat, int flags = 0, int topMat = -1, int botMat = -1);
    // n-sided vertical prism / frustum around y axis
    void cylinder(const m3d::Vec3& base, float r0, float r1, float h, int sides, int mat,
                  int flags = 0, bool caps = true, int capMat = -1);
    // Low-poly sphere (lat x lon); matFn(latIdx, lonIdx) chooses material per face
    void sphere(const m3d::Vec3& c, float r, int lat, int lon, int mat, int altMat = -1, int altEvery = 0);
    // Torus around Y axis
    void torus(const m3d::Vec3& c, float R, float r, int segs, int sides, int mat);
    // apply transform to vertices added since index 'from'
    void transformFrom(int from, const m3d::Mat34& m);
    int vertexCount() const { return m_nv; }
    int faceCount() const { return m_nf; }
    void setBone(int b) { m_bone = (uint8_t)b; }
    Mesh build();
    SkinMesh buildSkin();
private:
    static constexpr int MAXV = 1400, MAXF = 1800;
    m3d::Vec3 m_v[MAXV];
    uint8_t m_vb[MAXV];
    MFace m_f[MAXF];
    int m_nv = 0, m_nf = 0;
    uint8_t m_bone = 0;
};

// Arena used for all meshes / textures created at start-up (no per-frame allocs)
void* arenaAlloc(uint32_t bytes);
// Per-game data is allocated after a mark and released by resetting to it.
uint32_t arenaMark();
void arenaReset(uint32_t mark);
uint32_t arenaUsed();
uint32_t arenaCapacity();

// -------------------------------------------------------------- rendering
void beginFrame(const Camera& cam, uint16_t* color, uint16_t* depth, int w, int h);
const Camera& camera();
void setLight(const m3d::Vec3& dirToLight, float ambient, float key, float sky);
void clearBackground(uint16_t top, uint16_t bottom);

void drawMesh(const Mesh& m, const m3d::Mat34& world, MatTable mats);
// Same, but all faces in mode (e.g. raster::M_DARKEN for shadows)
void drawMeshMode(const Mesh& m, const m3d::Mat34& world, MatTable mats, int mode);
// Skinned draw: bones[] are bone->world matrices; cull sphere in world space.
// mode -1 = per-face flags; raster::M_SHADOW with flattened bones = shadow.
void drawSkinned(const SkinMesh& m, const m3d::Mat34* bones, int nbones, const m3d::Vec3& cullCenter,
                 float cullRadius, MatTable mats, int mode = -1);
// Matrix that projects geometry onto the floor (y = h) along the light direction
m3d::Mat34 shadowFlatten(float h);
void drawLine3D(const m3d::Vec3& a, const m3d::Vec3& b, uint16_t color);
// Many depth-tested lines sharing points (each point projected once), e.g. nets
// lineColor (optional) gives each line its own colour; width 1 or 2 pixels.
void drawLines(const m3d::Vec3* pts, int npts, const uint8_t* ia, const uint8_t* ib, int nlines, uint16_t color,
               const uint16_t* lineColor = 0, int width = 1);
// Flat polygon on the floor plane (convex, CCW from above), e.g. blob shadow
void drawFloorPoly(const m3d::Vec3* pts, int n, uint16_t color, int mode);
// Project for 2D overlays / impostors. depth16 is the depth buffer key.
bool projectPoint(const m3d::Vec3& p, float* sx, float* sy, uint16_t* depth16, float* pxPerMeter);

struct FloorTexture {
    uint16_t* level[3];
    int w[3], h[3];
    float x0, z0;      // world coords of texel (0,0) of level 0
    float texel;       // metres per texel of level 0
};
void drawFloor(const FloorTexture& tex);

struct FrameStats { uint32_t meshes, meshesCulled, verts, faces, facesBack; };
extern FrameStats g_frame;

} // namespace gfx
