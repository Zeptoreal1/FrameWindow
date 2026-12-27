#include "mender.hpp"
#include "library.hpp"
#include <sys/resource.h>
using namespace geode::prelude;
static void note(std::string const& t, NotificationIcon i = NotificationIcon::Info) { Notification::create(t, i, 4.f)->show(); }
Mender& Mender::get() { static auto m = new Mender; return *m; }
void Mender::offer(PlayLayer* l, std::shared_ptr<macro::Macro> m, float died) {
    if (m_running || !m || m->events.empty() || !m->fixes.empty() || died >= 99.9f) return; auto& s = Session::get(); if (s.base.world.objs.empty() || s.base.world.platformer) return;
    float end = l->m_levelLength; for (auto o : CCArrayExt<GameObject*>(l->m_objects)) if (o && o->m_objectID == 3600) end = std::min(end, o->getPositionX()); if (end <= s.base.start.p[0].x + 60) return;
    m_macro = *m; m_end = end; m_level = s.base; m_level.world.tracks = s.tracks; for (auto& o : m_level.world.objs) if (auto t = s.trackOf.find(o.id); t != s.trackOf.end()) o.track = t->second;
    bool from = l->m_startPosObject; // a macro of the whole level cannot work from the middle, however it is timed
    createQuickPopup("Fix macro", fmt::format("This macro died at <cr>{:.1f}%</c>. {}\n<cg>Fix</c> looks for small changes to its timing that get it through, and saves them as a new macro.", died, from ? "The level begins at a <cy>start position</c>: remove those first if the macro is for the whole level." : "It was not recorded here, so its timing may be a little off."), "Cancel", "Fix", 380.f, [this](FLAlertLayer*, bool yes) { if (yes) start(); });
}
void Mender::start() {
    if (m_running) return; m_running = true; m_far = 0; m_job = std::make_shared<Shared>(); if (!m_driven) { m_driven = true; CCDirector::get()->getScheduler()->scheduleUpdateForTarget(this, 0, false); }
    note("Fixing the macro. You can go on playing or leave the level");
    std::thread([job = m_job, level = std::move(m_level), ev = m_macro.events, end = m_end]() mutable {
        setpriority(PRIO_PROCESS, 0, 10); level.world.build(); float x0 = float(level.start.p[0].x); int stop = ev.back().tick + 60 * sim::kTps;
        job->out = mend::repair(level, ev, end, stop, 20, 3000, [job] { return job->stop.load(); }, [&](float x) { job->far = std::clamp((x - x0) / (end - x0), 0.f, 1.f); }); job->done = true;
    }).detach();
}
void Mender::update(float) {
    if (!m_running) return; m_far = m_job->far; if (!m_job->done) return; m_running = false; auto r = std::move(m_job->out); m_job.reset(); Session::get().version++;
    if (r.whole && !r.moved && !r.added && !r.dropped) return note("The timing looks right already. Something else in the level differs", NotificationIcon::Warning);
    if (!r.whole) { float x0 = float(Session::get().base.start.p[0].x); return note(fmt::format("Could not fix it. The best try got to {:.0f}%", std::clamp((r.x - x0) / std::max(1.f, m_end - x0), 0.f, 1.f) * 100), NotificationIcon::Error); }
    macro::Macro m = m_macro; m.events = std::move(r.events); m.length = m.events.back().tick + 1; m.fixes.clear(); m.picks.clear(); m.created = 0; m.name = m_macro.name + " fixed"; std::string file;
    if (!Library::get().add(m, file)) return note("The fixed macro could not be saved", NotificationIcon::Error);
    note(fmt::format("Macro fixed: {} inputs moved{}. It is in your macros", r.moved, r.added || r.dropped ? fmt::format(", {} taps added, {} left out", r.added, r.dropped) : ""), NotificationIcon::Success);
}
