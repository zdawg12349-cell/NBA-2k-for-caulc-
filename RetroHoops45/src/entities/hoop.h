// RetroHoops45 - basket structures (stanchion, arm, glass backboard, rim) and net drawing
#pragma once
#include "../engine/renderer.h"
#include "../gameplay/net.h"

namespace hoop {

void build(int homeTeam);
void renderOpaque();                       // supports, padding, frame
void renderRims(const net::Net* nets);     // both rims, bent by each net's breakaway flex (nets may be 0)
void renderGlass();                        // backboards: call after all opaque geometry
void renderNet(const net::Net& n);         // knot lines + rim hook lines

} // namespace hoop

namespace ballmodel {

void build();
// pos = centre, orient = rotation (spin integrated by the caller via spinOrientation)
void draw(const m3d::Vec3& pos, const m3d::Mat34& orient, bool shadow);
void spinOrientation(m3d::Mat34& orient, const m3d::Vec3& omega, float dt);

} // namespace ballmodel
