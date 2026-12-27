#include "hud.hpp"
using namespace geode::prelude;
static CCLabelBMFont* label(CCNode* to, char const* t, CCPoint p, float s, CCPoint a = {0, .5f}, ccColor3B c = {255, 255, 255}) { auto l = CCLabelBMFont::create(t, "bigFont.fnt"); l->setScale(s); l->setAnchorPoint(a); l->setPosition(p); l->setColor(c); to->addChild(l); return l; }
Hud* Hud::create() {
    auto h = new Hud; if (!h->init()) { delete h; return nullptr; } h->autorelease(); h->setID("hud"_spr);
    h->addChild(h->m_left = CCNode::create()); h->addChild(h->m_right = CCNode::create()); h->m_left->setVisible(false); auto w = CCDirector::get()->getWinSize(); h->m_status = label(h, "", {w.width / 2, 12}, 0.35f, {.5f, .5f}); return h;
}
void Hud::build(layout::Style s) {
    m_left->removeAllChildren(); m_rows.clear(); m_style = int(s); m_done = size_t(-1); auto win = CCDirector::get()->getWinSize(); int n = layout::rows(s); bool sub = layout::sub(s); float gap = n > 9 ? 20 : 22, x = s == layout::Style::Tight || s == layout::Style::Fine ? 88 : sub ? 72 : s == layout::Style::Wide ? 64 : 58;
    for (int i = 0; i < n; i++) { auto& r = layout::row(s, i); ccColor3B c{r.c.r, r.c.g, r.c.b}; float y = win.height - 11 - (n - 1 - i) * gap; label(m_left, r.name, {6, y}, 0.55f, {0, .5f}, c); m_rows.push_back({label(m_left, "0", {x, y}, 0.55f, {0, .5f}, c), c}); }
    float y = win.height - 11 - n * gap; m_flash = 0; m_ms = label(m_left, "", {6, y}, 0.55f); m_hz = label(m_left, "", {6, y - gap}, 0.55f); m_swift = label(m_left, "", {6, y - 2 * gap}, 0.42f, {0, .5f}, {255, 220, 90});
    m_share = label(m_left, "0.00%", {6, 36}, 0.55f); m_l = label(m_left, "0.00", {6, 14}, 0.55f); m_pct = label(m_left, "", {win.width / 2, win.height - 9}, 0.55f, {.5f, .5f});
    (m_name = label(m_left, fmt::format("Hairline, {:.0f} FPS frames", layout::rate()).c_str(), {win.width / 2, win.height - 24}, 0.42f, {.5f, .5f}, {110, 110, 110}))->setOpacity(120);
}
void Hud::say(std::vector<layout::Line> const& lines) {
    m_right->removeAllChildren(); m_say = lines.empty() ? 0 : 2.6f; auto win = CCDirector::get()->getWinSize(); float y = win.height - 40;
    for (auto& l : lines) { // built right to left so each line ends at the same edge
        auto row = CCNode::create(); float w = 0; for (auto& p : l) { auto t = label(row, p.s.c_str(), {w, 0}, 0.5f, {0, .5f}, {p.c.r, p.c.g, p.c.b}); w += t->getScaledContentWidth() + (p.s.ends_with(' ') ? 7 : 0); }
        float k = std::min(1.f, win.width * 0.45f / std::max(1.f, w)); row->setScale(k); row->setPosition({win.width - 14 - w * k, y}); m_right->addChild(row); y -= 23;
    }
}
void Hud::status(std::string const& s, ccColor3B c) { if (s != m_statusText) { m_statusText = s; m_status->setString(s.c_str()); m_status->setColor(c); } }
// A bell for a hard input as it goes by, higher the smaller its window, and a buzzer for one that cannot work.
void Hud::hear(int tick) {
    auto& s = Session::get(); auto& r = s.result.report; auto k = Mod::get()->getSettingValue<std::string>("sounds"); if (!r || r->checkpoints.empty() || k == "Off") { m_heard = size_t(-1); return; }
    size_t now = std::lower_bound(r->events.begin(), r->events.end(), tick + r->checkpoints[0].tick, [](auto& e, int t) { return e.tick < t; }) - r->events.begin();
    if (m_heard == size_t(-1) || now < m_heard) { m_heard = now; return; } // just started, or went back
    double small = 1e9; bool bad = false; for (; m_heard < now; m_heard++) if (m_heard < r->windows.size()) { auto& w = r->windows[m_heard]; if (layout::impossible(w)) bad = true; else if (w.analysed && !w.open()) small = std::min(small, s.refined() ? w.width() : double(w.ticks())); }
    auto a = FMODAudioEngine::sharedEngine(); if (bad) a->playEffect("np_buzz.ogg"_spr, 1.f, 0.f, 0.7f); // one sound a frame is enough, the worst one
    else if (small <= (k == "Every input" ? 1e8 : 3.0)) a->playEffect("np_ding.ogg"_spr, small <= 0.5 ? 1.5f : small <= 1 ? 1.33f : small <= 2 ? 1.19f : small <= 3 ? 1.06f : 0.94f, 0.f, small <= 3 ? 0.7f : 0.4f);
}
void Hud::set(PlayLayer* pl, int tick) {
    auto& s = Session::get(); auto& r = s.result.report; auto& n = s.result.numbers; auto m = Mod::get(); float dt = std::min(0.1f, CCDirector::get()->getDeltaTime());
    bool on = r && n && !r->checkpoints.empty() && m->getSettingValue<bool>("counter"); m_left->setVisible(on); auto st = s.style(); int base = r && !r->checkpoints.empty() ? r->checkpoints[0].tick : 0;
    if (m_version != s.version) { if (m_name) m_name->setString(fmt::format("Hairline, {:.0f} FPS frames", layout::rate()).c_str()); m_version = s.version; m_done = size_t(-1); m_seen = m_heard = size_t(-1); }
    hear(tick);
    if (on) {
        if (m_style != int(st)) build(st);
        bool own = pl->m_percentageLabel && pl->m_percentageLabel->isVisible(); m_pct->setVisible(!own); if (!own) m_pct->setString(fmt::format("{:.2f}%", pl->getCurrentPercent()).c_str());
        auto& e = n->rows.event; size_t done = 0; while (done < e.size() && size_t(e[done]) < r->events.size() && r->events[e[done]].tick - base < tick) done++;
        if (done != m_done) { // counts are only touched when an input was passed or the player went back
            std::vector<int> c(m_rows.size() + 1); for (size_t i = 0; i < done; i++) c[layout::rowOf(r->windows[e[i]], st)]++; bool forward = m_done != size_t(-1) && done > m_done; m_done = done;
            for (size_t i = 0; i < m_rows.size(); i++) if (auto& q = m_rows[i]; q.n != c[i]) { if (forward && c[i] > q.n) q.pulse = 1.4f; q.n = c[i]; q.count->setString(layout::group(std::to_string(c[i])).c_str()); }
            m_share->setString(fmt::format("{:.2f}%", done && done <= n->share.size() ? n->share[done - 1] * 100 : 0).c_str()); m_l->setString(layout::group(fmt::format("{:.2f}", done && done <= n->cumulative.size() ? n->cumulative[done - 1] : 0)).c_str());
            { // the input that just went by, lit up and then fading
                auto last = done ? &r->windows[e[done - 1]] : nullptr; double ms = last ? layout::ms(s.refined() ? last->width() : last->ticks()) : 0; m_swift->setString(fmt::format("Swift: {}", layout::swifts(r->events, done ? size_t(e[done - 1]) + 1 + (size_t(e[done - 1]) + 1 < r->events.size() && !r->events[size_t(e[done - 1]) + 1].down) : 0)).c_str()); m_flash = forward ? 1.6f : 0; m_ms->setString(done ? fmt::format("{:.2f}ms", ms).c_str() : ""); m_hz->setString(done ? fmt::format("{:.0f}Hz", 1000 / std::max(1e-3, ms)).c_str() : ""); }
        }
        for (auto& q : m_rows) if (q.pulse >= 0) { q.pulse -= dt * 3; float p = std::clamp(q.pulse, 0.f, 1.f); auto up = [&](GLubyte v) { return GLubyte(v + (255 - v) * p); }; q.count->setColor({up(q.c.r), up(q.c.g), up(q.c.b)}); q.count->setScale(0.55f * (1 + 0.2f * p)); }
    }
    if (on && m_flash >= 0) { m_flash -= dt; float p = std::clamp(m_flash / 1.2f, 0.f, 1.f); GLubyte v = GLubyte(130 + 125 * p), o = GLubyte(90 + 165 * p); for (auto t : {m_ms, m_hz}) { t->setColor({v, v, v}); t->setOpacity(o); } }
    bool talk = r && !r->checkpoints.empty() && m->getSettingValue<bool>("comments"); m_right->setVisible(talk);
    if (talk) {
        size_t seen = std::lower_bound(r->events.begin(), r->events.end(), tick + base, [](auto& e, int t) { return e.tick < t; }) - r->events.begin();
        if (m_seen == size_t(-1) || seen < m_seen) { m_seen = seen; say({}); }
        for (; m_seen < seen; m_seen++) if (m_seen < r->windows.size()) {
            auto l = layout::notes(*r, m_seen, st, s.refined(), int(m->getSettingValue<int64_t>("max-shift")));
            if (auto it = s.notes.find(r->events[m_seen].tick); it != s.notes.end()) l = {{{it->second, layout::kWhite}}}; // the player's own words win
            if (!l.empty()) say(l);
        }
        if (m_say > 0) { m_say -= dt; GLubyte o = GLubyte(255 * std::clamp(m_say / 0.4f, 0.f, 1.f)); for (auto row : CCArrayExt<CCNode*>(m_right->getChildren())) for (auto t : CCArrayExt<CCLabelBMFont*>(row->getChildren())) t->setOpacity(o); if (m_say <= 0) m_right->removeAllChildren(); }
    }
}
