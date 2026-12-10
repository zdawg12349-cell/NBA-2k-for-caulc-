// RetroHoops45 - court geometry (metres). World: x = court length, y = up,
// z = court width (+z toward the broadcast camera / near sideline).
#pragma once
#include "../engine/math3d.h"

namespace court {

constexpr float HALF_LEN = 14.325f;          // 94 ft
constexpr float HALF_WID = 7.62f;            // 50 ft
constexpr float RIM_H = 3.048f;              // 10 ft
constexpr float RIM_R = 0.2286f;             // inner radius (18 in diameter)
constexpr float RIM_TUBE = 0.0095f;          // tube radius
constexpr float RIM_RC = RIM_R + RIM_TUBE;   // tube centre-line radius
constexpr float BOARD_FACE = 13.105f;        // |x| of backboard front face (4 ft from baseline)
constexpr float BOARD_THICK = 0.05f;
constexpr float BOARD_HALF_W = 0.915f;       // 72 in wide
constexpr float BOARD_BOTTOM = 2.90f;
constexpr float BOARD_TOP = 3.97f;           // 42 in tall
constexpr float BASKET_X = BOARD_FACE - 0.15f - RIM_RC; // rim centre |x|
constexpr float BALL_R = 0.120f;             // 9.4 in diameter
constexpr float THREE_R = 7.24f;             // 23.75 ft arc
constexpr float THREE_CORNER = 6.71f;        // 22 ft corners (|z| of corner lines)
constexpr float LANE_HALF = 2.44f;           // 16 ft lane
constexpr float FT_LINE = HALF_LEN - 5.79f;  // |x| of free-throw line (19 ft from baseline)
constexpr float FT_R = 1.83f;
constexpr float CENTER_R = 1.83f;
constexpr float CENTER_R_IN = 0.61f;
constexpr float RESTRICTED_R = 1.22f;

// Basket centre for hoop index (0 = left/-x, 1 = right/+x)
inline m3d::Vec3 basketPos(int hoop) { return m3d::Vec3(hoop ? BASKET_X : -BASKET_X, RIM_H, 0.0f); }
inline float hoopSign(int hoop) { return hoop ? 1.0f : -1.0f; }

// Is a floor point (x,z) beyond the 3-point line relative to hoop?
inline bool isThree(float x, float z, int hoop) {
    float bx = hoop ? BASKET_X : -BASKET_X;
    float dx = x - bx;
    float az = z < 0 ? -z : z;
    // corner region: the straight corner lines run until the arc meets them
    float cornerReach = 2.72f; // sqrt(THREE_R^2 - THREE_CORNER^2) m from basket centre
    bool towardBaseline = hoop ? (dx > -cornerReach) : (dx < cornerReach);
    if (towardBaseline && az >= THREE_CORNER) return true;
    if (towardBaseline && az < THREE_CORNER) return false;
    return dx * dx + z * z > THREE_R * THREE_R;
}
inline bool inBounds(float x, float z) { return x > -HALF_LEN && x < HALF_LEN && z > -HALF_WID && z < HALF_WID; }
// In the painted lane of hoop?
inline bool inPaint(float x, float z, int hoop) {
    float ax = hoop ? x : -x;
    return ax > FT_LINE && ax < HALF_LEN && z > -LANE_HALF && z < LANE_HALF;
}
inline float distToBasket(float x, float z, int hoop) {
    float bx = hoop ? BASKET_X : -BASKET_X;
    return m3d::fsqrt((x - bx) * (x - bx) + z * z);
}

} // namespace court
