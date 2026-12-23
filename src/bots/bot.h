// SLOPARENA - bot brain. Bots run on the server and drive their player exclusively through
// UserCmds, using the same movement and weapon code as humans (no cheating on physics).
#pragma once

#include <memory>
#include <vector>

#include "bots/navgraph.h"
#include "core/rng.h"
#include "gameplay/game_world.h"

namespace da {

class Bot {
public:
    Bot(int playerId, int skill, uint64_t seed);
    int playerId() const { return id_; }
    int skill() const { return skill_; }
    void setTarget() { still_ = true; }  // test room: stands still and never fights
    int goalNode() const { return goalNode_; }
    bool goingForFlag() const { return hasFinal_ && goalItem_ < 0; }
    const std::vector<int>& path() const { return path_; }  // debugging and tests
    size_t pathIndex() const { return pathIdx_; }
    UserCmd think(const GameWorld& world, const NavGraph& nav);

private:
    struct Target {
        int id = -1;
        uint32_t seenSinceMs = 0;   // first time continuously visible
        Vec3 lastSeenPos;
        uint32_t lastSeenMs = 0;
    };

    void setPath(const GameWorld& world, const NavGraph& nav, const Player& self, int node);
    void chooseGoal(const GameWorld& world, const NavGraph& nav, const Player& self);
    void updateTarget(const GameWorld& world, const Player& self);
    Vec3 followPath(const GameWorld& world, const NavGraph& nav, const Player& self, bool& wantJump);
    Vec3 steer(const GameWorld& world, const Player& self, const Vec3& dir) const;
    bool planThrow(const GameWorld& world, const Player& self, bool visible);
    int chooseWeapon(const Player& self, float dist, uint32_t now);
    bool canStep(const GameWorld& world, const Player& self, const Vec3& dir) const;  // no wall, drop or sludge there

    int id_;
    int skill_;
    Rng rng_;
    uint32_t seq_ = 0;

    std::vector<int> path_;
    size_t pathIdx_ = 0;
    int goalNode_ = -1;
    bool hasFinal_ = false;
    bool movingGoal_ = false;
    uint32_t flagSig_ = 0;     // flag states and carriers last seen; a change means new goals  // heading for a flag that moves (a carrier): look again often  // after the last node, walk onto this spot (a flag)
    Vec3 final_;
    uint32_t finalStartMs_ = 0;  // when the walk from the last node onto final_ began
    int goalItem_ = -1;          // item being fetched (-1: none)
    int skipItem_ = -1;          // an item the bot failed to step onto, ignored until...
    uint32_t skipItemUntilMs_ = 0;
    uint32_t standoffSinceMs_ = 0;  // carrying their flag at our base while ours is gone, since...
    bool huntCarrier_ = false;       // ...long enough: go after our flag's carrier ourselves
    uint32_t goalSetMs_ = 0;
    uint32_t lastProgressMs_ = 0;
    float bestGoalDist_ = 1e9f;

    Target target_;
    float aimYaw_ = 0, aimPitch_ = 0;
    float aimErrYaw_ = 0, aimErrPitch_ = 0;    // current miss, sliding toward...
    float errGoalYaw_ = 0, errGoalPitch_ = 0;  // ...this one
    uint32_t nextAimErrMs_ = 0;
    int strafeDir_ = 1;
    uint32_t nextStrafeFlipMs_ = 0;
    uint32_t nextJumpMs_ = 0;
    Vec3 throwAt_;
    uint32_t nextThrowMs_ = 0;
    bool throwing_ = false, armUp_ = false;
    uint32_t throwStartMs_ = 0;
    uint32_t burstEndMs_ = 0, nextBurstMs_ = 0;
    uint32_t nextWeaponMs_ = 0;
    int weapon_ = WP_NOISE;
    bool sawTarget_ = false, fleeing_ = false;
    bool still_ = false;
    uint8_t lastSpawnCount_ = 255;
};

// Fixed pool of bot names.
const char* botName(int index);

}  // namespace da
