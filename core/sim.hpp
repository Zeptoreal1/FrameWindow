#pragma once
// Headless Geometry Dash 2.2091 physics (see sim.cpp for where the rules come from). Everything
// here is plain data: no cocos, no globals, so any number of states can be stepped on worker threads.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace sim {
inline constexpr int kTps = 240;
enum class Mode : uint8_t { Cube, Ship, Ball, Ufo, Wave, Robot, Spider, Swing };
// The solid corner of a slope (Obj::sub) from GameObject::m_slopeDirection. The game's slopeFloorTop() is true for the
// CEILING half {1, 3, 5, 6}; up to v0.4 this was read the wrong way round, which put every slope upside down.
inline int slopeCorner(int dir) { return (dir == 1 || dir == 3 || dir == 5 || dir == 6 ? 2 : 0) + (dir == 0 || dir == 3 || dir == 6 || dir == 7 ? 0 : 1); }
enum class Kind : uint8_t { Solid, Hazard, Slope, Orb, Pad, ModePortal, Gravity, Size, Speed, Dual, Teleport, SlideBlock, Force, GravityTrigger, Reverse, Rotate, TimeWarp, TeleportTrigger, Spawn };
enum class Boost : uint8_t { Yellow, Pink, Red, Blue, Green, Black, Spider, Dash, DashFlip, Teleport };
// Slope::sub: the solid corner. 0 bottom-right "/", 1 bottom-left "\", 2 top-left "/", 3 top-right "\".

struct Shape { float hw = 0, hh = 0, angle = 0, radius = 0; uint8_t sub = 0; bool operator==(Shape const&) const = default; };
struct Turn { int tick = 0; Shape to; bool operator==(Turn const&) const = default; }; // from this tick on
struct Track { int start = 0; std::vector<std::array<float, 2>> off; std::vector<Turn> turns = {}; }; // offset per tick, and every change of size or angle (rotate and scale triggers)
// SlideBlock::sub: the special blocks. 0 D (wave slides), 1 H (head), 2 J (no held jumps), 3 F (head flips gravity), 4 S (ends a dash).
// Flags: pad faces down, multi-activate, breakable, one-way, extended collision, spiked slope, orb that takes the click;
// ice, grip slope, does not carry sideways / up and down, extra sticky, reverses the player, no push when left sideways / upwards,
// a trigger that needs touching, faces left (which counts as "down" in sideways gameplay), portal into free mode,
// a trigger only another trigger sets off, an object the recorded run went through alive (see follow() in analyzer.cpp).
enum Flag : uint32_t {
    kDown = 1, kMulti = 2, kBreaks = 4, kPassable = 8, kExtended = 16, kSharp = 32, kClaims = 64, kIce = 128, kGrip = 256, kSlipX = 512, kSlipY = 1024, kTacky = 2048,
    kReverse = 4096, kNoBoostX = 8192, kNoBoostY = 16384, kTouch = 32768, kLeft = 65536, kFree = 131072, kWait = 262144, kGhost = 524288
};
// Settings only a few objects have. What a field means depends on the object.
struct Extra {
    enum : uint16_t { kTarget = 1, kSave = 2, kKeepX = 4, kKeepY = 8, kStatic = 16, kAdd = 32, kRedirect = 64, kTurnDash = 128, kPair = 256, // teleport; kPair: the old blue and orange pair
                      kRanged = 1, kRelative = 2,                 // force block
                      kEdit = 1, kOverride = 2, kNoSlide = 4,     // rotate
                      kThrough = 1, kStopSlide = 2 };             // dash orb: goes on through walls, no slide afterwards
    uint16_t flags = 0;
    uint8_t move = 0, ground = 0;   // rotate: new "up" and new travel direction, 1 up 2 down 3 left 4 right; teleport orb: gravity, as a portal's `sub`
    int id = 0;                     // force block: its force id
    float x = 0, y = 0;             // teleport: the exit; rotate: velocity factors
    float angle = 0;                // degrees, up positive: direction of a teleport's or force block's push
    float force = 0, lo = 0, hi = 0, mod = 1; // strength and limits; dash orb: speed, -, longest time in seconds, end boost
    bool operator==(Extra const&) const = default;
};
struct Obj {
    uint32_t id = 0;           // caller's identity (editor object unique id)
    Kind kind = Kind::Solid;
    uint32_t flags = 0;
    uint8_t sub = 0;           // Mode, Boost, speed index, 0/1/2 (gravity: normal/flip/toggle), or a teleport's gravity (0 keep, 1 normal, 2 flip, 3 toggle)
    float x = 0, y = 0, hw = 15, hh = 15;
    float angle = 0;           // radians; only non axis-aligned boxes
    float radius = 0;          // > 0: circle
    float arg = 0;             // teleport target y / dash angle in degrees, up positive / gravity or time warp trigger's value
    int track = -1, extra = -1;
    Shape shape() const { return {hw, hh, angle, radius, kind == Kind::Slope ? sub : uint8_t(0)}; }
    bool operator==(Obj const&) const = default;
};

inline bool isTrigger(Kind k) { return k >= Kind::GravityTrigger; }
inline bool byLine(Obj const& o) { return isTrigger(o.kind) && !(o.flags & (kTouch | kWait)); } // fires when passed
struct Link { uint32_t from = 0, to = 0; float delay = 0; bool operator==(Link const&) const = default; };  // spawn trigger `from` sets off `to` after so many ticks
struct Timed { int tick = 0; uint32_t id = 0; bool operator==(Timed const&) const = default; };             // set off at this moment by something that is not simulated
struct Exit { uint32_t id = 0; int tick = 0; float x = 0, y = 0; bool operator==(Exit const&) const = default; }; // where teleport `id` really led at that tick (random and moving exits)

struct World {
    std::vector<Obj> objs;
    std::vector<Track> tracks;
    std::vector<Extra> extras;
    std::vector<Link> links; std::vector<Timed> timed; std::vector<Exit> exits; // sorted by build(): from / tick / id and tick
    double ground = 0; // y of the level floor (90 in the game's own coordinates)
    double top = 3000, west = -30; // leaving the level upwards or backwards
    bool fixGravity = false, fixRadius = false, fixRobot = false, twoPlayer = false; // the level's own options
    bool squeeze = false;   // "enable player squeeze": being pressed between two surfaces kills. Off in most levels; always on in platformer
    bool platformer = false, reverseSync = false, easySlide = false;      // easySlide: "decrease boost slide"
    bool turned = false; // some hitbox is not axis-aligned, so the icon's rotation matters
    // 2D bucket grid. An item knows its first cell, so an object spanning several cells is reported once.
    struct Item { uint32_t obj; uint16_t c0, r0; float yl, yh; };
    static constexpr float cellW = 60; float cellH = 60;
    int cols = 0, rows = 0; float minX = 0, minY = 0;
    std::vector<uint32_t> start; std::vector<Item> items;
    uint32_t idBase = 0; std::vector<uint32_t> lut; std::vector<std::pair<uint32_t, uint32_t>> ids; // id -> index
    std::vector<uint32_t> lines; // triggers that fire when the player passes them, by x
    Obj const* find(uint32_t id) const;
    void build();
    // includes the track sweep; offsets beyond kGone mean "switched off" and are ignored
    static constexpr float kGone = 5e4f;
    void bounds(Obj const& o, float& l, float& r, float* b = nullptr, float* t = nullptr) const;
    template <class F> void query(float l, float r, float b, float t, F&& f) const {
        if (!cols || r < minX || t < minY || l > minX + cols * cellW || b > minY + rows * cellH) return;
        int ca = std::max(0, int((l - minX) / cellW)), cb = std::min(cols - 1, int((r - minX) / cellW));
        int ra = std::max(0, int((b - minY) / cellH)), rb = std::min(rows - 1, int((t - minY) / cellH));
        for (int c = ca; c <= cb; c++) for (int q = ra; q <= rb; q++) for (uint32_t k = start[c * rows + q], e = start[c * rows + q + 1]; k < e; k++) {
            auto const& i = items[k];
            if (i.yl > t || i.yh < b || c != std::max<int>(ca, i.c0) || q != std::max<int>(ra, i.r0)) continue;
            f(objs[i.obj]);
        }
    }
};

// Everything the game carries from one step to the next that its movement or collision code reads.
// Velocities are the game's own units (m_yVelocity); a step moves vy * 0.225.
struct Player {
    double x = 0, y = 15, vy = 0, robot = 1.5; // robot: boost used up so far, 1.5 is empty
    float floorY = 0, ceilY = 1e9f;            // the band flying modes, ball, spider and duals live in
    float dashAngle = 0, gravMod = 1;
    float slopeV = 0, slopeRot = 0, slopeRatio = 0, slopeY = 0, slopeOff = 0; // launch speed, angle, steepness, last snapped y, centre offset
    float far = -1e30f;                        // a teleport back does not re-arm the triggers passed before it
    float boxed = 0;                           // the hitbox a mode or size portal left behind until the next move, 0 for none
    float platV = 0, snapDx = 0;               // speed of the platform below, offset inside the last block
    float rot = 0, spin = 0, spinK = 1;        // icon angle, only kept when the level has turned hitboxes
    int flipAt = -9999, modeAt = -9999, spiderAt = -9999, slopeAt = -9999;
    uint32_t topId = 0, botId = 0, onId = 0, slopeId = 0, nextSlope = 0, rideSlope = 0, slopeSeen = 0, snapId = 0;
    uint32_t killer = 0, multiId = 0;
    std::array<uint32_t, 16> used{}; std::array<uint32_t, 4> touch{};
    uint8_t usedAt = 0, touchN = 0, touchNow = 0;
    int8_t blockD = 0, blockH = 0, blockJ = 0, blockF = 0;
    Mode mode = Mode::Cube;
    int8_t speed = 1, nextSpeed = -1;
    bool finger = false;                       // the button itself
    bool hold = false, buffered = false;       // the game's view of it: an orb or a ball's jump lets go of `hold`
    bool holdWas = false, bufferedWas = false, ringNow = false, ringSince = false, letGo = false;
    bool flip = false, mini = false, dash = false, dead = false, out = false, teleported = false;
    bool ground = true;                        // may jump
    bool standing = true, rising = false, uncapped = false, riding = false;
    bool onSlope = false, wasOnSlope = false, slopeTop = false, slopeDown = false, slopeFar = false, slopeNear = false;
    bool slopeUnder = false, sawSlope = false, turns = false, spinning = false, spinBall = false, spinSlope = false;
    // reversed and sideways gameplay
    bool left = false, side = false;           // travelling left (down when sideways), gravity along x
    float pend = 0, pendStep = 0;              // distance still owed after a reversal with "reverse sync"
    float slopeSide = 0;                       // last snapped height without the turn about the player
    // force blocks
    float fx = 0, fy = 0; int8_t forceT = 0; bool affected = false, telNow = false;
    // platformer: speed, what the buttons and slopes ask for, and what is left of older pushes
    bool holdL = false, holdR = false, leftFirst = false, ice = false, sliding = false, slick = false, slideOn = false, lastL = false, forcedL = false, forcedR = false;
    bool uphill = false, wasStanding = false, coasting = false; // coasting: speed kept from a moving platform
    int8_t slopeJumps = 0, noBoostX = 0, noBoostY = 0;
    int landAt = -9999, slideAt = -9999, slopeEnd = -9999, dashAt = -9999, deltaAt = -9999;
    uint32_t leftId = 0, rightId = 0, preId = 0, dashId = 0;
    float slopeAng = 0, rideAng = 0, drag = 0, wallV = 0, delta = 0, rideTime = 0; // slopeAng: the slope being touched, rideAng: the last one stood on
    double xv = 0, momentum = 0, slideForce = 0, vyBefore = 0, dashX = 0, dashY = 0;
    double half() const { return (mode == Mode::Wave ? 5 : mode == Mode::Spider ? 13.5 : 15) * (mini ? 0.6 : 1); }
};
struct Pend { float left = 0; uint32_t id = 0; }; // a delayed trigger: ticks to go, 0 for none
struct State { Player p[2]; int tick = 0; float dualY = 0, warp = 1, nextWarp = -1; std::array<Pend, 4> pend{}; int fired = -1; bool dual = false; bool dead() const { return p[0].dead || (dual && p[1].dead); } };

enum Button : uint8_t { kJump, kGoLeft, kGoRight };
inline char const* nameOf(int b) { return b == kGoLeft ? "left" : b == kGoRight ? "right" : "jump"; }
struct Event { int tick; bool down; bool p2 = false; double frac = 0; uint8_t button = kJump; bool operator==(Event const&) const = default; };

bool whereIs(World const& w, Obj const& o, int tick, float& x, float& y); // false: switched off
double speedOf(int i);                                  // units per second
void press(State& s, World const& w, bool down, bool p2, bool twoPlayer, int button = kJump);
inline void press(State& s, World const& w, Event const& e, bool twoPlayer) { press(s, w, e.down, e.p2, twoPlayer, e.button); }
void step(State& s, World const& w, double part = 1.0); // part of one 1/240 s tick
bool same(State const& a, State const& b);              // physically indistinguishable
}
