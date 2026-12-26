#pragma once
// Just enough of the game's types to run src/recorder.cpp outside Geometry Dash. Test use only.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
struct CCPoint { float x = 0, y = 0; };
namespace cocos2d { using ::CCPoint; }
struct CCRect { float x, y, w, h; float getMidX() const { return x + w / 2; } float getMidY() const { return y + h / 2; } };
enum class PlayerButton { Jump = 1, Left = 2, Right = 3 };
struct GameToolbox { static inline uint64_t seed = 1; static void fast_srand(uint64_t s) { seed = s; } static uint64_t getfast_srand() { return seed; } };
enum class GameObjectClassType { Effect }; struct Priority { static constexpr int Last = 0, First = 0; };
struct GameObject { virtual ~GameObject() = default; int m_objectID = 0, m_uniqueID = 0; CCPoint m_at{}; float turn = 0; CCPoint getRealPosition() { return m_at; } int m_groupCount = 0; bool m_isGroupDisabled = false; CCRect r{}; float getPositionX() { return r.getMidX(); } CCRect& getObjectRect() { return r; } };
struct PlayerObject { virtual ~PlayerObject() = default; virtual void releaseAllButtons() { for (auto& [b, h] : m_holdingButtons) if (h) { h = false; if (onLift) onLift(b); } } std::function<void(int)> onLift; std::function<void(bool, int)> onPush; virtual bool pushButton(PlayerButton b) { if (onPush) onPush(true, int(b)); return true; } virtual bool releaseButton(PlayerButton b) { if (onPush) onPush(false, int(b)); return true; } virtual void update(float dt) { if (onUpdate) onUpdate(dt); } std::function<void(float)> onUpdate; void updateRotation(float) {} void resetCollisionLog(bool) {} double m_platformerXVelocity = 0; std::map<int, bool> m_holdingButtons; CCPoint m_position; double m_yVelocity = 0; bool m_isDead = false, m_jumpBuffered = false, m_stateRingJump = false; void setPosition(CCPoint p) { m_position = p; } CCPoint getPosition() { return m_position; } float getPositionX() { return m_position.x; } float getPositionY() { return m_position.y; } float getRotation() { return 0; } };
struct EffectGameObject : GameObject { int m_targetGroupID = 0; }; struct SpawnTriggerGameObject : EffectGameObject {}; struct TeleportPortalObject : EffectGameObject { GameObject* m_orangePortal = nullptr; bool m_saveOffset = false; };
struct CCArray { std::vector<GameObject*> v; unsigned count() { return unsigned(v.size()); } };
struct GJBaseGameLayer {
    bool m_isPlatformer = false; PlayerObject *m_player1 = nullptr, *m_player2 = nullptr; float m_levelLength = 3000; struct { float m_timeWarp = 1; bool m_isDualMode = false; double m_levelTime = 0; } m_gameState;
    std::map<int, CCArray> groups; CCArray* getGroup(int g) { return &groups[g]; } void checkCollisions(PlayerObject*, float, bool) {} virtual void teleportPlayer(TeleportPortalObject* o, PlayerObject* p) { if (onTeleport) onTeleport(o, p); } std::function<void(TeleportPortalObject*, PlayerObject*)> onTeleport; virtual void spawnObject(GameObject*, double, std::vector<int> const&) {}
    virtual void processCommands(float, bool, bool) {} virtual void handleButton(bool d, int b, bool) { if (onInput) onInput(d, b); } std::function<void(bool, int)> onInput; struct Settings { bool m_twoPlayerMode = false; } settings; Settings* m_levelSettings = &settings; virtual ~GJBaseGameLayer() = default;
};
namespace geode::prelude {}
