#pragma once
#include "../core/macro.hpp"
#include <Geode/Geode.hpp>
// Saved macros: one small file each in the mod's own folder. The list is read once and then kept up to date in memory.
struct Library {
    struct Entry { std::string file; macro::Header head; };
    static Library& get();
    std::vector<Entry> const& list();                       // newest first
    std::vector<int> order(int levelId, std::string const& level); // this level's macros first
    bool add(macro::Macro& m, std::string& file); // gives it a free name
    bool write(std::string const& file, macro::Macro const& m); // replaces a file in one step
    bool load(std::string const& file, macro::Macro& m);
    bool rename(std::string const& file, std::string const& name);
    bool duplicate(std::string const& file);
    bool remove(std::string const& file);
    bool import(asp::fs::Path const& p, macro::Macro& out, std::string& error);
private:
    asp::fs::Path dir(); bool m_read = false; std::vector<Entry> m_list;
    std::string freeName(std::string n);
};
