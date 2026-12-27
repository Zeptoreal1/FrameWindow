#include "session.hpp"
#include "deep.hpp"
#include "real.hpp"
#include <Geode/loader/Mod.hpp>
#include <sys/resource.h>
#include <unistd.h>
using namespace geode::prelude;
using namespace analysis;

Worker& Worker::get() { static auto w = new Worker(false); return *w; } // both live as long as the game
Worker& Worker::deep() { static auto w = new Worker(true); return *w; }
Worker::Worker(bool slow) : m_slow(slow) { std::thread([this] { run(); }).detach(); }
uint64_t Worker::submit(Job j) {
    std::lock_guard g(m_lock); m_job = std::move(j); m_busy = true; auto v = ++m_gen; m_wake.notify_one(); return v;
}
void Worker::cancel() { std::lock_guard g(m_lock); m_job.reset(); m_out.reset(); m_busy = false; ++m_gen; }
bool Worker::poll(Outcome& r) { std::lock_guard g(m_lock); if (!m_out) return false; r = std::move(*m_out); m_out.reset(); return r.gen == m_gen; }
void Worker::run() {
    utils::thread::setName(m_slow ? "Hairline MAX" : "Hairline"); if (m_slow) setpriority(PRIO_PROCESS, id_t(gettid()), 15); // the game always goes first
    while (true) {
        Job j; uint64_t gen;
        { std::unique_lock g(m_lock); m_wake.wait(g, [&] { return m_job.has_value(); }); j = std::move(*m_job); m_job.reset(); gen = m_gen; }
        try { work(j, gen); } catch (std::exception const& e) { log::error("analysis failed: {}", e.what()); }
        if (gen == m_gen) m_busy = false;
    }
}
static std::shared_ptr<Numbers const> numbers(Report const& r, Job const& j) {
    auto n = std::make_shared<Numbers>(); n->rows = toRows(r, j.calcRefined); if (n->rows.rows.empty()) return n;
    n->sol = nandl::solve(n->rows.rows, j.calc); n->cumulative = nandl::cumulative(n->rows.rows, j.calc);
    // share of -ln P(C) already behind the player: the percentage above the precision figure
    double c = 0; for (double p : n->sol.stats.logp) n->share.push_back((c += p) / (n->sol.stats.logP != 0 ? n->sol.stats.logP : 1));
    return n;
}
void Worker::work(Job& j, uint64_t gen) {
    auto stop = [this, gen] { return gen != m_gen.load(std::memory_order_relaxed); };
    // only this thread builds the index, so the copy handed over by the game thread can stay flat
    auto lv = std::make_shared<Level>(*j.level); lv->world.build(); j.level = lv;
    std::shared_ptr<std::vector<sim::State>> trace; std::shared_ptr<Check const> check;
    auto post = [&](Report const& given, bool final, bool nums, std::vector<Advice> adv = {}, bool advReady = false, bool noRoute = false) {
        Report r = given; if (j.measured && !j.goal) measure::apply(r.windows, *j.measured);
        Outcome o; o.gen = gen; o.level = j.level; o.report = std::make_shared<Report const>(r); o.final = final; o.advice = std::move(adv); o.adviceReady = advReady; o.noRoute = noRoute; o.trace = trace; o.check = check;
        int n = 0, d = 0; for (size_t i = 0; i < r.windows.size(); i++) { n++; d += r.windows[i].analysed && (j.mode == Kind::Quick || r.windows[i].precise); }
        o.progress = final || !n ? 1.f : float(d) / n;
        if (nums) o.numbers = numbers(r, j);
        std::lock_guard g(m_lock); if (gen == m_gen) m_out = std::move(o);
    };
    int d0 = 0, d1 = 1 << 30;
    if (j.prev && j.prevLevel) std::tie(d0, d1) = dirtyTicks(*j.prev, j.prevLevel->world, lv->world);
    if (j.trace && !j.trace->empty()) {
        trace = std::make_shared<std::vector<sim::State>>(*j.trace);
        auto c = std::make_shared<Check>(settle(lv->world, *trace, j.events, lv->twoPlayer, j.prev && j.prevLevel ? &j.prevLevel->world : nullptr, d0)); check = c; if (c->real) log::info("{} of {} recorded steps differ from the simulation; Export lists them", c->real, c->ticks);
    }
    bool noRoute = false;
    if (j.goal) {
        // the run ends at the flag: long enough at the slowest speed first, then trimmed to the exact tick
        int longest = longestTo(*lv, lv->start, *j.goal); bool wind = winding(*lv);
        auto reach = [&](std::vector<sim::Event> const& ev, double& y) {
            lv->endTick = longest; auto r = Analyzer(lv, j.quick, stop).baseline(ev);
            int i = goalTick(r, *j.goal, wind); if (i < 0) return false; lv->endTick = lv->start.tick + i; y = r.path[size_t(i)][1]; return true;
        };
        double y = 0; bool keep = !j.events.empty() && reach(j.events, y) && std::abs(y - j.goal->y) <= j.goal->tolerance && (wind || !portalsMissed(*lv, j.events, j.goal->x)); // a portal put in its way since: look again
        if (!keep) {
            Route best;
            for (int grain : {8, 4, 2}) { auto r = findRoute(*lv, lv->start, *j.goal, grain, grain == 8 ? 250 : 500, stop); if (stop()) return; if (!best.found || (r.found && r.missed < best.missed)) best = std::move(r); if (best.found && !best.missed) break; } // one that takes every portal, if there is one
            noRoute = !best.found; j.events = std::move(best.events); trace.reset(); j.prev.reset(); reach(j.events, y);
            if (!noRoute) { post(Analyzer(lv, j.quick, stop).baseline(j.events), false, false); j.events = centre(lv, j.events, j.quick, stop); if (stop()) return; reach(j.events, y); }
        }
    }
    auto inSection = [&](Report const& r, int i) { size_t k = r.events[i].tick - lv->start.tick; return k < r.path.size() && r.path[k][0] >= j.x0 && r.path[k][0] <= j.x1; };
    auto pass = [&](Params p, Report const* prev, Report& r) {
        Analyzer a(lv, p, stop); if (j.prev && j.prevLevel) a.setEdit(dirtyRange(j.prevLevel->world, lv->world)); if (trace) a.setTrace(trace, check);
        auto keep = r.windows; r = a.baseline(j.events, prev, d0, d1); if (stop()) return false;
        for (size_t i = 0; i < std::min(keep.size(), r.windows.size()); i++) r.windows[i] = keep[i];
        int from = 1 << 30, to = -1; for (int i = 0; i < int(r.events.size()); i++) if (inSection(r, i)) { from = std::min(from, r.events[i].tick); to = r.events[i].tick; }
        auto last = std::chrono::steady_clock::now();
        return a.windowsFor(r, from, to, prev, d0, d1, [&](int) { auto n = std::chrono::steady_clock::now(); if (n - last > std::chrono::milliseconds(m_slow ? 700 : 120)) { last = n; post(r, false, false, {}, false, noRoute); } });
    };
    Report r; auto prev = j.prev && !j.fresh ? j.prev.get() : nullptr;
    if (!pass(j.quick, prev, r)) return;
    post(r, j.mode == Kind::Quick && !j.adviseTarget, true, {}, false, noRoute);
    if (j.mode != Kind::Quick) {
        for (int i = 0; i < j.delayMs; i += 10) { if (stop()) return; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
        if (!pass(j.precise, prev, r)) return;
        post(r, !j.adviseTarget && !(m_slow && j.relate), true, {}, false, noRoute);
    }
    // Last, for the notes top right: what the input before does to the hardest windows.
    if (!j.adviseTarget && j.relate && !stop()) { Analyzer a(lv, j.mode != Kind::Quick ? j.precise : j.quick, stop); if (trace) a.setTrace(trace, check); if (m_slow ? a.varyFor(r, 9, 400, 9) : a.varyFor(r)) post(r, true, true, {}, false, noRoute); }
    if (j.adviseTarget) { auto a = advise(lv, r, j.adviseTarget, j.quick, j.x0, j.x1, stop); if (!stop()) post(r, true, true, std::move(a), true, noRoute); }
}

Session& Session::get() { static Session s; return s; }
nandl::Settings Session::calc() const {
    auto m = Mod::get(); nandl::Settings s; auto d = [&](char const* k) { return m->getSettingValue<double>(k); };
    s.gameFps = d("game-fps"); s.windowFps = d("window-fps"); s.respawn = d("respawn"); s.target = d("target-hours") * 3600;
    if (m->getSettingValue<bool>("use-kt")) s.kt = d("kt");
    if (m->getSettingValue<bool>("use-ku")) s.ku = d("ku");
    if (m->getSettingValue<bool>("use-kc")) s.kc = d("kc");
    return s;
}

static float degrees(GameObject* o) { return -o->getRotation(); } // up positive
static bool readTeleport(GameObject* o, TeleportPortalObject* t, GJBaseGameLayer* l, sim::Obj& out, sim::Extra& x) {
    using E = sim::Extra; auto on = [&](bool b, int f) { if (b) x.flags = uint16_t(x.flags | f); }; out.sub = uint8_t(std::clamp(t->m_gravityMode, 0, 3));
    GameObject* exit = t->m_orangePortal; if (!exit && l && t->m_targetGroupID > 0) if (auto g = l->getGroup(t->m_targetGroupID); g && g->count()) exit = static_cast<GameObject*>(g->objectAtIndex(0));
    if (o->m_objectID == 747) { if (!exit) return false; x.x = 0; x.y = float(o->getPositionY()) + t->m_teleportYOffset; on(true, E::kTarget | E::kPair | E::kKeepX); }
    else { if (exit) { auto at = exit->getRealPosition(); x.x = at.x; x.y = at.y; on(true, E::kTarget); } on(t->m_saveOffset, E::kSave); on(t->m_ignoreX, E::kKeepX); on(t->m_ignoreY, E::kKeepY); }
    if (exit) { int id = exit->m_objectID; bool portal = id == 38 || id == 747 || id == 749 || id == 2064 || id == 2902; x.angle = (exit->m_isFlipX ? 180.f : 0.f) + (portal ? 180.f : 90.f) + degrees(exit); }
    else x.angle = (o->m_isFlipX ? 180.f : 0.f) + degrees(o);
    on(t->m_redirectForceEnabled, E::kRedirect); on(t->m_staticForceEnabled, E::kStatic); on(t->m_staticForceAdditive, E::kAdd); on(t->m_redirectDash, E::kTurnDash);
    x.force = t->m_staticForce; x.mod = t->m_redirectForceMod; x.lo = t->m_redirectForceMin; x.hi = t->m_redirectForceMax; out.arg = x.y; return true;
}
// Hitbox sizes come from the game itself, at any moment: triggers may turn and scale an object.
sim::Shape readShape(GameObject* o, sim::Kind kind, float& x, float& y) {
    sim::Shape s; auto r = o->getObjectRect(); x = r.getMidX(); y = r.getMidY(); s.hw = r.size.width / 2; s.hh = r.size.height / 2;
    if (kind == sim::Kind::Slope) { s.sub = uint8_t(sim::slopeCorner(o->m_slopeDirection)); return s; } // a slope's line comes from its upright box, however it is turned
    if (float rad = o->getObjectRadius(); rad > 0) { s.radius = rad; return s; }
    if (o->m_shouldUseOuterOb) if (auto b = o->getOrientedBox()) {
        auto& c = b->m_corners; auto a = c[1] - c[0], d = c[3] - c[0]; s.hw = a.getLength() / 2; s.hh = d.getLength() / 2; s.angle = std::atan2(a.y, a.x); x = b->m_center.x; y = b->m_center.y;
    }
    return s;
}
bool readObject(GameObject* o, sim::Obj& out, GJBaseGameLayer* l, sim::Extra* extra, bool* hasExtra) {
    sim::Extra spare; bool no = false; if (!extra) extra = &spare; if (!hasExtra) hasExtra = &no; *extra = {}; *hasExtra = false; auto& x = *extra; auto& more = *hasExtra;
    if (!o) return false; static constexpr int kTriggers[] = {2066, 1917, 2900, 3022, 1935, 1268}; bool trig = std::find(std::begin(kTriggers), std::end(kTriggers), o->m_objectID) != std::end(kTriggers); if (o->m_isNoTouch && !trig) return false;
    using T = GameObjectType; using K = sim::Kind; out = {}; out.id = uint32_t(o->m_uniqueID);
    auto set = [&](K k, int sub = 0) { out.kind = k; out.sub = uint8_t(sub); };
    auto mode = [&](sim::Mode m) { set(K::ModePortal, int(m)); };
    auto orb = [&](K k, sim::Boost b) { set(k, int(b)); };
    switch (trig ? T::Decoration : o->m_objectType) { // triggers are told apart by their id
        case T::Solid: set(K::Solid); break;
        case T::Breakable: set(K::Solid); out.flags |= sim::kBreaks; break;
        case T::Hazard: case T::AnimatedHazard: set(K::Hazard); break;
        case T::Slope: set(K::Slope); if (o->m_slopeIsHazard) out.flags |= sim::kSharp; break;
        case T::CubePortal: mode(sim::Mode::Cube); break;
        case T::ShipPortal: mode(sim::Mode::Ship); break;
        case T::BallPortal: mode(sim::Mode::Ball); break;
        case T::UfoPortal: mode(sim::Mode::Ufo); break;
        case T::WavePortal: mode(sim::Mode::Wave); break;
        case T::RobotPortal: mode(sim::Mode::Robot); break;
        case T::SpiderPortal: mode(sim::Mode::Spider); break;
        case T::SwingPortal: mode(sim::Mode::Swing); break;
        case T::NormalGravityPortal: set(K::Gravity, 0); break;
        case T::InverseGravityPortal: set(K::Gravity, 1); break;
        case T::GravityTogglePortal: set(K::Gravity, 2); break;
        case T::RegularSizePortal: set(K::Size, 0); break;
        case T::MiniSizePortal: set(K::Size, 1); break;
        case T::DualPortal: set(K::Dual, 1); break;
        case T::SoloPortal: set(K::Dual, 0); break;
        case T::YellowJumpPad: orb(K::Pad, sim::Boost::Yellow); break;
        case T::PinkJumpPad: orb(K::Pad, sim::Boost::Pink); break;
        case T::RedJumpPad: orb(K::Pad, sim::Boost::Red); break;
        case T::GravityPad: orb(K::Pad, sim::Boost::Blue); break;
        case T::SpiderPad: orb(K::Pad, sim::Boost::Spider); break;
        case T::YellowJumpRing: orb(K::Orb, sim::Boost::Yellow); break;
        case T::PinkJumpRing: orb(K::Orb, sim::Boost::Pink); break;
        case T::RedJumpRing: orb(K::Orb, sim::Boost::Red); break;
        case T::GravityRing: orb(K::Orb, sim::Boost::Blue); break;
        case T::GreenRing: orb(K::Orb, sim::Boost::Green); break;
        case T::DropRing: orb(K::Orb, sim::Boost::Black); break;
        case T::SpiderOrb: orb(K::Orb, sim::Boost::Spider); break;
        case T::DashRing: orb(K::Orb, sim::Boost::Dash); out.arg = -o->getRotationX() - (o->isFlipX() ? 180.f : 0.f) - (std::abs(o->getRotationX() - o->getRotationY()) > 179 ? 180.f : 0.f); break; // mirrored by either way of doing it
        case T::GravityDashRing: orb(K::Orb, sim::Boost::DashFlip); out.arg = -o->getRotationX() - (o->isFlipX() ? 180.f : 0.f) - (std::abs(o->getRotationX() - o->getRotationY()) > 179 ? 180.f : 0.f); break; // mirrored by either way of doing it
        case T::TeleportPortal: {
            auto t = typeinfo_cast<TeleportPortalObject*>(o); if (!t) return false; set(K::Teleport); if (!readTeleport(o, t, l, out, x)) return false; more = true; break;
        }
        case T::TeleportOrb: { // the ring is its own portal: which boost it is sits in `sub`, its gravity mode does not fit there
            auto t = typeinfo_cast<TeleportPortalObject*>(o); if (!t) return false; orb(K::Orb, sim::Boost::Teleport); sim::Obj q; if (!readTeleport(o, t, l, q, x)) return false; out.arg = q.arg; x.ground = q.sub; more = true; break;
        }
        case T::Modifier: {
            int s; switch (o->m_objectID) { case 200: s = 0; break; case 201: s = 1; break; case 202: s = 2; break; case 203: s = 3; break; case 1334: s = 4; break; default: return false; }
            set(K::Speed, s); break;
        }
        default: { // the lettered special blocks
            auto fx = typeinfo_cast<EffectGameObject*>(o); int id = o->m_objectID;
            if (id == 2069 || id == 3645) {
                auto f = typeinfo_cast<ForceBlockGameObject*>(o); if (!f) return false; set(K::Force); more = true; x.id = f->m_forceID; x.force = f->m_force; x.lo = f->m_minForce; x.hi = f->m_maxForce;
                x.flags = uint16_t((f->m_forceRange ? sim::Extra::kRanged : 0) | (f->m_relativeForce ? sim::Extra::kRelative : 0)); x.angle = (f->m_relativeForce ? 0.f : 90.f + degrees(o)) + (o->m_isFlipY ? 180.f : 0.f); break;
            }
            if (fx && trig) {
                if (id == 2066) { set(K::GravityTrigger, fx->m_targetPlayer1 == fx->m_targetPlayer2 ? 0 : fx->m_targetPlayer1 ? 1 : 2); out.arg = fx->m_gravityValue; }
                else if (id == 1917) set(K::Reverse);
                else if (id == 1935) { set(K::TimeWarp); out.arg = fx->m_timeWarpTimeMod; }
                else if (id == 1268) set(K::Spawn);
                else if (id == 3022) { auto t = typeinfo_cast<TeleportPortalObject*>(o); if (!t || !readTeleport(o, t, l, out, x)) return false; auto sub = out.sub; set(K::TeleportTrigger, sub); more = true; }
                else {
                    auto r = typeinfo_cast<RotateGameplayGameObject*>(o); if (!r || r->m_channelOnly) return false; set(K::Rotate); more = true; x.move = uint8_t(std::clamp(r->m_moveDirection, 0, 4)); x.ground = uint8_t(std::clamp(r->m_groundDirection, 0, 4));
                    x.flags = uint16_t((r->m_editVelocity ? sim::Extra::kEdit : 0) | (r->m_overrideVelocity ? sim::Extra::kOverride : 0) | (r->m_dontSlide ? sim::Extra::kNoSlide : 0)); x.x = r->m_velocityModX; x.y = r->m_velocityModY;
                }
                if (fx->m_isTouchTriggered) out.flags |= sim::kTouch; else if (fx->m_isSpawnTriggered) out.flags |= sim::kWait; if (fx->m_isMultiTriggered) out.flags |= sim::kMulti; break;
            }
            int k; switch (o->m_objectID) { case 1755: k = 0; break; case 1859: k = 1; break; case 1813: k = 2; break; case 2866: k = 3; break; case 1829: k = 4; break; default: return false; }
            set(K::SlideBlock, k);
        }
    }
    if (o->m_isPassable) out.flags |= sim::kPassable;
    if (o->m_hasExtendedCollision) out.flags |= sim::kExtended;
    if ((out.kind == K::Pad || out.kind == K::Orb) && o->isFacingDown()) out.flags |= sim::kDown;
    if ((out.kind == K::Pad || out.kind == K::Orb) && o->isFacingLeft()) out.flags |= sim::kLeft;
    auto flag = [&](bool b, uint32_t f) { if (b) out.flags |= f; };
    if (out.kind == K::Solid || out.kind == K::Slope) { flag(o->m_isNonStickX, sim::kSlipX); flag(o->m_isNonStickY, sim::kSlipY); flag(o->m_isIceBlock, sim::kIce); flag(o->m_isGripSlope, sim::kGrip); flag(o->m_isExtraSticky, sim::kTacky); flag(o->m_isDontBoostX, sim::kNoBoostX); flag(o->m_isDontBoostY, sim::kNoBoostY); }
    if (auto e = typeinfo_cast<EffectGameObject*>(o)) { flag((out.kind == K::Pad || out.kind == K::Orb) && e->m_isReverse, sim::kReverse); flag((out.kind == K::ModePortal || out.kind == K::Dual) && e->m_cameraIsFreeMode, sim::kFree); }
    if (auto d = out.kind == K::Orb ? typeinfo_cast<DashRingObject*>(o) : nullptr) { more = true; x.force = d->m_dashSpeed; x.mod = d->m_endBoost; x.hi = d->m_maxDuration; x.flags = uint16_t((d->m_allowCollide ? sim::Extra::kThrough : 0) | (d->m_stopSlide ? sim::Extra::kStopSlide : 0)); }
    if (auto e = typeinfo_cast<EnhancedGameObject*>(o); e && e->m_isMultiActivate) out.flags |= sim::kMulti;
    if (auto e = typeinfo_cast<RingObject*>(o); e && e->m_claimTouch) out.flags |= sim::kClaims;
    auto q = readShape(o, out.kind, out.x, out.y); out.hw = q.hw; out.hh = q.hh; out.angle = q.angle; out.radius = q.radius; if (out.kind == K::Slope) out.sub = q.sub;
    return out.hw > 0 && out.hh > 0;
}
// Taken between two steps. Times are kept in ticks: `tick` is the state's, and the last step began one earlier.
sim::Player readPlayer(PlayerObject* p, GJBaseGameLayer* l, int tick) {
    sim::Player o; auto pos = p->getPosition(); o.x = pos.x; o.y = pos.y; o.vy = p->m_yVelocity;
    o.mode = p->m_isShip ? sim::Mode::Ship : p->m_isBall ? sim::Mode::Ball : p->m_isBird ? sim::Mode::Ufo : p->m_isDart ? sim::Mode::Wave : p->m_isRobot ? sim::Mode::Robot : p->m_isSpider ? sim::Mode::Spider : p->m_isSwing ? sim::Mode::Swing : sim::Mode::Cube;
    float s = p->m_playerSpeed; o.speed = s < 0.8f ? 0 : s < 1.0f ? 1 : s < 1.2f ? 2 : s < 1.45f ? 3 : 4;
    auto ago = [&](double t) { return t == 0 ? -9999 : tick - 1 - int(std::lround((p->m_totalTime - t) * 240)); };
    auto id = [](GameObject* g) { return g ? uint32_t(g->m_uniqueID) : 0u; }; auto uid = [](int v) { return v > 0 ? uint32_t(v) : 0u; };
    o.flipAt = ago(p->m_lastFlipTime); o.modeAt = ago(p->m_gameModeChangedTime); o.spiderAt = ago(p->m_lastSpiderFlipTime); o.slopeAt = ago(p->m_slopeStartTime);
    o.flip = p->m_isUpsideDown; o.mini = p->m_vehicleSize < 0.9f; o.ground = p->m_isOnGround; o.standing = p->m_touchingGround; o.rising = p->m_isRising; o.uncapped = p->m_isAccelerating;
    o.hold = p->m_jumpBuffered; o.buffered = p->m_stateRingJump; o.holdWas = p->m_stateJumpBuffered; o.bufferedWas = p->m_statePreJump; o.ringSince = p->m_ringJumpedSincePress; o.ringNow = p->m_touchedRing; o.letGo = p->m_touchedPad;
    o.dash = p->m_isDashing; o.dashX = p->m_dashX; o.dashY = p->m_dashY; o.dashAngle = float(p->m_dashAngle); if (o.dash) { o.dashId = id(p->m_dashRing); o.dashAt = ago(p->m_dashStartTime); } o.dead = p->m_isDead; o.out = p->m_isOutOfBounds; o.teleported = p->m_wasTeleported; o.robot = p->m_accelerationOrSpeed; o.gravMod = p->m_gravityMod;
    o.blockD = int8_t(std::clamp(p->m_stateDartSlide, 0, 2)); o.blockH = int8_t(std::clamp(p->m_stateHitHead, 0, 2)); o.blockJ = int8_t(std::clamp(p->m_stateNoAutoJump, 0, 2)); o.blockF = int8_t(std::clamp(p->m_stateFlipGravity, 0, 2));
    o.onSlope = p->m_isOnSlope; o.wasOnSlope = p->m_wasOnSlope; o.slopeV = p->m_slopeVelocity; o.slopeRot = float(p->m_slopeRotation); o.slopeRatio = float(p->m_currentSlopeYVelocity); o.slopeY = float(p->m_lastSlopeSnapY); o.slopeOff = float(p->m_slopeCenterOffset);
    o.slopeTop = p->m_isCurrentSlopeTop; o.slopeDown = p->m_slopeIsDownhill; o.slopeFar = p->m_lastSlopeSnapAtFarEdge; o.slopeNear = p->m_lastSlopeSnapAtNearEdge; o.sawSlope = !p->m_noPotentialSlope;
    o.slopeId = id(p->m_currentSlope); o.nextSlope = id(p->m_currentPotentialSlope); o.rideSlope = id(p->m_currentSlope2); o.slopeSeen = uid(p->m_collidingWithSlopeId); o.onId = id(p->m_lastGroundObject);
    o.topId = uid(p->m_lastCollisionTop); o.botId = uid(p->m_lastCollisionBottom); o.snapId = id(p->m_objectSnappedTo); o.snapDx = float(p->m_snapDistance); o.platV = float(p->m_yVelocityRelated); o.riding = p->m_isCollidingWithSlope;
    o.rot = p->getRotation(); o.spin = p->m_rotationSpeed; o.spinK = p->m_rotateSpeed; o.spinning = p->m_isRotating; o.spinBall = p->m_ballSpinning; o.spinSlope = p->m_isBallRotating;
    // reversed, sideways, force blocks
    o.left = p->m_isGoingLeft; o.side = p->m_isSideways; o.pend = float(p->m_maybeReverseSpeed); o.pendStep = float(p->m_reverseSyncStep); o.slopeSide = o.slopeY;
    o.forceT = int8_t(std::clamp(p->m_stateForce, 0, 2)); o.fx = p->m_stateForceVector.x; o.fy = p->m_stateForceVector.y; o.affected = p->m_affectedByForces; o.landAt = ago(p->m_lastLandTime); o.slopeEnd = ago(p->m_slopeEndTime);
    o.slopeAng = p->m_slopeAngleRadians; o.rideAng = p->m_slopeAngle; o.uphill = p->m_slopeSlidingMaybeRotated; o.vyBefore = p->m_yVelocityBeforeSlope;
    if (p->m_isPlatformer) {
        o.xv = p->m_platformerXVelocity; o.holdL = p->m_holdingLeft; o.holdR = p->m_holdingRight; o.leftFirst = p->m_leftPressedFirst; o.ice = p->m_isOnIce; o.sliding = p->m_isSliding; o.slick = p->m_isMoving; o.slideOn = p->m_forcedSlopeSlide;
        o.lastL = p->m_lastSlideLeft; o.forcedL = p->m_forcedSlideLeft; o.forcedR = p->m_forcedSlideRight; o.wasStanding = p->m_wasTouchingGround; o.coasting = p->m_hasPlatformMomentum; o.momentum = p->m_platformMomentum; o.slideForce = p->m_slopeSpeedBonus; o.drag = p->m_decelerationRamp;
        o.slopeJumps = int8_t(std::clamp(p->m_slopeJumpCount, 0, 100)); o.slideAt = ago(p->m_slopeJumpResetTime); o.noBoostX = int8_t(std::clamp(p->m_stateBoostX, 0, 2)); o.noBoostY = int8_t(std::clamp(p->m_stateBoostY, 0, 2));
        o.leftId = id(p->m_collidingWithLeft); o.rightId = id(p->m_collidingWithRight); o.preId = id(p->m_preLastGroundObject); o.wallV = float(p->m_scaleXRelated5); o.delta = float(p->m_scaleXRelated3); o.deltaAt = ago(p->m_lastGroundXDeltaTime); o.rideTime = float(p->m_platformRideTime);
    }
    if (auto h = p->m_holdingButtons.find(int(PlayerButton::Jump)); h != p->m_holdingButtons.end()) o.finger = h->second;
    if (((o.mode == sim::Mode::Cube || o.mode == sim::Mode::Robot) && !l->m_gameState.m_isDualMode) || l->m_gameState.m_isFreeMode) { o.floorY = 90; o.ceilY = 1e9; }
    else { o.floorY = l->getMinPortalY(); o.ceilY = l->getMaxPortalY(); }
    return o;
}

void Session::open(GJBaseGameLayer* l) {
    Worker::get().cancel(); auto v = version; *this = Session{}; version = v + 1;
    if (!l->m_level) return;
    levelName = l->m_level->m_levelName; levelKey = l->m_level->m_levelID.value(); Deep::get().adopt(*this, l->m_level);
}
// Spawn triggers matter only if something the player feels is at the end of the chain. Everything else in a level's spawn web is left out.
void Session::chains(GJBaseGameLayer* l, std::vector<SpawnTriggerGameObject*> const& spawns) {
    struct Member { EffectGameObject* o; float x; }; std::unordered_map<int, std::vector<Member>> groups; std::unordered_map<int, float> first; auto& w = base.world;
    for (auto t : spawns) if (t->m_targetGroupID > 0 && groups.try_emplace(t->m_targetGroupID).second) {
        auto& v = groups[t->m_targetGroupID]; float x0 = 1e30f; auto g = l->getGroup(t->m_targetGroupID); if (!g) continue;
        for (auto o : CCArrayExt<GameObject*>(g)) if (o && o->m_classType == GameObjectClassType::Effect) { auto e = static_cast<EffectGameObject*>(o); x0 = std::min(x0, o->getPositionX()); if (e->m_isSpawnTriggered && (o->m_objectID == 1268 || index.contains(o->m_uniqueID))) v.push_back({e, o->getPositionX()}); }
        first[t->m_targetGroupID] = x0;
    }
    std::unordered_map<int, bool> used; bool more = true; auto counts = [&](EffectGameObject* o) { return o->m_objectID == 1268 ? used.contains(o->m_uniqueID) : index.contains(o->m_uniqueID); };
    while (more) { more = false; for (auto t : spawns) if (!used.contains(t->m_uniqueID)) if (auto g = groups.find(t->m_targetGroupID); g != groups.end() && std::any_of(g->second.begin(), g->second.end(), [&](Member& m) { return counts(m.o); })) used[t->m_uniqueID] = more = true; }
    for (auto t : spawns) if (used.contains(t->m_uniqueID)) {
        sim::Obj x; sim::Extra e; bool has; if (!readObject(t, x, l, &e, &has)) continue; index[t->m_uniqueID] = w.objs.size(); w.objs.push_back(x); source.push_back(t); auto& g = groups[t->m_targetGroupID];
        for (auto& m : g) if (counts(m.o)) w.links.push_back({x.id, uint32_t(m.o->m_uniqueID), (t->m_spawnDelay + (t->m_spawnOrdered ? (m.x - first[t->m_targetGroupID]) / 311.580109f : 0)) * sim::kTps});
    }
}
void Session::snapshot(GJBaseGameLayer* l) {
    // what the run met (exits, triggers set off by others) belongs to the recording, not to the objects: it stays until there is another run
    auto start = base.start; auto exits = std::move(base.world.exits); auto timed = std::move(base.world.timed); base = {}; base.start = start; base.world.exits = std::move(exits); base.world.timed = std::move(timed); source.clear(); index.clear();
    base.world.ground = 90; if (l->m_maxGameplayY > 90) base.world.top = l->m_maxGameplayY;
    if (auto s = l->m_levelSettings) { base.world.twoPlayer = base.twoPlayer = s->m_twoPlayerMode; base.world.fixGravity = s->m_fixGravityBug; base.world.fixRadius = s->m_fixRadiusCollision; base.world.fixRobot = s->m_fixRobotJump; base.world.reverseSync = s->m_reverseSync; base.world.easySlide = s->m_decreaseBoostSlide; base.world.squeeze = s->m_enablePlayerSqueeze; base.world.platformer = l->m_isPlatformer || s->m_platformerMode; }
    std::vector<SpawnTriggerGameObject*> spawns;
    auto add = [&](GameObject* o) { sim::Obj x; sim::Extra e; bool more; if (!readObject(o, x, l, &e, &more)) return; if (x.kind == sim::Kind::Spawn) { if (auto t = typeinfo_cast<SpawnTriggerGameObject*>(o); t && t->m_remapObjects.empty()) spawns.push_back(t); return; } if (more) { x.extra = int(base.world.extras.size()); base.world.extras.push_back(e); } index[o->m_uniqueID] = base.world.objs.size(); base.world.objs.push_back(x); source.push_back(o); };
    for (auto o : CCArrayExt<GameObject*>(l->m_objects)) add(o);
    if (!spawns.empty()) this->chains(l, spawns);
    if (auto s = l->m_levelSettings) { // where the level, or its last start position, begins
        auto from = s; CCPoint at{0, 105};
        if (l->m_startPosObject && l->m_startPosObject->m_startSettings) { from = l->m_startPosObject->m_startSettings; at = l->m_startPosObject->getPosition(); }
        sim::State b; b.p[0].x = at.x; b.p[0].y = at.y; b.p[0].floorY = 90; b.p[0].mode = sim::Mode(std::clamp(from->m_startMode, 0, 7)); if (base.world.platformer && (b.p[0].mode == sim::Mode::Wave || b.p[0].mode == sim::Mode::Swing)) b.p[0].mode = sim::Mode::Cube; // as the game does
        static constexpr int8_t speeds[] = {1, 0, 2, 3, 4}; b.p[0].speed = speeds[std::clamp(int(from->m_startSpeed), 0, 4)];
        b.p[0].mini = from->m_startMini; b.p[0].flip = from->m_isFlipped; b.p[0].ground = b.p[0].standing = at.y <= 105; b.p[0].left = from->m_reverseGameplay && !base.world.platformer;
        if (b.p[0].mode != sim::Mode::Cube && b.p[0].mode != sim::Mode::Robot && !from->m_freeMode) { double h = b.p[0].mode == sim::Mode::Ball ? 240 : b.p[0].mode == sim::Mode::Spider ? 270 : 300; b.p[0].floorY = std::max(90.0, std::floor((at.y - h / 2) / 30) * 30); b.p[0].ceilY = b.p[0].floorY + h; }
        if (from->m_startDual) { b.dual = true; b.p[1] = b.p[0]; b.p[1].flip = !b.p[0].flip; }
        base.start = b;
    }
}
bool Session::refresh(GameObject* o, GJBaseGameLayer* l) {
    auto it = index.find(o->m_uniqueID); sim::Obj x; sim::Extra e; bool more; bool ok = readObject(o, x, l, &e, &more); if (ok && x.kind == sim::Kind::Spawn && it == index.end()) return false; auto& xs = base.world.extras;
    if (it == index.end()) { if (!ok) return false; if (more) { x.extra = int(xs.size()); xs.push_back(e); } index[o->m_uniqueID] = base.world.objs.size(); base.world.objs.push_back(x); source.push_back(o); return true; }
    auto& c = base.world.objs[it->second]; if (!ok) { x = c; x.y = -1e6f; }
    x.track = c.track; bool moved = false; if (ok && more) { if (c.extra < 0) { x.extra = int(xs.size()); xs.push_back(e); } else { x.extra = c.extra; moved = !(xs[c.extra] == e); xs[c.extra] = e; } } if (x == c && !moved) return false; c = x; return true;
}
void Session::analyse(int delayMs, int advise, bool fresh) {
    if (events.empty() && !goalOn) return;
    if (base.world.objs.empty() && !trace && !goalOn) return; // results brought over by MAX: the level itself has not been read yet
    auto m = Mod::get(); auto i = [&](char const* k) { return int(m->getSettingValue<int64_t>(k)); };
    Job j; auto lv = std::make_shared<Level>(base); lv->world.tracks = tracks; if (!trackOf.empty()) for (auto& o : lv->world.objs) if (auto t = trackOf.find(o.id); t != trackOf.end()) o.track = t->second;
    if (trace && !trace->empty()) { lv->start = trace->front(); lv->endTick = traceEnd; if (complete && !goalOn && !trace->back().dead()) lv->finish = trace->back().tick; }
    j.level = lv; j.events = goalOn && result.report ? result.report->events : events; if (!goalOn) j.trace = trace;
    // results stay reusable only while they come from the same inputs and settings
    if (result.report && result.level && result.report->events == j.events && result.level->finish == lv->finish) { j.prev = result.report; j.prevLevel = result.level; }
    j.quick = Params::quick(); j.precise = Params::precise(); j.quick.maxShift = j.precise.maxShift = i("max-shift");
    j.precise.lookahead = std::max(2, i("lookahead")); j.precise.adjust = i("adjust"); j.precise.refine = i("refine"); j.precise.budget = i("budget");
    bool sub = fine(); j.quick.reach = j.precise.reach = easy ? std::max(layout::kEasyReach, i("max-shift")) : 0; j.quick.fine = sub ? 4 : 0; j.precise.fine = sub ? 8 : 0; if (sub != lastFine) { j.prev.reset(); j.prevLevel.reset(); } lastFine = sub;
    // MAX: a quick look now, the real thing on its own thread. Later edits only redo what they touch, as Precise does.
    bool deep = mode == Kind::Max && fresh && !goalOn && !advise; j.mode = mode == Kind::Max || mode == Kind::Real ? Kind::Precise : mode; j.delayMs = delayMs; if (delayMs) edits++; j.x0 = x0; j.x1 = x1; if (goalOn) j.goal = goal;
    j.adviseTarget = advise; j.relate = m->getSettingValue<bool>("comments") && !Real::get().on(); j.fresh = fresh; j.calc = calc(); j.calcRefined = sub || m->getSettingValue<bool>("calc-refined");
    if (!goalOn && !advise) { findMeasured(j.events); j.measured = measured; }
    if (deep) {
        Job k = j; k.mode = Kind::Max; k.prev.reset(); k.prevLevel.reset(); auto p = Params::max(); p.maxShift = std::max(p.maxShift, i("max-shift")); p.lookahead = std::max(p.lookahead, i("lookahead")); p.adjust = std::max(p.adjust, i("adjust")); p.fine = sub ? 16 : 0; k.precise = p;
        auto pl = PlayLayer::get(); auto ed = LevelEditorLayer::get(); Deep::get().start(std::move(k), *this, pl ? pl->m_level : ed ? ed->m_level : nullptr);
        if (j.prev && result.final && !stale && !Worker::get().busy()) return; // good numbers are on screen already: they stay until MAX has better ones
    } else if (mode == Kind::Max && goalOn) j.precise.lookahead = std::max(4, j.precise.lookahead), j.precise.adjust = std::max(6, j.precise.adjust), j.precise.refine = 14;
    stale = true; gen = Worker::get().submit(std::move(j));
}
void Session::saw(std::vector<sim::Exit> exits, std::vector<sim::Timed> timed) {
    auto& w = base.world; w.exits = std::move(exits); std::erase_if(timed, [&](auto& t) { return std::any_of(w.links.begin(), w.links.end(), [&](auto& l) { return l.to == t.id; }); }); w.timed = std::move(timed); // those a spawn trigger reaches are simulated, and may come earlier or later
}
void Session::tick() {
    Outcome r; if (!Worker::get().poll(r) || r.gen != gen) return;
    if (!r.numbers) r.numbers = result.numbers;
    take(std::move(r));
}
static asp::fs::Path measuredFile(uint64_t key) { auto d = Mod::get()->getSaveDir() / "measured"; (void)file::createDirectoryAll(d); return d / fmt::format("{:016x}.win", key); }
void Session::findMeasured(std::vector<sim::Event> const& ev) {
    if (base.world.objs.empty()) return; auto key = measure::keyOf(ev, base.world); if (key == measuredKey) return; measuredKey = key; measured.reset(); std::vector<Window> w;
    if (auto d = file::readBinary(measuredFile(key)); d.isOk() && measure::load(d.unwrap(), key, ev.size(), w)) measured = std::make_shared<std::vector<Window> const>(std::move(w));
}
void Session::keep(std::vector<Window> const& w) {
    if (!result.report || w.size() != result.report->events.size()) return; findMeasured(result.report->events); auto all = measured && measured->size() == w.size() ? *measured : std::vector<Window>(w.size()); for (size_t i = 0; i < w.size(); i++) if (w[i].real) all[i] = w[i]; // a stopped one adds to what was there
    if (file::writeBinary(measuredFile(measuredKey), measure::save(measuredKey, all)).isErr()) log::warn("the measured windows could not be saved"); measured = std::make_shared<std::vector<Window> const>(std::move(all));
}
void Session::setFrac() { hasFrac = std::any_of(events.begin(), events.end(), [](auto& e) { return e.frac > 0; }); }
// Windows are shown in frames of the rate set under Simulate FPS, or of the physics (240) with 0. The formula always uses 240.
void Session::units() { auto s = Mod::get()->getSettingValue<int64_t>("screen-hz"); double r = s > 0 ? double(s) : double(sim::kTps); if (r == layout::rate()) return; layout::rate() = r; auto& me = get(); me.small = me.result.report && Mod::get()->getSettingValue<std::string>("frame-style") == "Auto" && layout::tight(me.result.report->windows); me.easy = false; me.judge(); me.version++; }
void Session::judge() { half = result.report && layout::halves(result.report->windows); least = result.report && layout::tiny(result.report->windows); }
void Session::take(Outcome r) {
    if (r.trace && trace) trace = r.trace; // already cut back to where this version of the level still matches the recording
    result = std::move(r); stale = !result.final && !result.report; version++;
    // A level of nothing but 0 and 1 frame timings gets half-frame rows, and so needs sub-frame windows.
    if (result.final && result.report && wanted() != layout::Style::Tight) { bool t = Mod::get()->getSettingValue<std::string>("frame-style") == "Auto" && layout::tight(result.report->windows); if (t != small) { small = t; if (t && !lastFine && !base.world.objs.empty()) analyse(0, 0, true); } }
    judge();
    // One where nothing is under nine frames gets the 9+ to 50+ rows, which need windows measured further out.
    if (result.final && result.report && !goalOn) if (bool z = !small && Mod::get()->getSettingValue<std::string>("frame-style") == "Auto" && layout::easy(result.report->windows); z != easy) { easy = z; if (z && !base.world.objs.empty()) analyse(); }
}
void Session::use(macro::Macro const& m, std::string const& file) {
    Worker::get().cancel(); events = m.events; fixes = m.fixes; picks = m.picks; seed = m.seed; length = m.length; complete = m.complete; notes = m.notes; macroName = m.name; macroFile = file; setFrac();
    trace.reset(); tracks.clear(); trackOf.clear(); traceEnd = 0; result = {}; goalOn = stale = small = easy = half = least = false; base.world.exits.clear(); base.world.timed.clear(); version++;
}
std::string Session::checkNotes() const {
    auto& c = result.check; if (!c || !result.level) return "";
    auto run = fmt::format("\"modVersion\": \"{}\", \"clickBetweenFrames\": {}, \"inputsInsideTicks\": {}, \"spawnTriggers\": {}, \"teleports\": {}", Mod::get()->getVersion().toVString(), Loader::get()->isModLoaded("syzzi.click_between_frames"), hasFrac, base.world.links.size(), base.world.exits.size());
    return formats::checkJson(*c, result.level->world, trace.get(), run, [this](uint32_t id) { auto i = index.find(int(id)); return i != index.end() && i->second < source.size() && source[i->second] ? source[i->second]->m_objectID : 0; });
}
void Session::removeGoal() { goalOn = stale = false; Worker::get().cancel(); result = {}; version++; }
layout::Style Session::style() const { units(); if (least && Mod::get()->getSettingValue<std::string>("frame-style") == "Auto" && layout::sub(wanted())) return layout::Style::Tiny; if (half && !small && !easy && wanted() == layout::Style::Sub) return layout::Style::Fine; if (small || easy) if (Mod::get()->getSettingValue<std::string>("frame-style") == "Auto") return small ? layout::Style::Tight : layout::Style::Wide; return wanted(); }
bool Session::fine() const { return layout::sub(wanted()) || style() == layout::Style::Tight; }
layout::Style Session::wanted() const {
    units();
    auto s = Mod::get()->getSettingValue<std::string>("frame-style"); if (s != "Auto") return s == "Whole frames" ? layout::Style::Whole : layout::Style::Sub;
    static bool cbf = Loader::get()->isModLoaded("syzzi.click_between_frames"); return cbf || hasFrac || layout::rated() ? layout::Style::Sub : layout::Style::Whole;
}
bool Session::refined() const { return fine() || Mod::get()->getSettingValue<bool>("refined"); }

Frames& Frames::get() { static Frames f; return f; }
void Frames::push() { auto n = std::chrono::steady_clock::now(); if (m_last.time_since_epoch().count()) { float d = std::chrono::duration<float, std::milli>(n - m_last).count(); if (d < 500) m_dt[m_n++ % m_dt.size()] = d; } m_last = n; }
double Frames::slowest1() const { size_t n = std::min(m_n, m_dt.size()); if (n < 30) return 0; auto d = m_dt; auto k = d.begin() + ptrdiff_t(n - 1 - n / 100); std::nth_element(d.begin(), k, d.begin() + ptrdiff_t(n)); return *k; }
double Frames::hz() {
    if (auto s = Mod::get()->getSettingValue<int64_t>("screen-hz"); s > 0) return double(s);
    if (m_age++ % 60 == 0) if (size_t n = std::min(m_n, m_dt.size()); n >= 30) { auto d = m_dt; auto k = d.begin() + ptrdiff_t(n / 2); std::nth_element(d.begin(), k, d.begin() + ptrdiff_t(n)); m_hz = 1000 / std::max(0.5f, *k); for (double r : {30., 48., 60., 72., 90., 120., 144., 165., 180., 240., 360.}) if (std::abs(m_hz / r - 1) < 0.06) m_hz = r; }
    return m_hz;
}
