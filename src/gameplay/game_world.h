// SLOPARENA - authoritative game simulation. Runs only on the server (dedicated, or the in-process
// server used for single player). Clients mirror its state through snapshots.
#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "core/math.h"
#include "core/rng.h"
#include "gameplay/game_types.h"
#include "gameplay/map.h"
#include "physics/pmove.h"

namespace da {

enum class EventType : uint8_t {
    Shot = 0,        // hitscan: a=shooter, b=ShotHit, c=weapon, p0=start, p1=end (+EVF_HEADSHOT)
    RocketFire,      // a=shooter, p0=pos
    Explosion,       // a=owner, b=1 for a hand grenade, p0=pos
    Kill,            // a=killer(255=world), b=victim, c=weapon (+EVF_HEADSHOT)
    Pickup,          // a=player, b=item type, p0=pos
    Hit,             // a=attacker, b=victim, c=damage (+EVF_HEADSHOT)
    Respawn,         // a=player, p0=pos
    JumpPad,         // a=player, p0=pos
    Jump,            // a=player, p0=pos
    Pain,            // a=player, b=attacker(255=world), c=damage, p0=pos, p1=where it came from
    MatchStart,
    MatchEnd,        // a=best player, b=0 free for all, 1 red won, 2 blue won, 3 draw
    Countdown,       // a=seconds
    GrenadeThrow,    // a=player, p0=pos
    GrenadeBounce,   // a=owner, c=impact speed, p0=pos
    FlagTaken,       // a=player, b=flag team, p0=pos
    FlagDropped,     // a=player, b=flag team, p0=pos
    FlagReturned,    // a=player (255 = by itself), b=flag team, p0=pos
    FlagCaptured,    // a=player, b=flag team (the one brought home), p0=pos
};

enum ShotHit : uint8_t { SHOT_MISS = 0, SHOT_PLAYER = 1, SHOT_WORLD = 2 };
enum EventFlags : uint8_t { EVF_HEADSHOT = 1 << 0 };

struct GameEvent {
    EventType type;
    uint8_t a = 0, b = 0;
    int16_t c = 0;
    Vec3 p0, p1;
    uint8_t flags = 0;  // EventFlags
};

struct PosHistory {
    uint32_t timeMs;
    Vec3 origin;
    bool crouched;
    bool alive;
};

struct Player {
    bool active = false;
    bool isBot = false;
    std::string name;
    int botSkill = 3;

    PlayerMove pm;
    float yaw = 0, pitch = 0;
    int health = 0, armor = 0;
    bool alive = false;
    uint8_t weapon = WP_NOISE;
    bool hasWeapon[WP_COUNT] = {true};
    int ammo[WP_COUNT] = {};    // total carried, including the magazine
    int mag[WP_COUNT] = {};     // loaded rounds
    float reloadMs = 0;         // time into the reload, 0 = not reloading
    uint8_t prevWeapon = WP_NOISE;  // drawn again after the last grenade
    float weaponReadyMs = 0;    // ms until weapon may fire again
    float autoSpread = 0;
    float aimMs = 0;            // how far the optic is raised (0..kAimTimeMs)
    float throwMs = 0;          // grenade throw in progress, see stepThrow()
    int respawnMs = 0;          // time since death
    int spawnProtectMs = 0;
    int hurtAccumMs = 0;
    uint32_t lastCmdSeq = 0;    // last executed command
    uint8_t lastButtons = 0;
    int lastAttacker = -1;
    uint32_t lastHurtMs = 0;    // last damage taken from another player
    bool fixedSpawn = false;    // test room targets come back where they were placed
    Vec3 fixedPos;
    float fixedYaw = 0;
    uint8_t spawnCount = 0;     // increments on every respawn (clients snap view on change)
    int decayAccumMs = 0;
    bool firedThisTick = false;

    int frags = 0, deaths = 0;
    int captures = 0;
    uint8_t team = TEAM_RED;    // team modes only
    int ping = 0;

    std::deque<PosHistory> history;  // for lag compensation

    Vec3 eye() const { return pm.origin + Vec3{0, playerEyeHeight(pm), 0}; }
};

struct Projectile {
    uint16_t id = 0;
    uint8_t owner = 0;
    Vec3 pos, vel;
    int lifeMs = 0;
    bool grenade = false;
    bool resting = false;  // grenade that stopped rolling
};

Vec3 grenadeVelocity(float yaw, float pitch, const Vec3& throwerVelocity);

struct ItemState {
    int type;
    Vec3 pos;
    bool available = true;
    int respawnMs = 0;
};

struct MatchRules {
    int mode = GM_DM;
    int timeLimitSec = 600;
    int fragLimit = 30;         // team frags in team deathmatch
    int captureLimit = 5;       // capture the flag
    bool autoHop = true;
    bool sandbox = false;  // test room: always live, humans carry everything and never run dry
};

struct FlagInfo {
    FlagState state = FlagState::Home;
    int carrier = -1;
    Vec3 pos;
    int droppedMs = 0;
};

// Where a rocket leaves the launcher; at the eye when the muzzle would be inside a wall.
Vec3 rocketLaunchPoint(const CollisionWorld& world, const Vec3& eye, float yaw, float pitch);

class GameWorld {
public:
    explicit GameWorld(std::shared_ptr<MapData> map, uint64_t seed = 1234);

    const MapData& map() const { return *map_; }
    std::shared_ptr<MapData> mapPtr() const { return map_; }
    const CollisionWorld& collision() const { return map_->collision; }

    int addPlayer(const std::string& name, bool bot, int botSkill = 3);
    void removePlayer(int id);
    void placePlayer(int id, const Vec3& pos, float yaw);  // respawns it there, now and after every death

    // Executes one tick worth of input for a player (movement + weapons).
    void runPlayerCmd(int id, const UserCmd& cmd);
    // Advances world state (projectiles, items, respawns, match clock) by one tick.
    void tick();

    void restartMatch();
    void setRules(const MatchRules& r);
    const MatchRules& rules() const { return rules_; }
    int mode() const { return rules_.mode; }
    bool teamMode() const { return rules_.mode != GM_DM; }
    int teamScore(int t) const { return teamScore_[t & 1]; }
    const FlagInfo& flag(int t) const { return flags_[t & 1]; }
    int teamSize(int t) const;
    void setTeam(int id, int team);  // moves a player (respawning it when alive)
    MoveParams& moveParams() { return moveParams_; }
    const MoveParams& moveParams() const { return moveParams_; }

    // Accessors
    std::array<Player, kMaxPlayers>& players() { return players_; }
    const std::array<Player, kMaxPlayers>& players() const { return players_; }
    const std::vector<Projectile>& projectiles() const { return projectiles_; }
    const std::vector<ItemState>& items() const { return items_; }
    MatchState matchState() const { return matchState_; }
    int matchTimeLeftMs() const;
    int stateTimeMs() const { return stateMs_; }
    uint32_t timeMs() const { return timeMs_; }
    uint32_t tickCount() const { return tick_; }
    int playerCount(bool includeBots = true) const;

    std::vector<GameEvent> takeEvents() {
        std::vector<GameEvent> e;
        e.swap(events_);
        return e;
    }
    // Score/roster changed since last call (for reliable scoreboard updates).
    bool takeScoreDirty() {
        bool d = scoreDirty_;
        scoreDirty_ = false;
        return d;
    }

    // Hitscan helper used by weapons and bots (line of sight).
    bool visible(const Vec3& a, const Vec3& b) const;
    void hurtPlayer(int id, int amount, const Vec3& dir) { damage(id, -1, amount, dir, 0, WP_NOISE); }
    void killPlayer(int id, int attacker, int weapon, bool head = false);

private:
    void spawnPlayer(int id);
    int pickSpawn(int id);
    void fireWeapon(int id, const UserCmd& cmd);
    void throwGrenade(int id);
    bool moveGrenade(Projectile& pr, int dtMs);  // false once it has exploded
    void fireHitscan(int id, int weapon, const Vec3& start, const Vec3& dir, uint32_t viewTimeMs, float spread);
    void damage(int victim, int attacker, int amount, const Vec3& dir, float knockScale, int weapon, bool head = false);
    void radiusDamage(const Vec3& pos, int attacker, int ignore, int maxDamage, float radius, int weapon);
    void touchItems(int id);
    void recordHistory();
    bool rewoundPosition(const Player& p, uint32_t timeMs, Vec3& outOrigin, bool& crouched) const;
    void emit(const GameEvent& e) { events_.push_back(e); }
    void setState(MatchState s);
    void resetScores();
    void endMatch(int bestPlayer);
    void dropFlag(int id);
    void returnFlag(int t, int by);
    void updateFlags(int dtMs);
    void balanceTeams();

    std::shared_ptr<MapData> map_;
    std::array<Player, kMaxPlayers> players_;
    std::vector<Projectile> projectiles_;
    std::vector<ItemState> items_;
    std::vector<GameEvent> events_;
    MatchRules rules_;
    MoveParams moveParams_;
    MatchState matchState_ = MatchState::Warmup;
    int stateMs_ = 0;
    int lastCountdown_ = -1;
    uint32_t timeMs_ = 0;
    uint32_t tick_ = 0;
    uint16_t nextProjectileId_ = 1;
    bool scoreDirty_ = true;
    int teamScore_[2] = {0, 0};
    FlagInfo flags_[2];
    Rng rng_;
};

}  // namespace da
