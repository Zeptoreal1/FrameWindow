#include "overlay.hpp"
using namespace geode::prelude;

Overlay* Overlay::create(GJBaseGameLayer* l) {
    auto o = new Overlay; if (!o->init()) { delete o; return nullptr; } o->autorelease();
    o->m_layer = l; o->setID("overlay"_spr); o->addChild(o->m_path = CCDrawNode::create()); o->addChild(o->m_marks = CCNode::create());
    o->m_path->m_bUseArea = false; // the node has no size of its own; never cull it
    o->m_death = CCSprite::create("np_death.png"_spr); o->m_flag = CCSprite::create("np_flag.png"_spr);
    if (o->m_death) { o->m_death->setVisible(false); o->addChild(o->m_death, 2); }
    if (o->m_flag) { o->m_flag->setVisible(false); o->m_flag->setAnchorPoint({0.2f, 0.f}); o->addChild(o->m_flag, 3); }
    o->scheduleUpdate(); return o;
}
int Overlay::hitMarker(CCPoint p) const {
    int best = -1; float d = 12 * 12; for (auto& h : m_hits) { float q = (h[0] - p.x) * (h[0] - p.x) + (h[1] - p.y) * (h[1] - p.y); if (q < d) { d = q; best = int(h[2]); } } return best;
}
void Overlay::update(float) {
    auto& s = Session::get(); s.tick();
    bool on = !hide && Mod::get()->getSettingValue<bool>("overlay"); this->setVisible(on); if (!on) return;
    float zoom = m_layer->m_objectLayer->getScale(); auto win = CCDirector::get()->getWinSize();
    float a = m_layer->m_objectLayer->convertToNodeSpace({0, 0}).x, b = m_layer->m_objectLayer->convertToNodeSpace({win.width, 0}).x; if (a > b) std::swap(a, b);
    // Rebuild only when the data changed, another input was passed, or the view left the prepared strip. In between, the line just grows.
    auto& r = s.result.report; int d = due(); bool fine = s.refined();
    if (m_version != s.version || m_due != d || m_sel != selected || m_fine != fine || a < m_x0 || b > m_x1 || std::abs(zoom / m_zoom - 1) > 0.03f) {
        if (m_version == s.version && d == m_due + 1) m_pop = 1;
        float pad = (b - a) * 0.25f; m_x0 = a - pad; m_x1 = b + pad; m_zoom = zoom; m_version = s.version; m_due = d; m_sel = selected; m_fine = fine; draw(m_x0, m_x1, zoom);
    } else if (r && !r->checkpoints.empty() && maxTick < (1 << 30)) { int to = std::min(maxTick - r->checkpoints[0].tick, int(r->path.size()) - 1); if (to >= m_drawn + 4) { line(m_drawn, to, std::max(0.45f, 0.5f / zoom)); m_drawn = to; } else if (to < m_drawn - 4) m_version = -1; }
    if (m_pop > 0 && !m_pool.empty() && m_newest >= 0) { m_pop = std::max(0.f, m_pop - CCDirector::get()->getDeltaTime() * 6); auto& m = m_pool[m_newest]; float k = m_newScale * (1 + 0.5f * m_pop); m.ring->setScale(k); m.edge->setScale(k); }
    if (m_flag) { m_flag->setVisible(editor && s.goalOn); m_flag->setScale(std::max(1.f, 0.7f / zoom) * 34 / std::max(1.f, m_flag->getContentHeight())); m_flag->setPosition({float(s.goal.x), float(s.goal.y)}); }
    m_marks->setVisible(true); GLubyte op = s.stale ? 110 : 255; for (auto& m : m_pool) { m.ring->setOpacity(op); m.edge->setOpacity(op); m.text->setOpacity(op); }
}
int Overlay::due() const {
    auto& r = Session::get().result.report; if (!r || maxTick >= (1 << 30)) return 1 << 30;
    return int(std::lower_bound(r->events.begin(), r->events.end(), maxTick, [](auto& e, int t) { return e.tick < t; }) - r->events.begin());
}
void Overlay::line(int lo, int hi, float w) {
    auto& P = Session::get().result.report->path; lo = std::max(0, lo); hi = std::min(hi, int(P.size()) - 1);
    for (int q = 0; q < 2; q++) { // straight runs collapse to one segment
        int from = lo; ccColor4F c = q ? ccColor4F{1, .92f, .2f, .9f} : ccColor4F{1, 1, 1, .9f}; auto y = [&](int k) { return P[k][q * 2 + 1]; };
        for (int i = lo + 1; i <= hi; i++) {
            if (std::isnan(y(from)) || std::isnan(y(i))) { from = i; continue; }
            bool end = i == hi || std::isnan(y(i + 1)); auto X = [&](int k) { return P[k][q * 2]; }; bool bend = end;
            if (!end) { // distance of the middle and the end from the line, so that paths going back or straight up work too
                float dx = X(i + 1) - X(from), dy = y(i + 1) - y(from), len = std::max(1e-3f, std::hypot(dx, dy)); for (int m : {(from + i) / 2, i}) { float ex = X(m) - X(from), ey = y(m) - y(from); bend |= std::abs(ex * dy - ey * dx) / len > 0.12f || ex * dx + ey * dy > len * len + len; }
                bend |= std::hypot(X(i + 1) - X(i), y(i + 1) - y(i)) > 40; // a teleport is not a line
            }
            if (bend) { if (std::hypot(X(i) - X(from), y(i) - y(from)) < 40 || i - from > 1) m_path->drawSegment({X(from), y(from)}, {X(i), y(i)}, w, c); from = i; }
        }
    }
}
void Overlay::draw(float x0, float x1, float zoom) {
    m_path->clear(); m_hits.clear(); auto& s = Session::get(); auto& r = s.result.report; size_t used = 0; m_newest = -1;
    if (m_death) m_death->setVisible(false);
    if (r && !r->path.empty()) {
        int base = r->checkpoints.empty() ? 0 : r->checkpoints[0].tick; auto& P = r->path;
        int last = std::min(int(P.size()) - 1, std::max(0, maxTick - base)); float w = std::max(0.45f, 0.5f / zoom); m_drawn = last;
        for (int i = 0; i <= last;) { // every stretch of the path that is in view; it may come by more than once
            while (i <= last && (P[i][0] < x0 || P[i][0] > x1)) i++; int from = i; while (i <= last && P[i][0] >= x0 && P[i][0] <= x1) i++;
            if (from <= last) line(std::max(0, from - 1), std::min(i, last), w);
        }
        bool refined = s.refined(); auto style = s.style(); bool open = Mod::get()->getSettingValue<bool>("show-open");
        float scale = float(Mod::get()->getSettingValue<double>("marker-scale")) * std::max(1.f, 0.42f / zoom);
        std::vector<layout::Mark> marks; std::vector<int> ids;
        for (int i = 0; i < int(r->events.size()); i++) {
            auto& e = r->events[i]; auto& w2 = r->windows[i]; size_t k = e.tick - base; if (k >= P.size() || e.tick >= maxTick) continue;
            bool two = e.p2 && !std::isnan(P[k][3]); float x = P[k][two ? 2 : 0], y = P[k][two ? 3 : 1]; if (x < x0 || x > x1) continue;
            if (!e.down && w2.analysed && w2.open() && !open) continue;
            layout::Mark mark{x, y, 0}; for (int d = -160; d <= 160; d += 4) if (int q = int(k) + d; q >= 0 && q < int(P.size())) mark.line.push_back({P[size_t(q)][two ? 2 : 0], P[size_t(q)][two ? 3 : 1]}); marks.push_back(std::move(mark)); ids.push_back(i);
        }
        if (marks.size() > 400) { marks.resize(400); ids.resize(400); } // zoomed far out: bounded work per rebuild
        for (size_t n = 0; n < marks.size(); n++) {
            if (used == m_pool.size()) {
                Mark m; m.edge = CCSprite::create("np_ring_edge.png"_spr); m.ring = CCSprite::create("np_ring.png"_spr); m.text = CCLabelBMFont::create("", "bigFont.fnt");
                if (!m.edge || !m.ring || !m.text) return; m_marks->addChild(m.edge, 0); m_marks->addChild(m.ring, 1); m_marks->addChild(m.text, 2); m_pool.push_back(m);
            }
            auto& m = m_pool[used++]; auto& w2 = r->windows[ids[n]]; auto c = layout::colour(w2, style, refined); ccColor3B col{c.r, c.g, c.b};
            float k = layout::kRing * scale / m.ring->getContentWidth() * (ids[n] == selected ? 1.35f : 1.f); CCPoint p{marks[n].x, marks[n].y};
            for (auto o : {m.edge, m.ring}) { o->setPosition(p); o->setScale(k); o->setVisible(true); }
            m.ring->setColor(col); if (!editor && ids[n] == m_due - 1) { m_newest = int(used) - 1; m_newScale = k; } m.text->setString(layout::text(w2, style, refined, !r->events[ids[n]].down).c_str()); m.text->setColor(col); m.text->setVisible(true);
            marks[n].textW = m.text->getContentWidth() * layout::kText / std::max(1.f, m.text->getContentHeight()) * 1.25f; m_hits.push_back({p.x, p.y, float(ids[n])});
        }
        auto L = layout::place(marks, scale);
        for (size_t n = 0; n < L.size(); n++) {
            auto t = m_pool[n].text; t->setScale(layout::kText * scale * L[n].scale / std::max(1.f, t->getContentHeight()) * 1.25f); t->setPosition({L[n].x, L[n].y});
            if (L[n].leader) m_path->drawSegment({marks[n].x, marks[n].y}, {L[n].x, L[n].y}, w * 0.6f, {1, 1, 1, .45f});
        }
        if (m_death && r->deathTick >= 0 && r->deathTick < maxTick) { m_death->setVisible(true); m_death->setPosition({r->deathX, r->deathY}); m_death->setScale(22 * std::max(1.f, 0.42f / zoom) / m_death->getContentWidth()); }
    }
    for (size_t i = used; i < m_pool.size(); i++) { m_pool[i].ring->setVisible(false); m_pool[i].edge->setVisible(false); m_pool[i].text->setVisible(false); }
}
