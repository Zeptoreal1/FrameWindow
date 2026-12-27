#include "autobeat.hpp"
#include "library.hpp"
#include "session.hpp"
using namespace geode::prelude;
namespace autobeat {
static constexpr char const* kSolver = "gdsolver.solver";
static bool existing(std::vector<sim::Event> const& ev, int id) { // already there, under whatever name
    auto& lib = Library::get(); for (auto& e : lib.list()) if (e.head.levelId == id && e.head.inputs == ev.size()) { macro::Macro m; if (lib.load(e.file, m) && m.events == ev) return true; } return false;
}
static int look(GJGameLevel* level) { // 0: nothing found, 1: added, 2: everything found is in the library already
    auto mod = Loader::get()->getInstalledMod(kSolver); if (!mod || !level) return 0; int id = level->m_levelID.value(), found = 0;
    for (char const* end : {"_dp.txt", "_coins.txt"}) {
        macro::Macro m; std::string error, file; auto path = mod->getSaveDir() / fmt::format("solution_lv{}{}", id, end); if (!file::readBinary(path).isOk()) continue; if (!Library::get().import(path, m, error)) { log::warn("{}", error); continue; }
        if (existing(m.events, id)) { found = std::max(found, 2); continue; }
        m.name = fmt::format("{} auto beat{}", std::string(level->m_levelName), std::string_view(end) == "_dp.txt" ? "" : " coins"); m.level = level->m_levelName; m.levelId = id; m.twoPlayer = level->m_twoPlayerMode; m.complete = true; m.percent = 100; m.created = 0;
        if (Library::get().add(m, file)) return 1;
    }
    return found;
}
bool fetch(GJGameLevel* level) { return level && level->m_levelID.value() > 0 && look(level) == 1; }
bool ask(GJGameLevel* level) {
    int r = look(level); if (r == 1) { Notification::create("Auto beat run added", NotificationIcon::Success)->show(); return true; }
    auto mod = Loader::get()->getInstalledMod(kSolver);
    if (!mod) { createQuickPopup("Auto beat", "This needs <cg>GD Solver</c>, a free open source mod that beats levels by itself. Put its .geode file next to this one and restart the game. It needs the <cy>64-bit</c> version of the game.", "Close", "Download", 380.f, [](FLAlertLayer*, bool yes) { if (yes) web::openLinkInBrowser("https://github.com/gdsolver/gdsolver/releases/latest"); }); return false; }
    if (!mod->isLoaded()) { FLAlertLayer::create(nullptr, "Auto beat", "<cg>GD Solver</c> is installed but not running. Switch it on in the Geode menu and restart. It does not work on the <cy>32-bit</c> version of the game.", "OK", nullptr, 380.f)->show(); return false; }
    FLAlertLayer::create(nullptr, "Auto beat", r == 2 ? "The run GD Solver found for this level is in the list already. Pick it, then <cg>Play</c> or <cb>Analyse</c>." : "Leave the level and press its play button. Pick <cg>Solve</c>, then <cg>Start</c>, and let it work: easy levels take a minute, hard ones much longer. Once it has beaten the level, come back and the run is in this list.\n<cy>Platformer levels are not supported.</c>", "OK", nullptr, 380.f)->show(); return false;
}
}
