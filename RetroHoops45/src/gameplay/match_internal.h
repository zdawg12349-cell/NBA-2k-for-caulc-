// RetroHoops45 - internal interfaces shared by the match modules
#pragma once
#include "match.h"
#include "court.h"

namespace game {

constexpr float DT = phys::TICK;
constexpr float BODY_R = 0.31f;          // player collision radius (scaled)
constexpr float PLAYER_G = 9.81f * 1.3f; // player jump gravity (slightly arcade)

inline m3d::Vec2 dirOf(float facing) { return m3d::Vec2(m3d::fsin(facing), m3d::fcos(facing)); }
inline float facingOf(const m3d::Vec2& d) { return m3d::fatan2(d.x, d.z); }
inline int otherTeam(int t) { return 1 - t; }

// ------------------------------------------------------------ match.cpp
void setPhase(Match& m, int ph);
void startClock(Match& m);
void stopClock(Match& m);
void newPossession(Match& m, int team, bool resetShotClock = true);
void resetShotClock(Match& m, float secs);
void applyQueuedSubs(Match& m);
void autoSubs(Match& m, bool force);
void recomputeMarks(Match& m);
bool isDeadBall(const Match& m);
int onCourtIndex(const Match& m, int id);  // 0..4 or -1
GPlayer* onCourt(Match& m, int team, int i);
void addStatSeconds(Match& m, float dt);
void humanAutoSwitch(Match& m);
bool isHuman(const Match& m, const GPlayer& p);
bool humanTeamIs(const Match& m, int team);

// ------------------------------------------------------------ players.cpp
void updatePlayers(Match& m);
void updatePlayerAnim(Match& m, GPlayer& p, float dt);
void setState(GPlayer& p, int s);
float maxSpeed(const Match& m, const GPlayer& p);
float jumpVelocity(const GPlayer& p, float effort);
float standingReach(const GPlayer& p);
m3d::Vec3 handsCenter(const GPlayer& p);
m3d::Vec3 handPos(const GPlayer& p, bool left);
void faceToward(GPlayer& p, const m3d::Vec2& target, float maxStep);
void separatePlayers(Match& m);
void startDribbleMove(Match& m, GPlayer& p, int move);
void startSteal(Match& m, GPlayer& p);
void startBlock(Match& m, GPlayer& p, bool contestOnly);
void startBlockToward(Match& m, GPlayer& p, bool contestOnly, const m3d::Vec2& target);
void startRebound(Match& m, GPlayer& p);
void startFoulGrab(Match& m, GPlayer& p);
void startFall(Match& m, GPlayer& p, float severity, const m3d::Vec2& pushDir);
void startReaction(Match& m, GPlayer& p, bool celebrate);
void placePlayer(GPlayer& p, const m3d::Vec2& pos, float facing);
void walkTo(GPlayer& p, const m3d::Vec2& spot, float urgency);
bool canAct(const GPlayer& p);
bool isAirborne(const GPlayer& p);

enum DribbleMove { DM_CROSSOVER, DM_BETWEEN_LEGS, DM_BEHIND_BACK, DM_SPIN, DM_HESITATION, DM_STEPBACK, NUM_DMOVES };
// ball path of a dribble move: bounce time, catch time (normalised), floor offset
// forward (m, player space), hands swap
void dribbleMovePath(int move, float* tb, float* tc, float* fwd, float* side, bool* swap);
m3d::Vec2 benchSpot(int team, int slot);

// ------------------------------------------------------------ ballctl.cpp
void updateBall(Match& m);
void giveBall(Match& m, GPlayer& p, bool caught);
void ballPositionFromHolder(Match& m);
void releaseShotBall(Match& m, GPlayer& p);
void throwPass(Match& m, GPlayer& p);
void makeLoose(Match& m, const m3d::Vec3& vel);
void deadBall(Match& m, const m3d::Vec3& at);
bool tryCatch(Match& m, GPlayer& p, float radius, bool intended);
void startPass(Match& m, GPlayer& p, int target, int type);
int choosePassTarget(Match& m, GPlayer& p, const m3d::Vec2& dir, bool lob);
float passLaneRisk(Match& m, const GPlayer& from, const GPlayer& to);
enum PassType { PT_CHEST, PT_BOUNCE, PT_OVERHEAD, PT_QUICK, PT_LOB, PT_INBOUND };

// ------------------------------------------------------------ shooting.cpp
void startShot(Match& m, GPlayer& p, bool human);
void updateShot(Match& m, GPlayer& p, bool keyDown);
int pickShotType(Match& m, GPlayer& p, bool* drive);
float shotMakeChance(Match& m, const GPlayer& p, int type, float timingQuality);
float contestFactor(Match& m, const GPlayer& shooter, float* nearest);
float greenWindow(const Match& m, const GPlayer& p, int type);
void finishShotRelease(Match& m, GPlayer& p, float timingErr);
bool isThreeAt(const Match& m, const GPlayer& p);
float aiTimingError(Match& m, const GPlayer& p, int type);
void startFreeThrow(Match& m, GPlayer& p, bool human);
bool startAlleyOop(Match& m, GPlayer& passer, GPlayer& receiver);  // false if not possible
bool canDunk(const GPlayer& p);
int shotSkill(const GPlayer& p, int type, bool three);

// ------------------------------------------------------------ rules.cpp
void checkContacts(Match& m);
void callFoul(Match& m, int fouler, int fouled, int kind, float severity);
void callViolation(Match& m, int wh, int offendingTeam, const m3d::Vec2& spot);
void updateRules(Match& m);
void onBasket(Match& m, int hoop);
void setupInbound(Match& m, int team, const m3d::Vec2& spot, bool baseline);
void updateInbound(Match& m);
void setupFreeThrows(Match& m, int shooter, int count, bool possessionAfter);
void updateFreeThrows(Match& m);
void startJumpBall(Match& m);
void updateJumpBall(Match& m);
void updateWhistle(Match& m);
void blockOrGoaltend(Match& m, GPlayer& blocker, const m3d::Vec3& hand);
void stealContact(Match& m, GPlayer& thief);
void foulGrabContact(Match& m, GPlayer& p);
void checkOutOfBounds(Match& m);
m3d::Vec2 sidelineSpot(const Match& m, const m3d::Vec2& near);
void endOfPeriod(Match& m);

// ------------------------------------------------------------ ai.cpp
void updateAI(Match& m);
void aiDeadBallPositions(Match& m);
void aiReactToShot(Match& m, GPlayer& shooter);
void aiReactToMiss(Match& m);
float aiReaction(const Match& m);

// ------------------------------------------------------------ control.cpp
void applyHumanInput(Match& m);

// ------------------------------------------------------------ scene.cpp
void updateCamera(Match& m, float dt);
void updateRefs(Match& m);
void refSignal(Match& m, int clip, const m3d::Vec2& lookAt);
void buildMatchMeshes(Match& m);
void updateNotes(Match& m, float dt);

// ------------------------------------------------------------ replay.cpp
struct Replay;
Replay* replayCreate();
void replayRecord(Match& m);
void replayBegin(Match& m, int subject);
bool replayStep(Match& m);        // advances; false when finished
void replayRender(Match& m);
void replaySkip(Match& m);
m3d::Vec3 replaySubjectPos(const Match& m);
m3d::Vec3 replayBallPos(const Match& m);

} // namespace game
