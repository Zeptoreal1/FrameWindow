#pragma once
// The whole panel as data: what is on each page and where. The mod turns it into cocos nodes, the tests check that
// nothing overlaps or leaves the panel, and the preview renderer draws the same list.
#include "layout.hpp"
#include "macro.hpp"
namespace ui {
inline constexpr float kW = 420, kH = 284;
enum class Kind { Box, Button, Text, Toggle, Bar, Row };
enum class Look { Green, Blue, Red, Grey, Dark, Gold, White, Soft, Custom };
enum class Align { Left, Centre, Right };
enum Id { None, TabResults, TabMacros, TabGoal, TabOptions, Record, Stop, Import, GoMacros, Analyse, PickMode, CancelPick, Export, Instant, AutoSend,
    AutoBeat, PickRow, PagePrev, PageNext, Play, AnalyseRow, Edit, Rename, Duplicate, ExportRow, Delete,
    Back, Save, Minus10, Minus1, Plus1, Plus10, Flip, Add, DelInput, Note, SetEnd, Rerecord,
    Flag, GoalMinus, GoalPlus, Section, Suggest, Apply, ImportLevel,
    OptMarkers, OptCounter, OptComments, OptFuture, OptFree, OptFrames, SizeMinus, SizePlus, OptDrift, RateMinus, RatePlus, More,
    BeatHide, BeatStop, BeatLeave, BeatOpen, BeatPlay, BeatClose };
struct Item { Kind kind; Id id = None; int arg = 0; float x, y, w, h; std::string s; Look look = Look::White; float scale = 0.4f; Align align = Align::Centre; layout::Rgb c{255, 255, 255}; bool on = false; };
enum class Page { Results, Macros, Edit, Goal, Options };
struct Row { std::string left, right; bool on = false, dim = false; bool button = false; };
struct Model {
    Page page = Page::Results; bool editor = false;
    // results
    bool haveRun = false, haveResults = false, busy = false, recording = false, playing = false; int accuracy = 1, checked = 0; bool deep = false, choose = false; float progress = 0; // accuracy: quick, precise, max, real game; checked: windows measured by the game; deep: MAX is at work in the background, choose: Analyse was pressed and asks which one
    std::string run, runInfo, value, unit; std::vector<std::pair<std::string, std::string>> facts; layout::Style style = layout::Style::Whole; std::vector<int> counts; std::string warning;
    // macros, inputs, suggestions: already cut to one page
    std::vector<Row> rows; int pageNo = 0, pages = 1, selected = -1; bool instant = false, autoSend = false; std::string empty, title, section, target; bool flag = false, dirty = false;
    // options
    bool markers = true, counter = true, comments = true, future = false, free = false, drift = true; std::string frames, size, screen, rate;
};
inline constexpr int kRows = 5;
inline constexpr char const* kAccuracy[] = {"Quick", "Precise", "Max", "Real game"};

inline std::vector<Item> build(Model const& m) {
    std::vector<Item> o; constexpr float L = 12, R = kW - 12, mid = kW / 2;
    auto box = [&](float x, float y, float w, float h) { o.push_back({Kind::Box, None, 0, x, y, w, h}); };
    auto btn = [&](Id id, char const* t, float x, float y, float w, float h, Look k, int arg = 0) { Item i{Kind::Button, id, arg, x, y, w, h, t, k}; i.scale = h >= 30 ? 0.6f : h >= 22 ? 0.4f : 0.34f; o.push_back(i); };
    auto text = [&](std::string t, float x, float y, float w, float k, Align a = Align::Left, Look c = Look::White) { Item i{Kind::Text, None, 0, x, y, w, 32 * k, std::move(t), c, k, a}; o.push_back(i); };
    auto tog = [&](Id id, char const* t, float x, float y, float w, bool on) { Item i{Kind::Toggle, id, 0, x, y, w, 22, t}; i.on = on; i.scale = 0.36f; o.push_back(i); };
    auto pager = [&](float y) { if (m.pages < 2) return; btn(PagePrev, "<", L + 14, y, 26, 18, Look::Grey); text(std::to_string(m.pageNo + 1) + "/" + std::to_string(m.pages), L + 50, y, 40, 0.32f, Align::Centre, Look::Soft); btn(PageNext, ">", L + 86, y, 26, 18, Look::Grey); };
    auto strip = [&](std::vector<std::tuple<Id, char const*, Look>> const& b, float y, float h) { float g = 4, w = (R - L - g * (b.size() - 1)) / b.size(); for (size_t i = 0; i < b.size(); i++) btn(std::get<0>(b[i]), std::get<1>(b[i]), L + w / 2 + i * (w + g), y, w, h, std::get<2>(b[i])); };
    auto list = [&](float top, Id id) {
        box(mid, top - kRows * 12.5f, R - L, kRows * 25 + 4);
        if (m.rows.empty()) text(m.empty, mid, top - 62, 340, 0.38f, Align::Centre, Look::Soft);
        for (size_t i = 0; i < m.rows.size() && i < size_t(kRows); i++) {
            auto& r = m.rows[i]; float y = top - 12.5f - i * 25; Item a{Kind::Row, id, int(i), mid, y, R - L - 6, 23}; a.on = r.on; if (!r.button) o.push_back(a);
            float rw = r.button ? 66 : 170; text(r.left, L + 9, y, r.button ? 310 : 205, r.button ? 0.3f : 0.38f, Align::Left, r.dim ? Look::Soft : Look::White); if (r.button) btn(Apply, "Apply", R - 36, y, 56, 19, Look::Blue, int(i)); else text(r.right, R - 9, y, rw, 0.3f, Align::Right, Look::Soft);
        }
    };
    // tabs
    if (m.page == Page::Edit) { btn(Back, "Back", 48, 232, 70, 22, Look::Grey); text(m.title, mid, 232, 220, 0.45f, Align::Centre, Look::Gold); btn(Save, "Save", kW - 48, 232, 70, 22, m.dirty ? Look::Green : Look::Grey); }
    else {
        std::vector<std::tuple<Id, char const*, Page>> t{{TabResults, "Results", Page::Results}, {TabMacros, "Macros", Page::Macros}}; if (m.editor) t.push_back({TabGoal, "Set Goal", Page::Goal}); t.push_back({TabOptions, "Options", Page::Options});
        float g = 6, w = (R - L - g * (t.size() - 1)) / t.size(); for (size_t i = 0; i < t.size(); i++) btn(std::get<0>(t[i]), std::get<1>(t[i]), L + w / 2 + i * (w + g), 232, w, 22, std::get<2>(t[i]) == m.page ? Look::Green : Look::Grey);
    }
    if (m.choose && !m.recording && !m.playing && (m.page == Page::Results || m.page == Page::Macros)) {
        static constexpr char const* what[][2] = {{"Seconds. Windows can come", "out a little too small"}, {"The normal choice,", "for numbers you can use"}, {"The furthest search. Slow, but", "you can play or leave meanwhile"}, {"The game itself tries every timing.", "Most accurate, takes minutes"}};
        box(mid, 114, R - L, 200); text("How precise?", mid, 200, 340, 0.55f, Align::Centre, Look::Gold); int n = m.editor ? 3 : 4; // the game can only be asked in a level
        for (int k = 0; k < n; k++) { int i = m.editor ? k : (k + 3) % 4; float y = m.editor ? 160 - k * 40.f : 172 - k * 34.f; btn(PickMode, kAccuracy[i], 84, y, 122, m.editor ? 32 : 30, i == m.accuracy ? Look::Green : Look::Blue, i); text(what[i][0], 152, y + 7, 246, 0.36f); text(what[i][1], 152, y - 7, 246, 0.36f); }
        btn(CancelPick, "Cancel", mid, 34, 110, 24, Look::Grey); return o;
    }
    switch (m.page) {
    case Page::Results:
        if (m.recording || m.playing) {
            box(mid, 114, R - L, 200); text(m.recording ? "Recording" : "Playing macro", mid, 168, 340, 0.7f, Align::Centre, Look::Gold); text(m.runInfo, mid, 138, 340, 0.4f, Align::Centre); btn(Stop, m.recording ? "Stop and save" : "Stop", mid, 86, 190, 36, Look::Red);
        } else if (!m.haveRun) {
            box(mid, 114, R - L, 200); text("No run yet", mid, 176, 340, 0.8f, Align::Centre, Look::Gold);
            text(m.editor ? "Playtest the level, pick a macro," : "Record yourself playing,", mid, 146, 370, 0.42f, Align::Centre); text(m.editor ? "or use Set Goal." : "or pick a saved macro.", mid, 129, 370, 0.42f, Align::Centre);
            if (m.editor) btn(TabGoal, "Set Goal", 122, 78, 150, 36, Look::Green); else btn(Record, "Record", 122, 78, 150, 36, Look::Red); btn(GoMacros, "Macros", kW - 122, 78, 150, 36, Look::Blue);
        } else if (!m.haveResults) {
            box(mid, 114, R - L, 200); text(m.run, mid, 176, 360, 0.6f, Align::Centre, Look::Gold); text(m.runInfo, mid, 150, 360, 0.4f, Align::Centre, Look::Soft);
            if (m.busy) { text("Working out frame windows...", mid, 112, 360, 0.42f, Align::Centre); Item b{Kind::Bar, None, 0, mid, 88, 300, 8}; b.scale = m.progress; o.push_back(b); }
            else btn(Analyse, "Analyse", mid, 88, 190, 40, Look::Green);
        } else {
            box(108, 129, 192, 172); box(kW - 108, 129, 192, 172);
            text(m.run, 108, 205, 176, 0.32f, Align::Centre, Look::Soft); text(m.value, 108, 181, 176, 0.9f, Align::Centre, Look::Gold); text(m.unit, 108, 161, 176, 0.3f, Align::Centre, Look::Soft);
            for (size_t i = 0; i < m.facts.size() && i < 6; i++) { float y = 143 - i * 16.f; text(m.facts[i].first, 20, y, 88, 0.32f, Align::Left, Look::Soft); text(m.facts[i].second, 196, y, 84, 0.32f, Align::Right); }
            int n = layout::rows(m.style); float h = 164.f / (n + 1), most = 1; for (int c : m.counts) most = std::max(most, float(c));
            for (int i = 0; i < layout::listed(m.style); i++) {
                float y = 129 + 82 - h * (i + .5f), k = std::min(0.42f, h / 40); auto c = i < n ? layout::row(m.style, i).c : layout::kWide; int v = i < int(m.counts.size()) ? m.counts[i] : 0;
                text(i < n ? layout::row(m.style, i).name : layout::wider(m.style), 224, y, 60, k, Align::Left, Look::Custom); o.back().c = c;
                Item b{Kind::Bar, None, 1, 324, y, 74, std::min(8.f, h * .45f)}; b.scale = v / most; b.c = c; o.push_back(b); text(std::to_string(v), 402, y, 36, k, Align::Right, Look::Custom); o.back().c = c;
            }
            if (m.busy || m.deep) { Item b{Kind::Bar, None, 0, mid, m.deep && !m.busy ? 35.5f : 38.f, R - L, 3}; b.scale = m.progress; o.push_back(b); if (m.deep && !m.busy) { b.y = 35.5f; text(m.warning, mid, 41, 390, 0.24f, Align::Centre, Look::Gold); } } else if (!m.warning.empty()) text(m.warning, mid, 38, 390, 0.26f, Align::Centre, Look::Gold);
            strip({{Analyse, "Analyse again", Look::Green}, {GoMacros, "Macros", Look::Blue}, {Export, "Export", Look::Grey}}, 21, 24);
        }
        break;
    case Page::Macros: {
        if (m.recording || m.playing) btn(Stop, "Stop", L + 40, 205, 80, 24, Look::Red); else if (m.editor) btn(Import, "Import", L + 40, 205, 80, 24, Look::Blue); else btn(Record, "Record", L + 40, 205, 80, 24, Look::Red);
        if (!m.editor || m.recording || m.playing) btn(Import, "Import", L + 119, 205, 70, 24, Look::Blue);
        if (m.editor || m.recording || m.playing) { tog(Instant, "Instant checks", 223, 205, 98, m.instant); tog(AutoSend, "Auto analyse", 340, 205, 126, m.autoSend); }
        else { btn(AutoBeat, "Auto beat", 209, 205, 74, 24, Look::Green); tog(Instant, "Instant checks", 288, 205, 80, m.instant); tog(AutoSend, "Auto analyse", 370, 205, 80, m.autoSend); }
        list(189, PickRow); pager(49); if (m.selected >= 0) text(m.section, mid + 60, 49, 260, 0.28f, Align::Centre, Look::Soft);
        auto on = [&](Look k) { return m.selected >= 0 ? k : Look::Dark; };
        strip({{Play, "Play", m.editor ? Look::Dark : on(Look::Green)}, {AnalyseRow, "Analyse", on(Look::Blue)}, {Edit, "Edit", on(Look::Grey)}, {Rename, "Rename", on(Look::Grey)}, {Duplicate, "Copy", on(Look::Grey)}, {ExportRow, "Export", on(Look::Grey)}, {Delete, "Delete", on(Look::Red)}}, 21, 24); break;
    }
    case Page::Edit:
        list(214, PickRow); pager(72); text(m.section, 262, 72, 170, 0.3f, Align::Centre, Look::Soft); btn(SetEnd, "Set end", kW - 40, 72, 56, 18, Look::Grey);
        strip({{Minus10, "-10", Look::Grey}, {Minus1, "-1", Look::Grey}, {Plus1, "+1", Look::Grey}, {Plus10, "+10", Look::Grey}, {Flip, "Flip", Look::Grey}}, 47, 24);
        strip({{Add, "Add", Look::Green}, {DelInput, "Delete", Look::Red}, {Note, "Comment", Look::Blue}, {Rerecord, "Re-record", m.editor ? Look::Dark : Look::Red}}, 20, 24); break;
    case Page::Goal:
        btn(Flag, m.flag ? "Remove flag" : "Place flag", L + 55, 205, 110, 24, m.flag ? Look::Red : Look::Green); text("Target", 186, 205, 50, 0.34f, Align::Centre, Look::Soft);
        btn(GoalMinus, "-", 226, 205, 24, 24, Look::Grey); text(m.target, 278, 205, 72, 0.38f); o.back().align = Align::Centre; btn(GoalPlus, "+", 330, 205, 24, 24, Look::Grey); btn(Suggest, "Suggest", 377, 205, 62, 24, Look::Green);
        list(189, None); pager(49); text(m.section, mid + 60, 49, 260, 0.28f, Align::Centre, Look::Soft);
        strip({{Section, "Use selection", Look::Grey}, {ImportLevel, "Import level", Look::Grey}}, 21, 24); break;
    case Page::Options:
        box(108, 114, 192, 202); box(kW - 108, 114, 192, 202);
        { float y = 198; auto t = [&](Id id, char const* n, bool on) { tog(id, n, 108, y, 176, on); y -= 28; };
          t(OptMarkers, "Markers and path", m.markers); t(OptCounter, "Window counter", m.counter); t(OptComments, "Comments top right", m.comments); t(OptFuture, "Show inputs ahead", m.future); t(OptFree, "Show free releases", m.free); t(OptDrift, "Drift-proof playback", m.drift); }
        text("Frame style", kW - 108, 200, 176, 0.32f, Align::Centre, Look::Soft); btn(OptFrames, m.frames.c_str(), kW - 108, 180, 170, 24, Look::Blue);
        text("Marker size", kW - 108, 151, 176, 0.32f, Align::Centre, Look::Soft); btn(SizeMinus, "-", kW - 170, 130, 28, 24, Look::Grey); text(m.size, kW - 108, 130, 80, 0.42f, Align::Centre); btn(SizePlus, "+", kW - 46, 130, 28, 24, Look::Grey);
        text("Simulate FPS", kW - 108, 106, 176, 0.32f, Align::Centre, Look::Soft); btn(RateMinus, "-", kW - 170, 86, 28, 24, Look::Grey); text(m.screen, kW - 108, 86, 80, 0.38f, Align::Centre); btn(RatePlus, "+", kW - 46, 86, 28, 24, Look::Grey);
        text(m.rate, kW - 108, 66, 176, 0.28f, Align::Centre); text("Hold any button for help", kW - 108, 53, 176, 0.24f, Align::Centre, Look::Soft); btn(More, "More settings", kW - 108, 34, 170, 22, Look::Grey); break;
    }
    return o;
}

// ---- Auto beat: the page shown while a level is being solved, and the card that stays over the menus when it is hidden.
struct Beat {
    enum class Is { Working, Beaten, Stuck } is = Is::Working;
    std::string level, note; float done = 0, step = 0; int round = 0; double seconds = 0, left = 0, offer = 20; bool searching = false, section = false, keeps = true; /* a level with a number: its best run is on file, so it can go on later */ std::string phase;
};
// What the solver calls its phases, in words for somebody who only wants the level beaten.
inline char const* beatStep(Beat const& b) {
    auto has = [&](char const* s) { return b.phase.find(s) != std::string::npos; };
    if (has("showing") || has("replaying the solution")) return "Playing the finished run"; if (b.section) return "Trying a hard part in the game itself"; if (has("watching") || has("moving geometry") || has("pressing each button") || has("starting row")) return "Watching how the level moves";
    if (b.searching) return b.round ? "Getting past the last death" : "Looking for a route"; if (has("copy") || has("piece") || has("scene")) return "Preparing the level"; return "Testing the route in the game";
}
inline std::string beatClock(double s) { int n = int(std::max(0., s)), h = n / 3600, m = n / 60 % 60; char t[32]; if (h) std::snprintf(t, sizeof t, "%d:%02d:%02d", h, m, n % 60); else std::snprintf(t, sizeof t, "%d:%02d", m, n % 60); return t; }
inline std::string beatPercent(float v) { char t[16]; float p = std::clamp(v, 0.f, 1.f) * 100; std::snprintf(t, sizeof t, "%d%%", p >= 100 ? 100 : std::min(99, int(p))); return t; }
struct Maker {
    std::vector<Item> o;
    void box(float x, float y, float w, float h) { o.push_back({Kind::Box, None, 0, x, y, w, h}); }
    void btn(Id id, char const* t, float x, float y, float w, float h, Look k, float s) { Item i{Kind::Button, id, 0, x, y, w, h, t, k}; i.scale = s; o.push_back(i); }
    void text(std::string t, float x, float y, float w, float k, Align a = Align::Centre, Look c = Look::White) { o.push_back({Kind::Text, None, 0, x, y, w, 32 * k, std::move(t), c, k, a}); }
    void bar(float x, float y, float w, float h, float v, bool blue = false) { Item i{Kind::Bar, None, blue ? 1 : 0, x, y, w, h}; i.scale = std::clamp(v, 0.f, 1.f); if (blue) i.c = {90, 190, 255}; o.push_back(i); }
};
inline std::vector<Item> beatPage(Beat const& b) { // kW x kH, like the panel
    Maker m; constexpr float mid = kW / 2, W = kW - 24; m.text(b.level, mid, 234, 380, 0.5f, Align::Centre, Look::White);
    if (b.is == Beat::Is::Stuck) {
        m.box(mid, 138, W, 160); m.text("No way through yet", mid, 192, 360, 0.7f, Align::Centre, Look::Gold); m.text("It got to " + beatPercent(b.done), mid, 160, 360, 0.55f); m.bar(mid, 136, 320, 10, b.done);
        m.text(b.keeps ? "Its best run is kept. Start Auto beat again" : "Your own levels start over every time.", mid, 106, 370, 0.36f, Align::Centre, Look::Soft); m.text(b.keeps ? "and it goes on from there." : "Upload one to be able to go on later.", mid, 90, 370, 0.36f, Align::Centre, Look::Soft); m.btn(BeatLeave, "Leave", mid, 30, 180, 36, Look::Green, 0.6f); return m.o;
    }
    m.box(mid, 168, W, 96); m.text(beatPercent(b.done), mid, 184, 200, 1.15f, Align::Centre, Look::Gold); m.text("of the level beaten", mid, 158, 300, 0.34f, Align::Centre, Look::Soft); m.bar(mid, 136, 340, 12, b.done);
    m.box(mid, 87, W, 54); m.text(beatStep(b), 28, 98, 300, 0.4f, Align::Left); m.text(b.searching || b.section ? beatPercent(b.step) : "", kW - 28, 98, 60, 0.36f, Align::Right, Look::Soft); m.bar(mid, 82, W - 32, 5, b.searching || b.section ? b.step : 1, true);
    m.text(b.round ? "Try " + std::to_string(b.round + 1) : "First try", 28, 69, 150, 0.3f, Align::Left, Look::Soft); m.text(beatClock(b.seconds), kW - 28, 69, 100, 0.3f, Align::Right, Look::Soft);
    m.btn(BeatHide, "Do something else", 150, 37, 270, 34, Look::Green, 0.55f); m.btn(BeatStop, "Stop", 350, 37, 108, 34, Look::Red, 0.55f); m.text("It goes on while you use the menus, and tells you when it is done", mid, 11, 396, 0.27f, Align::Centre, Look::Soft); return m.o;
}
inline constexpr float kWatchW = 420, kWatchH = 44;
inline std::vector<Item> beatWatch(Beat const& b) { // under the live view of the last try
    Maker m; bool busy = b.searching || b.section; m.box(kWatchW / 2, kWatchH / 2, kWatchW, kWatchH); m.text(beatPercent(b.done), 32, 27, 48, 0.55f, Align::Centre, Look::Gold); m.text("beaten", 32, 11, 48, 0.26f, Align::Centre, Look::Soft);
    m.text(beatStep(b), 62, 32, 176, 0.32f, Align::Left); m.bar(150, 21, 176, 4, busy ? b.step : 1, true); m.text(b.round ? "Try " + std::to_string(b.round + 1) : "First try", 62, 10, 90, 0.27f, Align::Left, Look::Soft); m.text(beatClock(b.seconds), 238, 10, 70, 0.27f, Align::Right, Look::Soft);
    m.btn(BeatHide, "Do something else", 303, 22, 116, 28, Look::Green, 0.4f); m.btn(BeatStop, "Stop", 390, 22, 50, 28, Look::Red, 0.4f); return m.o;
}
inline constexpr float kStripW = 250, kStripH = 28;
inline std::vector<Item> beatStrip(Beat const&) { Maker m; m.box(kStripW / 2, kStripH / 2, kStripW, kStripH); m.text("Auto beat: the finished run", 10, 14, 160, 0.34f, Align::Left, Look::Gold); m.btn(BeatLeave, "Leave", 216, 14, 56, 20, Look::Grey, 0.36f); return m.o; } // while the run it found is played
inline constexpr float kBeatW = 184, kBeatH = 54;
inline std::vector<Item> beatCard(Beat const& b) { // kBeatW x kBeatH, top left
    Maker m; bool work = b.is == Beat::Is::Working; m.text(work ? "Auto beat " + beatPercent(b.done) : b.is == Beat::Is::Beaten ? "Level beaten" : "Stopped at " + beatPercent(b.done), 8, 43, 104, 0.46f, Align::Left, Look::Gold); m.text(b.level, 8, 28, 104, 0.32f, Align::Left);
    m.text(work ? beatStep(b) : b.note, 8, 16, work ? 104 : 104, 0.26f, Align::Left, Look::Soft); m.btn(work ? BeatOpen : b.is == Beat::Is::Beaten ? BeatPlay : BeatOpen, work ? "Open" : b.is == Beat::Is::Beaten ? "Play?" : b.keeps ? "Go on" : "Again", 142, 30, 52, 24, b.is == Beat::Is::Beaten ? Look::Green : Look::Blue, 0.4f);
    m.btn(BeatClose, "X", 175, 45, 13, 13, Look::Red, 0.28f); float w = work ? 168.f : 148.f; m.bar(8 + w / 2, 6, w, 4, work ? b.done : float(b.left / std::max(1., b.offer))); if (!work) m.text(std::to_string(int(std::ceil(b.left))), 168, 7, 20, 0.28f); return m.o;
}

// Finds room for a w x h button near (x, y): the closest spot that is on screen and touches nothing already there.
struct Rect { float x, y, w, h; }; // centre, size
inline bool overlap(Rect const& a, Rect const& b) { return std::abs(a.x - b.x) * 2 < a.w + b.w && std::abs(a.y - b.y) * 2 < a.h + b.h; }
inline Rect freeSpot(float x, float y, float w, float h, float W, float H, float margin, std::vector<Rect> const& taken) {
    Rect best{std::clamp(x, w / 2 + margin, W - w / 2 - margin), std::clamp(y, h / 2 + margin, H - h / 2 - margin), w, h}; Rect home = best; float cost = 1e9;
    for (float py = h / 2 + margin; py <= H - h / 2 - margin; py += 4) for (float px = w / 2 + margin; px <= W - w / 2 - margin; px += 4) {
        Rect r{px, py, w, h}; float d = std::abs(px - home.x) + 1.6f * std::abs(py - home.y); if (d >= cost) continue;
        Rect pad{px, py, w + 4, h + 4}; bool hit = false; for (auto& t : taken) if (overlap(pad, t)) { hit = true; break; } if (!hit) { cost = d; best = r; }
    }
    bool ok = true; for (auto& t : taken) if (overlap({home.x, home.y, w + 4, h + 4}, t)) ok = false; return ok ? home : best;
}
}
