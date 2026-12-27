#pragma once
#include "../core/help.hpp"
#include "library.hpp"
#include "session.hpp"
enum class Command { Record, Stop, Play, Analyse, Rerecord, Real };
struct Host { geode::Function<void(Command, std::shared_ptr<macro::Macro>, int, int)> run; };
struct CheckpointStats { int placed = 0, failed = 0; double total = 0, worst = 0; static CheckpointStats& get(); void add(double ms, bool ok) { (ok ? placed : failed)++; total += ms; worst = std::max(worst, ms); } };

// The panel behind the round button. Its pages are described in core/ui.hpp; this fills them in and reacts to presses.
class Panel : public geode::Popup {
public:
    static Panel* create(GJBaseGameLayer* l, Host h, ui::Page page = ui::Page::Results);
protected:
    bool init(GJBaseGameLayer* l, Host h, ui::Page page);
    void update(float) override; void onPress(CCObject*); float m_held = 0;
    ui::Model model(); void rebuild(); void act(ui::Id id, int arg);
    bool pick(int row); void editPage(ui::Id id); void goalPage(ui::Id id, int arg); void save(); std::string chosen();
    GJBaseGameLayer* m_layer = nullptr; Host m_host; ui::Page m_page = ui::Page::Results; std::vector<ui::Item> m_items; cocos2d::CCNode *m_body = nullptr, *m_front = nullptr; // behind and in front of the buttons
    cocos2d::CCMenu* m_menu = nullptr; std::vector<std::pair<cocos2d::CCNode*, float>> m_bars;
    std::string m_file, m_seen; int m_listPage = 0, m_input = -1, m_end = 1 << 30; macro::Macro m_edit; std::string m_editFile; bool m_dirty = false, m_changed = true; int m_choose = 0; /* Analyse is asking how precise: 1 for the run that is loaded, 2 for the macro picked in the list */ std::vector<std::string> m_rowFiles;
};
// Turns a described page into nodes: boxes and bars in body, words in front, buttons in the menu (their tag is the item).
void paint(std::vector<ui::Item> const& items, cocos2d::CCNode* body, cocos2d::CCNode* front, cocos2d::CCMenu* menu, std::vector<std::pair<cocos2d::CCNode*, float>>& bars, cocos2d::CCObject* target, cocos2d::SEL_MenuHandler press);
// A finger resting on one of the menu's buttons for half a second: returns that button once, and its press is dropped.
CCMenuItemSpriteExtra* longPress(cocos2d::CCMenu* m, float& held, float dt);
void explain(ui::Help const& h);
cocos2d::CCNode* roundIcon(float size);                               // the mod's round button face
void settle(cocos2d::CCNode* root, CCMenuItemSpriteExtra* b);        // moves a button that ended up off screen or on top of another
ui::Rect worldRect(cocos2d::CCNode* n);
std::vector<ui::Rect> buttonsIn(cocos2d::CCNode* root, cocos2d::CCNode* except);
