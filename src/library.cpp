#include "library.hpp"
#include "../core/formats.hpp"
#include "cml.hpp"
#include <ctime>
#include <fstream>
using namespace geode::prelude;
Library& Library::get() { static Library l; return l; }
asp::fs::Path Library::dir() { auto d = Mod::get()->getSaveDir() / "macros"; (void)file::createDirectoryAll(d); return d; }
static std::string pathOf(asp::fs::Path const& p) { return p.string(); }
std::vector<Library::Entry> const& Library::list() {
    if (m_read) return m_list; m_read = true;
    if (auto r = file::readDirectory(dir())) for (auto& p : r.unwrap()) {
        auto s = pathOf(p); if (!s.ends_with(".npm")) continue;
        std::ifstream f(s, std::ios::binary); std::vector<uint8_t> d(macro::kHeaderBytes); f.read(reinterpret_cast<char*>(d.data()), d.size()); d.resize(size_t(std::max<std::streamsize>(0, f.gcount())));
        Entry e; if (!macro::header(d, e.head)) continue; e.file = s.substr(s.find_last_of("/\\") + 1); m_list.push_back(e);
    }
    std::sort(m_list.begin(), m_list.end(), [](auto& a, auto& b) { return a.head.created > b.head.created; }); return m_list;
}
std::vector<int> Library::order(int id, std::string const& level) {
    auto& l = list(); std::vector<int> o(l.size()); for (size_t i = 0; i < o.size(); i++) o[i] = int(i);
    std::stable_partition(o.begin(), o.end(), [&](int i) { auto& h = l[i].head; return id > 0 ? h.levelId == id : h.level == level; }); return o;
}
std::string Library::freeName(std::string n) {
    n = macro::safeName(n); auto taken = [&](std::string const& x) { for (auto& e : list()) if (e.head.name == x || e.file == x + ".npm") return true; return false; };
    if (!taken(n)) return n; for (int i = 2;; i++) if (auto x = fmt::format("{} ({})", n, i); !taken(x)) return x;
}
bool Library::write(std::string const& file, macro::Macro const& m) {
    // written beside the old file and swapped in, so a crash cannot leave half a macro
    auto to = pathOf(dir() / file), tmp = to + ".tmp"; auto d = macro::save(m); { std::ofstream f(tmp, std::ios::binary); f.write(reinterpret_cast<char const*>(d.data()), std::streamsize(d.size())); if (!f.good()) return false; }
    if (std::rename(tmp.c_str(), to.c_str()) != 0) return false;
    macro::Header h; if (!macro::header(d, h)) return false; for (auto& e : m_list) if (e.file == file) { e.head = h; return true; } m_list.insert(m_list.begin(), {file, h}); return true;
}
bool Library::add(macro::Macro& m, std::string& file) { list(); m.name = freeName(m.name); if (!m.created) m.created = std::time(nullptr); file = m.name + ".npm"; return write(file, m); }
bool Library::load(std::string const& file, macro::Macro& m) { auto d = file::readBinary(dir() / file); return d.isOk() && macro::load(d.unwrap(), m); }
bool Library::rename(std::string const& file, std::string const& name) { macro::Macro m; if (!load(file, m)) return false; auto n = macro::safeName(name); if (n == m.name) return true; m.name = n; std::string f; if (!add(m, f)) return false; return remove(file); }
bool Library::duplicate(std::string const& file) { macro::Macro m; if (!load(file, m)) return false; m.created = 0; std::string f; return add(m, f); }
bool Library::remove(std::string const& file) { if (std::remove(pathOf(dir() / file).c_str()) != 0) return false; std::erase_if(m_list, [&](auto& e) { return e.file == file; }); return true; }
bool Library::import(asp::fs::Path const& p, macro::Macro& out, std::string& error) {
    auto r = file::readBinary(p); if (r.isErr()) { error = r.unwrapErr(); return false; } auto d = r.unwrap(); std::string name = pathOf(p); name = name.substr(name.find_last_of("/\\") + 1); if (auto e = name.find_last_of('.'); e != std::string::npos && e) name.resize(e);
    if (!macro::load(d, out)) {
        out = {}; formats::Macro m; if (cml::is(d)) { m = cml::read(d); } else m = formats::readMacro(d);
        if (!m.error.empty()) { error = m.error; return false; }
        out.events = std::move(m.events); out.length = out.events.empty() ? 0 : out.events.back().tick + 1;
    }
    out.name = name; out.created = 0; if (out.events.empty()) { error = "That file has no inputs"; return false; } return true;
}
