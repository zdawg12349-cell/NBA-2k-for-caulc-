// RetroHoops45 - the basketball match: players, ball, rules, clocks, AI, cameras.
// Same engine for Quick Play, Franchise, Practice and the AI demo.
#pragma once
#include <stdint.h>
#include "../engine/math3d.h"
#include "../engine/renderer.h"
#include "../animation/animator.h"
#include "../entities/player_model.h"
#include "../teams/roster.h"
#include "physics.h"
#include "net.h"

namespace game {

enum Mode { MODE_QUICK = 0, MODE_FRANCHISE, MODE_PRACTICE, MODE_DEMO };
enum Difficulty { DIFF_EASY = 0, DIFF_NORMAL, DIFF_HARD };

constexpr int MAX_ROSTER = 10;
constexpr int MAX_PLAYERS = 2 * MAX_ROSTER;
constexpr int NUM_REFS = 3;

struct Config {
    int home = 0, away = 1;
    int mode = MODE_QUICK;
    int difficulty = DIFF_NORMAL;
    float quarterSec = 4 * 60;
    float halftimeSec = 45;
    bool halftimeSkippable = true;
    int humanTeam = 0;              // 0 home, 1 away, -1 AI vs AI
    bool homeUniformHome = true;
    bool awayUniformHome = false;
    uint32_t seed = 1;
    int quality = 1;                // stadium::Quality
    bool autoSubs = true;
    bool shotMeter = true;
    const roster::Player* league = 0; // league array (roster::LEAGUE_SIZE)
    bool allowLebon = false;        // Quick Play only: Cakers get LEBON
    // Franchise: lineup order (league slots, starters first) and start energy per team
    bool useOrder = false;
    uint8_t order[2][8] = {{0, 1, 2, 3, 4, 5, 6, 7}, {0, 1, 2, 3, 4, 5, 6, 7}};
    uint8_t energy[2][8] = {{100, 100, 100, 100, 100, 100, 100, 100}, {100, 100, 100, 100, 100, 100, 100, 100}};
};

// ------------------------------------------------------------------ stats
struct Box {
    uint16_t sec;                    // seconds played
    uint8_t pts, fgm, fga, tpm, tpa, ftm, fta, oreb, dreb, ast, stl, blk, tov, pf;
};

// ------------------------------------------------------------------ player
enum PState : uint8_t {
    PS_FREE,           // locomotion (dribbling if holding a live dribble)
    PS_HOLD,           // holding the ball (dribble picked up / caught)
    PS_DRIBBLE_MOVE,   // crossover etc.
    PS_SHOOT,          // jumper / fadeaway / set shot
    PS_DRIVE_FINISH,   // layup / dunk
    PS_PASS,
    PS_STEAL,
    PS_BLOCK,
    PS_REBOUND,
    PS_STUMBLE,
    PS_FALL,
    PS_GETUP,
    PS_REACT,          // celebrate / frustrated (dead ball only)
    PS_FOUL_GRAB,      // intentional foul attempt
    PS_FT,             // free throw shooter
    PS_JUMPBALL,
    PS_BENCH,
    PS_ALLEYOOP,       // cutting + jumping to catch a lob
};

enum ShotType : uint8_t {
    SH_JUMPER, SH_MOVING_JUMPER, SH_PULLUP, SH_STEPBACK, SH_FADEAWAY, SH_THREE, SH_MID, SH_CLOSE,
    SH_LAYUP, SH_REVERSE_LAYUP, SH_DUNK, SH_STANDING_DUNK, SH_FREE_THROW, SH_ALLEYOOP, SH_TIP, NUM_SHOT_TYPES
};
const char* shotTypeName(int t);

struct GPlayer {
    const roster::Player* info = 0;
    uint8_t team = 0, slot = 0;
    bool active = false, onCourt = false;
    int8_t mark = -1;                // defensive assignment (opponent player id)
    // kinematics (floor plane x,z; y = feet height while airborne)
    m3d::Vec2 pos, vel;
    float y = 0, vy = 0;
    float facing = 0;                // radians; forward = (sin, cos)
    float scale = 1;                 // body height / 2.0 m
    // state machine
    uint8_t state = PS_FREE;
    uint8_t sub = 0;                 // action variant
    bool mirror = false;             // left-handed variant of the current action
    float st = 0;                    // time in state
    float lockT = 0;                 // movement lock while animating
    m3d::Vec2 actionDir;             // e.g. lunge / drive direction
    int8_t actionTarget = -1;        // pass target / blocked shooter ...
    bool released = false;           // shot / pass released in this action
    // ball handling
    bool hasBall = false;
    bool dribbleUsed = false;        // picked up the dribble (no re-dribble)
    bool ballLeft = false;           // dribbling hand
    float holdT = 0;                 // time holding without dribbling
    float travelDist = 0;
    float paintT = 0;                // 3-second count
    // condition & stats
    float energy = 100;
    uint8_t fouls = 0;
    bool started = false;           // in the starting five
    Box box;
    float secAccum = 0;
    // intents (from human input or AI)
    m3d::Vec2 wantMove;              // desired direction * intensity (0..1)
    bool wantSprint = false;
    // AI
    float aiT = 0;
    float aiReact = 0;
    m3d::Vec2 aiSpot;
    uint8_t aiRole = 0;
    float boxOut = 0;
    // presentation
    anim::Animator an;
    m3d::Mat34 bones[anim::NUM_BONES];
    gfx::SkinMesh mesh;
    gfx::SkinMesh meshLo;
    pmodel::Look look;
    float speedNow = 0;
    // airborne arc, in normalised clip time of the current action
    float jumpH = 0, jt0 = 0, jta = 0, jt1 = 0;
    m3d::Vec2 from, to;              // action path (gather -> takeoff / landing)
    float beatenT = 0;               // reaction penalty after being beaten by a move
    float cooldown = 0;              // steal / block retry cooldown
    float wantBallT = 0;             // calling for the ball (human request)
    uint8_t dribbles = 0;            // dribbles since the catch
    int8_t ftSlot = -1;              // free-throw lane slot
    bool contactThisAction = false;  // contact already resolved for this action
    float aiJumpAt = -1;             // scheduled block / contest / rebound jump (match time)
    uint8_t aiJumpKind = 0;          // 0 block, 1 contest, 2 rebound
    float aiCutT = 0;                // off-ball cut / screen timer
    float aiNextCut = 6;
    float actionPower = 0;           // generic action parameter (jump effort, pass speed ...)
};

// ------------------------------------------------------------------ ball
enum BallMode : uint8_t { BM_HELD, BM_DRIBBLE, BM_SHOT, BM_PASS, BM_LOOSE, BM_DEAD, BM_TOSS };

struct Ball {
    phys::BallState ph;
    phys::ScoreTracker tracker;
    m3d::Mat34 orient;
    uint8_t mode = BM_DEAD;
    int8_t holder = -1;
    int8_t lastTouch = -1;
    int8_t lastTeam = -1;
    // shot info
    int8_t shooter = -1;
    int8_t shotHoop = 0;
    uint8_t shotType = 0;
    uint8_t shotPts = 2;
    bool shotGreen = false;
    bool shotTouchedRim = false;
    bool shotFouled = false;         // and-one pending
    bool tryCounts = false;          // a defensive foul away from the ball while a try is in the air: a make still counts
    bool shotBlocked = false;
    bool shotBeforeBuzzer = true;
    int8_t shotAssister = -1;
    float shotQuality = 0;
    // pass info
    int8_t passer = -1, passTarget = -1;
    uint8_t passType = 0;
    float flightT = 0;
    // dribble kinematics
    float dribbleT = 0;
    m3d::Vec3 drA, drB, drFloor;     // dribble path (hand -> floor -> hand)
    bool dribbleMove = false;
    // dead-ball placement
    m3d::Vec3 deadPos;
    // alley-oop / dunk
    int8_t dunker = -1;
    float looseT = 0;                // time the ball has been loose (anti-stall)
    m3d::Vec3 prevPos;               // position at the start of the tick
    bool shotClockViolationPending = false;
    bool reboundable = false;        // a missed shot / last free throw is loose
    bool ballLeftAtMove = false;     // dribble move: hand holding the ball at the start
    m3d::Vec3 drRel;                 // dribble: release point relative to the player
    float lastU = 0;                 // dribble phase last tick
    m3d::Vec3 passAim;               // where the pass is aimed (receiver goes there)
    uint32_t triedMask = 0;          // defenders that already went for this pass
};

// ------------------------------------------------------------------ match phases
enum Phase : uint8_t {
    PH_INTRO, PH_JUMPBALL, PH_LIVE, PH_WHISTLE, PH_INBOUND, PH_FREETHROW, PH_TIMEOUT,
    PH_QUARTER_END, PH_HALFTIME, PH_GAME_OVER
};

enum Whistle : uint8_t {
    WH_NONE, WH_FOUL, WH_SHOOTING_FOUL, WH_OFFENSIVE_FOUL, WH_INTENTIONAL, WH_OUT_OF_BOUNDS, WH_TRAVEL,
    WH_DOUBLE_DRIBBLE, WH_BACKCOURT, WH_THREE_SECONDS, WH_SHOT_CLOCK, WH_GOALTEND, WH_OFF_GOALTEND,
    WH_FT_VIOLATION, WH_BASKET_FROM_BELOW, WH_TIMEOUT, WH_JUMP
};
const char* whistleName(int w);

enum FoulKind : uint8_t { FK_REACH, FK_BLOCKING, FK_SHOOTING, FK_CHARGE, FK_PUSH, FK_INTENTIONAL, FK_ILLEGAL_SCREEN };
const char* foulName(int k);

struct Referee {
    m3d::Vec2 pos, target;
    float facing = 0;
    anim::Animator an;
    m3d::Mat34 bones[anim::NUM_BONES];
    int signalClip = -1;
};

enum Notice : uint8_t {
    N_NONE, N_GREEN, N_PERFECT, N_THREE, N_DUNK, N_BLOCK, N_STEAL, N_REBOUND, N_FOUL, N_AND_ONE,
    N_TURNOVER, N_GOOD, N_EARLY, N_LATE, N_VIOLATION, N_SHOTCLOCK, N_GAME_WINNER, N_BUZZER, N_OUT,
    N_TIMEOUT, N_SUB, N_FOULOUT, N_BONUS, N_JUMPBALL, N_OVERTIME, N_FINAL, N_GOALTEND, N_ALLEYOOP,
    N_HALFTIME, N_QUARTER, N_CUSTOM
};

struct Notification {
    uint8_t type = N_NONE;
    float t = 0;
    char text[28];
};
constexpr int MAX_NOTES = 3;

enum CameraMode : uint8_t { CAM_BROADCAST = 0, CAM_FOLLOW, CAM_BASKET, CAM_FREETHROW, CAM_REPLAY, NUM_CAMS };

// shot meter UI state (human shooter)
struct Meter {
    bool active = false;
    float fill = 0;          // 0..1.4 (1 = ideal release)
    float green = 0.05f;     // half-width of the green window
    float result = -99;      // timing error at release (shown briefly)
    float showT = 0;
    int8_t player = -1;
    bool ft = false;
};

// human input for this tick (camera-relative stick, buttons)
struct Input {
    float mx = 0, my = 0;          // stick, screen space: +x right, +y up
    bool sprint = false;
    bool shootDown = false, shootPressed = false, shootReleased = false;
    bool passPressed = false, passDown = false;
    bool movePressed = false;      // dribble move (offense) / switch player (defense)
    bool lobPressed = false;       // alley-oop / lob
    bool foulPressed = false;      // intentional foul
    bool cameraPressed = false;
};
struct ContactEv { int8_t a, b; float closing; m3d::Vec2 n; };  // n: from a to b
constexpr int MAX_CONTACTS = 12;

struct Replay;

struct Match {
    Config cfg;
    GPlayer pl[MAX_PLAYERS];
    int rosterN[2] = {0, 0};
    int8_t lineup[2][5];
    Ball ball;
    net::Net nets[2];
    Referee refs[NUM_REFS];
    gfx::SkinMesh refMesh;
    pmodel::Look refLook;
    // score & clocks
    int score[2] = {0, 0};
    uint8_t qscore[2][10];
    int quarter = 1;               // 5+ = overtime
    int teamFouls[2] = {0, 0};     // this period
    int timeouts[2] = {7, 7};
    float clock = 0, shotClock = 24;
    bool clockRun = false, shotClockOn = true;
    int poss = 0;                  // team in possession
    int arrow = 0;                 // alternating possession arrow
    int attack[2] = {1, 0};        // hoop each team attacks
    bool frontcourt = false;       // offense has established frontcourt
    // phase machine
    uint8_t phase = PH_INTRO;
    float phaseT = 0;
    uint8_t whistle = WH_NONE;
    uint8_t foulKind = 0;
    int8_t fouler = -1, fouled = -1;
    // pending restart
    int8_t inbounder = -1;
    int inboundTeam = 0;
    m3d::Vec2 inboundSpot;
    int ftShooter = -1, ftTotal = 0, ftDone = 0, ftMade = 0;
    bool ftAfterPossession = false;  // flagrant/intentional: possession after FTs
    bool ftViolation = false;
    bool clockStartsOnTouch = false;
    // human control
    int human = -1;                // controlled player id
    float switchCooldown = 0;
    Meter meter;
    // presentation
    Notification notes[MAX_NOTES];
    uint8_t camMode = CAM_BROADCAST;
    uint8_t userCam = CAM_BROADCAST;
    m3d::Vec3 camEye, camTarget;
    bool camInit = false;
    float shake = 0;
    float time = 0;                 // total elapsed (s)
    float slowmo = 1;
    Replay* replay = 0;
    bool replayActive = false;
    int lastScorer = -1;
    bool gameWinnerCheck = false;
    // stats
    int runPoints[2] = {0, 0};      // current scoring run (for AI timeouts)
    int leadChanges = 0;
    int biggestLead[2] = {0, 0};
    uint32_t rng = 1;
    bool paused = false;
    bool finished = false;
    int winner = -1;
    // practice
    bool practice = false;
    uint32_t frame = 0;
    // substitutions requested (applied at the next dead ball): {out, in}
    int8_t subQ[2][5][2];
    int subQN[2] = {0, 0};
    // assists / tip-off / restarts
    int8_t lastPasser = -1;
    float lastPassTime = -10;
    int8_t tipWinner = -1;
    int8_t jumper[2] = {-1, -1};
    bool tipped = false;
    uint8_t restart = 0;            // Restart enum (what follows the whistle)
    int restartTeam = 0;
    m3d::Vec2 restartSpot;
    bool restartBaseline = false;
    int restartShooter = -1, restartCount = 0;
    bool restartPossAfter = false;
    bool periodEndPending = false;  // clock expired with a shot in the air
    int timeoutTeam = -1;
    char whistleText[28];
    float deadT = 0;
    bool afterScore = false;
    int8_t ftLaneHuman = 0;         // lane violation by the human (+1 offense, -1 defense)
    float inboundT = 0;
    float ftResolveT = 0;
    bool firstHalfDone = false;
    // input & watchdog
    Input in;
    float stallT = 0;               // time without progress in a dead-ball phase
    int lastRimTouchTeam = -1;
    bool replays = true;
    int8_t replaySubject = -1;
    bool replayPending = false;
    bool replayForce = false;       // game winner / buzzer beater: always replayed
    float lastReplayT = -100;
    float lastShotT = -10;
    float lastOopT = -100;
    int8_t jumpBallTipTo = -1;
    bool tipJumped[2] = {false, false};
    int8_t passFakeTarget = -1;
    bool humanShotKeyBlocked = false; // shoot key must be released before the next shot
    // body contacts found by the separation pass this tick (consumed by the rules)
    ContactEv contacts[MAX_CONTACTS];
    int ncontacts = 0;
    uint32_t pairFrame[MAX_PLAYERS][MAX_PLAYERS];
};

enum Restart : uint8_t { RS_NONE, RS_INBOUND, RS_FREETHROWS, RS_JUMPBALL, RS_PERIOD_END };

// --------------------------------------------------------------- lifecycle
bool init(Match& m, const Config& cfg);          // builds rosters, meshes, arena
void releaseResources(Match& m);
void tick(Match& m);                              // fixed 1/60 s simulation step
void render(Match& m, float alpha);              // 3D scene into the current target

void setInput(Match& m, const Input& in);

// management
bool substitute(Match& m, int team, int outId, int inId);   // applies at next dead ball if live
bool callTimeout(Match& m, int team);
void skipHalftime(Match& m);                        // only when cfg.halftimeSkippable
void skipReplay(Match& m);
void enableReplays(Match& m, bool on);
bool inBonus(const Match& m, int foulingTeam);
int playerId(int team, int slot);
const char* playerName(const GPlayer& p);           // "F. LAST" or "LEBON"
void notify(Match& m, int type, const char* text = 0);

// helpers used across the gameplay modules
uint32_t rnd(Match& m);
float rndf(Match& m);
m3d::Vec3 hoopPos(const Match& m, int team);        // basket the team attacks
float distToOwnTarget(const Match& m, const GPlayer& p);
bool isOffense(const Match& m, const GPlayer& p);
GPlayer* ballHandler(Match& m);
int teamOf(int id);

} // namespace game
