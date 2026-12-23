#include "bots/bot.h"

#include <algorithm>
#include <cmath>

namespace da {

const char* botName(int index) {
    static const char* names[] = {"DIAL TONE",   "MR. STANDBY", "NIGHT SHIFT", "GREEN ROOM",  "UNIT 7",
                                  "MS. HOLLOW",  "CABLE BOY",   "TEST CARD",   "SENIOR VP",   "DEPT OF NOISE",
                                  "THE INTERN",  "GERALD",      "STATIC MAN",  "CHANNEL 0",   "UPLINK",
                                  "BOOM OPERATOR"};
    return names[(unsigned)index % (sizeof(names) / sizeof(names[0]))];
}

namespace {
struct SkillParams {
    int reactionMs;             // from seeing an enemy to the first shot
    float turnSpeed;            // degrees per tick, at most
    float aimError;             // degrees, once settled on the target
    float settleSec;            // the first shots are wild; the error shrinks this fast
    float fov;                  // degrees (half-angle)
    float leadSkill;            // 0..1 projectile leading accuracy
    int burstMin, burstMax;     // ms on the trigger...
    int pauseMin, pauseMax;     // ...and off it
    float strafe;               // share of the time spent sidestepping in a fight
};

SkillParams skillParams(int s) {
    switch (s) {
        case 1: return {1200, 3.0f, 14.5f, 1.8f, 50.0f, 0.1f, 180, 350, 1000, 1900, 0.35f};
        case 2: return {700, 4.5f, 9.0f, 1.3f, 62.0f, 0.4f, 250, 480, 600, 1150, 0.6f};
        case 3: return {430, 7.0f, 6.0f, 1.0f, 75.0f, 0.7f, 300, 600, 320, 650, 0.8f};
        case 4: return {270, 11.0f, 3.4f, 0.7f, 85.0f, 0.85f, 450, 900, 160, 360, 0.95f};
        default: return {150, 18.0f, 1.5f, 0.35f, 95.0f, 1.0f, 900, 1600, 50, 140, 1.0f};
    }
}

float approachAngle(float cur, float target, float maxStep) {
    float d = angleNormalize180(target - cur);
    float step = std::min(maxStep, 0.4f + std::fabs(d) * 0.35f);  // eases into the target
    d = clampf(d, -step, step);
    return angleNormalize180(cur + d);
}
}  // namespace

Bot::Bot(int playerId, int skill, uint64_t seed) : id_(playerId), skill_(std::clamp(skill, 1, 5)), rng_(seed) {}

int Bot::chooseWeapon(const Player& self, float dist, uint32_t now) {
    // changing weapons takes time and throws a reload away, so a choice is kept for a moment
    const bool usable = weapon_ != WP_GRENADE && self.hasWeapon[weapon_] && self.ammo[weapon_] > 0;
    if (usable && (self.reloadMs > 0 || now < nextWeaponMs_)) return weapon_;
    auto has = [&](int w) { return self.hasWeapon[w] && self.ammo[w] > 0; };
    int pick = WP_NOISE;
    if (has(WP_CUTTER) && dist < 260) pick = WP_CUTTER;
    else if (has(WP_STATIC_RIFLE) && dist < 720) pick = WP_STATIC_RIFLE;
    else if (has(WP_SNIPER) && dist > 550) pick = WP_SNIPER;
    else if (has(WP_LAUNCHER) && dist > 140 && dist < 900) pick = WP_LAUNCHER;
    else if (!has(WP_NOISE)) for (int w : {WP_STATIC_RIFLE, WP_CUTTER, WP_SNIPER, WP_LAUNCHER}) if (has(w)) { pick = w; break; }
    if (pick != weapon_) nextWeaponMs_ = now + 1500;
    return weapon_ = pick;
}

bool Bot::canStep(const GameWorld& world, const Player& self, const Vec3& dir) const {
    const CollisionWorld& col = world.collision();
    Vec3 from = self.pm.origin + Vec3{0, 20, 0}, to = from + dir * 56.0f;  // over steps
    if (col.trace(from, to, {-12, 0, -12}, {12, 30, 12}, MASK_PLAYER).fraction < 0.7f) return false;
    TraceResult floor = col.traceRay(to, to - Vec3{0, 110, 0}, MASK_PLAYER);
    if (!floor.hit()) return false;
    return !(col.boxContents(floor.endpos + Vec3{-8, -10, -8}, floor.endpos + Vec3{8, 20, 8}) & CONTENTS_SLUDGE);
}

namespace {
// Pitch whose arc lands closest to `to`, preferring the flatter one. `miss` receives the height error there.
float throwPitch(const Vec3& from, const Vec3& to, float& miss) {
    float dist = std::hypot(to.x - from.x, to.z - from.z), best = 0;
    miss = 1e9f;
    for (float pitch = -35; pitch <= 50; pitch += 2.5f) {
        Vec3 v = grenadeVelocity(0, pitch, {});
        float t = dist / std::max(v.x, 1.0f);
        float err = std::fabs(from.y + v.y * t - 0.5f * kGrenadeGravity * t * t - to.y);
        if (err < miss) { miss = err; best = pitch; }
    }
    return best;
}
}  // namespace

// Grenades go to where an enemy was last seen, mostly to flush one out of cover.
bool Bot::planThrow(const GameWorld& world, const Player& self, bool visible) {
    uint32_t now = world.timeMs();
    if (skill_ < 2 || throwing_ || self.ammo[WP_GRENADE] <= 0 || target_.id < 0 || now < nextThrowMs_) return false;
    float dist = length(target_.lastSeenPos - self.pm.origin);
    if (dist < kGrenadeSplashRadius * 1.3f || dist > 900.0f || now - target_.lastSeenMs > 1800) return false;
    nextThrowMs_ = now + 700;
    if (visible && rng_.uniform() > 0.2f) return false;
    Vec3 eye = self.eye();
    float miss = 0;
    float pitch = throwPitch(eye, target_.lastSeenPos, miss);
    Vec3 d = target_.lastSeenPos - eye;
    Vec3 dir = normalize(grenadeVelocity(std::atan2(d.z, d.x) * kRad2Deg, pitch, {}));
    if (miss > 60.0f || !world.visible(eye, eye + dir * 220.0f)) return false;  // it would bounce straight back
    throwAt_ = target_.lastSeenPos;
    nextThrowMs_ = now + (uint32_t)rng_.range(5000, 12000);
    return true;
}

void Bot::updateTarget(const GameWorld& world, const Player& self) {
    const SkillParams sp = skillParams(skill_);
    Vec3 eye = self.eye();
    Vec3 fwd = anglesToForward(self.yaw, 0);
    int best = -1;
    float bestScore = 1e9f;
    for (int j = 0; j < kMaxPlayers; ++j) {
        const Player& o = world.players()[j];
        if (j == id_ || !o.active || !o.alive) continue;
        if (world.teamMode() && o.team == self.team) continue;
        Vec3 c = o.pm.origin + Vec3{0, 40, 0};
        Vec3 d = c - eye;
        float dist = length(d);
        if (dist > 3000) continue;
        Vec3 flat = normalize(Vec3{d.x, 0, d.z});
        float ang = std::acos(clampf(dot(flat, fwd), -1, 1)) * kRad2Deg;
        bool inFov = ang < sp.fov || dist < 200 || j == target_.id || o.firedThisTick;
        if (!inFov) continue;
        if (!world.visible(eye, c)) continue;
        float score = dist + ang * 6.0f - (j == target_.id ? 400.0f : 0.0f);
        if (score < bestScore) { bestScore = score; best = j; }
    }
    uint32_t now = world.timeMs();
    if (best >= 0) {
        if (best != target_.id) {
            target_.id = best;
            target_.seenSinceMs = now;
        } else if (now - target_.lastSeenMs > 500) {
            target_.seenSinceMs = now;  // came back into view: has to react again
        }
        target_.lastSeenPos = world.players()[best].pm.origin;
        target_.lastSeenMs = now;
    } else if (target_.id >= 0) {
        const Player& o = world.players()[target_.id];
        if (!o.active || !o.alive || now - target_.lastSeenMs > 2500) target_.id = -1;
    }
}

void Bot::chooseGoal(const GameWorld& world, const NavGraph& nav, const Player& self) {
    // Score items by need; fall back to the last known enemy position or a random roam node.
    Vec3 pos = self.pm.origin;
    int bestNode = -1, bestItem = -1;
    float bestScore = -1e9f;
    const auto& items = world.items();
    for (size_t i = 0; i < items.size(); ++i) {
        const ItemState& it = items[i];
        if (!it.available || ((int)i == skipItem_ && world.timeMs() < skipItemUntilMs_)) continue;
        float want = 0;
        switch (it.type) {
            case IT_HEALTH: want = self.health < 100 ? (110 - self.health) * (self.health < 40 ? 2.2f : 1.2f) : 0; break;
            case IT_MEGA: want = self.health < 200 ? 140 : 0; break;
            case IT_ARMOR: want = self.armor < 150 ? 110 : 0; break;
            case IT_SHARD: want = self.armor < 100 ? 20 : 0; break;
            case IT_LAUNCHER: want = !self.hasWeapon[WP_LAUNCHER] ? 150 : (self.ammo[WP_LAUNCHER] < 10 ? 40 : 0); break;
            case IT_SNIPER: want = !self.hasWeapon[WP_SNIPER] ? 120 : (self.ammo[WP_SNIPER] < 6 ? 35 : 0); break;
            case IT_AMMO_LAUNCHER: want = self.hasWeapon[WP_LAUNCHER] && self.ammo[WP_LAUNCHER] < 15 ? 45 : 0; break;
            case IT_AMMO_SNIPER: want = self.hasWeapon[WP_SNIPER] && self.ammo[WP_SNIPER] < 10 ? 40 : 0; break;
            case IT_AMMO_NOISE: want = self.ammo[WP_NOISE] < 80 ? 30 : 0; break;
            case IT_STATIC_RIFLE: want = !self.hasWeapon[WP_STATIC_RIFLE] ? 135 : (self.ammo[WP_STATIC_RIFLE] < 45 ? 38 : 0); break;
            case IT_SHORTWAVE_CARBINE: want = !self.hasWeapon[WP_CUTTER] ? 140 : (self.ammo[WP_CUTTER] < 55 ? 40 : 0); break;
            case IT_GRENADES: want = self.ammo[WP_GRENADE] < weaponDef(WP_GRENADE).startAmmo ? 45 : 0; break;
            case IT_AMMO_STATIC: want = self.hasWeapon[WP_STATIC_RIFLE] && self.ammo[WP_STATIC_RIFLE] < 100 ? 42 : 0; break;
            case IT_AMMO_SHORTWAVE: want = self.hasWeapon[WP_CUTTER] && self.ammo[WP_CUTTER] < 120 ? 42 : 0; break;
        }
        if (want <= 0) continue;
        float dist = length(it.pos - pos);
        float score = want - dist * 0.08f + rng_.range(0, 20);
        if (score > bestScore) {
            int node = nav.nearestNode(it.pos, 128.0f);
            if (node >= 0) { bestScore = score; bestNode = node; bestItem = (int)i; }
        }
    }
    if (target_.id >= 0 && world.timeMs() - target_.lastSeenMs < 2500 && self.health > 50) {
        int n = nav.nearestNode(target_.lastSeenPos, 160.0f);
        if (n >= 0 && bestScore < 60) { bestNode = n; bestItem = -1; }
    }
    // capture the flag: carry it home, return or chase our own, go for theirs, or guard the base
    Vec3 objective;
    bool useObjective = false;
    if (world.mode() == GM_CTF && !fleeing_) {
        const int mine = self.team, theirs = 1 - self.team;
        const FlagInfo &own = world.flag(mine), &enemy = world.flag(theirs);
        int rank = 0;  // among the teammates: every other one attacks, starting with the first
        for (int j = 0; j < id_; ++j) rank += world.players()[j].active && world.players()[j].team == mine;
        const bool attacker = rank % 2 == 0;
        float want = -1;
        bool moving = false;
        // carrying: home, but our own flag must be there. Lying around: fetch it on the way. Carried off: wait at
        // home a little for the others to bring it back, then go after that carrier too (no endless standoff).
        const Vec3 home = world.map().flagBase[mine];
        const bool standoff = enemy.carrier == id_ && own.state == FlagState::Carried;
        if (!standoff) { standoffSinceMs_ = 0; huntCarrier_ = false; }
        else if (length(home - pos) < 320.0f) {
            if (standoffSinceMs_ == 0) standoffSinceMs_ = world.timeMs();
            if (world.timeMs() - standoffSinceMs_ > 12000) huntCarrier_ = true;  // until our flag is free again
        }
        if (enemy.carrier == id_ && own.state == FlagState::Dropped) { objective = own.pos; want = 1000; }
        else if (standoff && huntCarrier_) { objective = own.pos; want = 1000; moving = true; }
        else if (enemy.carrier == id_) { objective = home; want = 1000; }
        else if (own.state == FlagState::Dropped) { objective = own.pos; want = 300 - length(own.pos - pos) * 0.05f; }
        else if (own.state == FlagState::Carried && (!attacker || enemy.state != FlagState::Home)) { objective = own.pos; want = 240; moving = true; }
        else if (enemy.state != FlagState::Carried && attacker) { objective = enemy.pos; want = 230; }
        else if (enemy.state == FlagState::Carried && attacker) { objective = enemy.pos; want = 120; moving = true; }  // escort
        else if (length(world.map().flagBase[mine] - pos) > 450.0f) { objective = world.map().flagBase[mine]; want = 95; }
        movingGoal_ = moving;
        if (want > bestScore) {
            int n = nav.nearestNode(objective, 220.0f);
            if (n >= 0) { bestNode = n; bestItem = -1; useObjective = true; }
        }
    }
    if (bestNode < 0) bestNode = nav.randomNode(rng_.nextU32());
    setPath(world, nav, self, bestNode);
    // the last steps go onto the spot itself: a flag, or an item lying between nav nodes
    if (bestItem >= 0 && !useObjective) objective = items[bestItem].pos;
    goalItem_ = useObjective ? -1 : bestItem;
    hasFinal_ = (useObjective || bestItem >= 0) && goalNode_ >= 0;
    if (!useObjective) movingGoal_ = false;
    final_ = objective;
    finalStartMs_ = 0;
}

// The nearest node the bot can walk straight to; the plain nearest one may be behind a pillar corner.
static int startNode(const GameWorld& world, const NavGraph& nav, const Vec3& pos) {
    std::vector<int> nb;
    nav.neighbors(pos, 200.0f, nb);
    std::vector<std::pair<float, int>> byDist;
    for (int i : nb) {
        Vec3 d = nav.nodes()[i].pos - pos;
        d.y *= 2.0f;  // prefer the same floor
        float dd = lengthSq(d);
        if (dd < 200.0f * 200.0f) byDist.push_back({dd, i});
    }
    std::sort(byDist.begin(), byDist.end());
    const Vec3 up{0, 20, 0};
    for (size_t k = 0; k < byDist.size() && k < 8; ++k) {
        const Vec3 to = nav.nodes()[byDist[k].second].pos;
        if (std::fabs(to.y - pos.y) > 40.0f) continue;
        TraceResult tr = world.collision().trace(pos + up, to + up, kPlayerMins, kPlayerMaxs - up, MASK_PLAYER);
        if (!tr.startSolid && tr.fraction >= 1.0f) return byDist[k].second;
    }
    return nav.nearestNode(pos, 200.0f);
}

void Bot::setPath(const GameWorld& world, const NavGraph& nav, const Player& self, int node) {
    int start = startNode(world, nav, self.pm.origin);
    goalNode_ = node;
    hasFinal_ = false;
    goalSetMs_ = world.timeMs();
    lastProgressMs_ = world.timeMs();
    bestGoalDist_ = 1e9f;
    path_ = nav.findPath(start, node);
    pathIdx_ = 0;
    if (path_.empty()) goalNode_ = -1;
}

Vec3 Bot::followPath(const GameWorld& world, const NavGraph& nav, const Player& self, bool& wantJump) {
    uint32_t now = world.timeMs();
    if (world.mode() == GM_CTF) {  // a flag was taken, dropped, returned or captured: think again now
        uint32_t sig = 0;
        for (int t = 0; t < 2; ++t) sig = sig * 1024u + (uint32_t)world.flag(t).state * 256u + (uint32_t)(world.flag(t).carrier + 1);
        if (sig != flagSig_) {
            flagSig_ = sig;
            goalNode_ = -1;
            hasFinal_ = false;
        }
    }
    // flags move: a bot going for one looks again every few seconds
    const bool rethink = world.mode() == GM_CTF && now - goalSetMs_ > (movingGoal_ ? 2500u : 8000u) && !(hasFinal_ && pathIdx_ >= path_.size());
    if (goalNode_ < 0 || (pathIdx_ >= path_.size() && !hasFinal_) || now - goalSetMs_ > 15000 || rethink) chooseGoal(world, nav, self);
    if (path_.empty()) return {};
    const auto& nodes = nav.nodes();
    Vec3 pos = self.pm.origin;
    // advance along the path
    while (pathIdx_ < path_.size()) {
        const Vec3 a = nodes[path_[pathIdx_]].pos;
        Vec3 d = a - pos;
        float h = std::sqrt(d.x * d.x + d.z * d.z);
        bool reached = h < 28.0f && std::fabs(d.y) < 50.0f;
        // ran past it on a flat stretch (a hop carries a bot further than it can turn): no turning back
        if (!reached && pathIdx_ + 1 < path_.size() && h < 96.0f && std::fabs(d.y) < 30.0f) {
            const Vec3 b = nodes[path_[pathIdx_ + 1]].pos;
            reached = std::fabs(b.y - a.y) < 24.0f && (b.x - a.x) * (pos.x - a.x) + (b.z - a.z) * (pos.z - a.z) > 0.0f;
            // only when the way to the next node is open: a node at a corner is not "passed" from behind a pillar
            if (reached) {
                Vec3 up{0, 20, 0};
                // the player's own width (a wider box would start inside the wall it leans on and see nothing)
                TraceResult tr = world.collision().trace(pos + up, b + up, kPlayerMins, kPlayerMaxs - up, MASK_PLAYER);
                reached = !tr.startSolid && tr.fraction >= 1.0f;
            }
        }
        if (reached) ++pathIdx_;
        else break;
    }
    if (pathIdx_ >= path_.size()) {
        Vec3 d = final_ - pos;
        d.y = 0;
        if (hasFinal_ && finalStartMs_ == 0) finalStartMs_ = now;
        const bool gone = goalItem_ >= 0 && !world.items()[goalItem_].available;  // picked up (or someone else did)
        if (hasFinal_ && !gone && length(d) > 8.0f && now - finalStartMs_ < 3000) return steer(world, self, normalize(d));  // the last steps onto it
        // could not step onto it (behind a ledge, out of reach): leave that item alone for a while
        if (hasFinal_ && !gone && goalItem_ >= 0 && length(d) > 8.0f) { skipItem_ = goalItem_; skipItemUntilMs_ = now + 12000; }
        goalNode_ = -1;
        hasFinal_ = false;
        return {};
    }
    // stuck detection
    float gd = length(nodes[path_.back()].pos - pos);
    if (gd < bestGoalDist_ - 16.0f) {
        bestGoalDist_ = gd;
        lastProgressMs_ = now;
    } else if (now - lastProgressMs_ > 2000) {
        wantJump = true;
        goalNode_ = -1;  // replan next tick
    }
    int cur = path_[pathIdx_];
    bool jumpLink = false;
    if (pathIdx_ > 0) {
        int prev = path_[pathIdx_ - 1];
        for (const NavLink& l : nodes[prev].links)
            if (l.to == cur && l.type != LinkType::Walk) {
                jumpLink = true;
                if (l.type == LinkType::Jump) wantJump = true;
            }
    }
    Vec3 d = nodes[cur].pos - pos;
    const bool level = std::fabs(d.y) < 18.0f && (self.pm.flags & PMF_ON_GROUND);
    d.y = 0;
    return level && !jumpLink ? steer(world, self, normalize(d)) : normalize(d);
}

// Straight at the next node, unless a wall edge is right in the way (head-on, pmove does not slide):
// then the nearest open heading next to it, so a bot a few units off the line slips round the corner.
Vec3 Bot::steer(const GameWorld& world, const Player& self, const Vec3& dir) const {
    if (lengthSq(dir) < 0.5f) return dir;
    const Vec3 up{0, 20, 0}, from = self.pm.origin + up;
    auto open = [&](const Vec3& v) {
        TraceResult tr = world.collision().trace(from, from + v * 20.0f, kPlayerMins, kPlayerMaxs - up, MASK_PLAYER);
        return !tr.startSolid && tr.fraction >= 1.0f;
    };
    if (open(dir)) return dir;
    for (float deg : {25.0f, -25.0f, 50.0f, -50.0f, 75.0f, -75.0f}) {
        float a = deg * 3.14159265f / 180.0f, c = std::cos(a), sn = std::sin(a);
        Vec3 v{dir.x * c - dir.z * sn, 0, dir.x * sn + dir.z * c};
        if (open(v)) return v;
    }
    return dir;
}

UserCmd Bot::think(const GameWorld& world, const NavGraph& nav) {
    const Player& self = world.players()[id_];
    UserCmd cmd;
    cmd.seq = ++seq_;
    cmd.viewTimeMs = world.timeMs();
    cmd.weapon = self.weapon;
    uint32_t now = world.timeMs();
    const SkillParams sp = skillParams(skill_);

    if (self.spawnCount != lastSpawnCount_) {
        lastSpawnCount_ = self.spawnCount;
        aimYaw_ = self.yaw;
        aimPitch_ = 0;
        goalNode_ = -1;
        target_ = Target{};
        weapon_ = self.weapon;
        throwing_ = sawTarget_ = fleeing_ = false;
        nextThrowMs_ = now + (uint32_t)rng_.range(1500, 6000);
    }
    cmd.yaw = aimYaw_;
    if (!self.alive) {
        // press attack to respawn after the delay
        if (self.respawnMs > kRespawnDelayMs + 300 && (now / 100) % 2 == 0) cmd.buttons = BTN_ATTACK;
        return cmd;
    }
    if (still_ || nav.empty()) return cmd;

    updateTarget(world, self);
    const bool visible = target_.id >= 0 && now - target_.lastSeenMs < 200;
    const bool hurt = self.lastHurtMs > 0 && now - self.lastHurtMs < 1500 && self.lastAttacker >= 0 &&
                      world.players()[self.lastAttacker].alive;

    // badly wounded: break off and fetch health; lost sight of someone: go and look
    if (self.health >= 60) fleeing_ = false;
    if (skill_ >= 2 && self.health < 35 && !fleeing_) {
        fleeing_ = true;
        goalNode_ = -1;
    } else if (sawTarget_ && !visible && target_.id >= 0 && skill_ >= 2 && self.health > 50 && !(hasFinal_ && goalItem_ < 0)) {  // not off a flag run
        int n = nav.nearestNode(target_.lastSeenPos, 160.0f);
        if (n >= 0) setPath(world, nav, self, n);
    }
    sawTarget_ = visible;

    bool wantJump = false;
    Vec3 moveDir = followPath(world, nav, self, wantJump);

    float desiredYaw = aimYaw_, desiredPitch = 0;
    bool engage = false;
    float targetDist = 0;
    if (visible) {
        const Player& t = world.players()[target_.id];
        Vec3 eye = self.eye();
        targetDist = length(t.pm.origin - self.pm.origin);
        int w = chooseWeapon(self, targetDist, now);
        cmd.weapon = (uint8_t)w;
        Vec3 aimPoint = t.pm.origin + Vec3{0, (t.pm.flags & PMF_CROUCHED) ? 22.0f : (skill_ >= 5 ? 42.0f : 34.0f), 0};
        if (w == WP_LAUNCHER) {
            // lead the target and aim at the feet for splash
            float tt = length(aimPoint - eye) / kRocketSpeed;
            Vec3 vel = t.pm.velocity;
            if (t.pm.flags & PMF_ON_GROUND) vel.y = 0;
            aimPoint = t.pm.origin + vel * (tt * sp.leadSkill) + Vec3{0, 8, 0};
        }
        Vec3 d = aimPoint - eye;
        desiredYaw = std::atan2(d.z, d.x) * kRad2Deg;
        desiredPitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * kRad2Deg;
        engage = now - target_.seenSinceMs >= (uint32_t)sp.reactionMs;

        // combat movement: sidestep in phases, keep weapon-appropriate distance, mind walls and ledges
        if (now >= nextStrafeFlipMs_) {
            strafeDir_ = rng_.uniform() > sp.strafe ? 0 : (rng_.uniform() < 0.5f ? -1 : 1);
            nextStrafeFlipMs_ = now + (uint32_t)rng_.range(400, 1400);
        }
        Vec3 toT = normalize(Vec3{d.x, 0, d.z});
        Vec3 across{-toT.z, 0, toT.x};
        if (strafeDir_ != 0 && !canStep(world, self, across * (float)strafeDir_)) {
            strafeDir_ = canStep(world, self, across * (float)-strafeDir_) ? -strafeDir_ : 0;
            nextStrafeFlipMs_ = now + 600;
        }
        float pref = w == WP_SNIPER ? 700 : (w == WP_LAUNCHER ? 350 : (w == WP_STATIC_RIFLE ? 470 : 220));
        if (skill_ >= 2 && self.reloadMs > 0) pref += 250;  // give ground while the gun is open
        float radial = targetDist > pref + 100 ? 1.0f : (targetDist < pref - 100 ? -1.0f : 0.0f);
        if (radial != 0 && !canStep(world, self, toT * radial)) radial = 0;
        Vec3 combat = across * (float)strafeDir_ + toT * radial;
        // blend with path direction so bots still collect items mid-fight, and run when wounded
        float follow = fleeing_ ? 0.85f : (lengthSq(combat) > 0 ? 0.3f : (skill_ >= 2 ? 0.4f : 0.0f));
        if (hasFinal_ && goalItem_ < 0) follow = std::max(follow, world.flag(1 - self.team).carrier == id_ ? 0.9f : 0.7f);  // flags first
        if (lengthSq(combat) > 0) combat = normalize(combat);
        moveDir = combat * (1.0f - follow) + moveDir * follow;
        if (lengthSq(moveDir) > 0.01f) moveDir = normalize(moveDir);
        else moveDir = {};
        if (skill_ >= 3 && now >= nextJumpMs_) {
            wantJump = true;
            nextJumpMs_ = now + (uint32_t)rng_.range(900, 2600) / (uint32_t)(skill_ - 2);
        }
    } else {
        // look where we're going, or at whoever is shooting at us
        if (lengthSq(moveDir) > 0) desiredYaw = std::atan2(moveDir.z, moveDir.x) * kRad2Deg;
        if (hurt && now - self.lastHurtMs > (uint32_t)sp.reactionMs / 2) {
            Vec3 d = world.players()[self.lastAttacker].pm.origin - self.pm.origin;
            desiredYaw = std::atan2(d.z, d.x) * kRad2Deg;
        }
        desiredPitch = 0;
        cmd.weapon = (uint8_t)chooseWeapon(self, 400, now);
        // a quiet moment: top up the magazine
        if (self.weapon == cmd.weapon && self.mag[self.weapon] < weaponDef(self.weapon).magSize * (skill_ >= 3 ? 0.75f : 0.4f))
            cmd.buttons |= BTN_RELOAD;
        // skilled bots bunny-hop on open routes
        if (skill_ >= 4 && (self.pm.flags & PMF_ON_GROUND) && length(self.pm.velocity) > 250) wantJump = true;
    }

    if (planThrow(world, self, visible)) {
        throwing_ = true;
        armUp_ = false;
        throwStartMs_ = now;
    }
    if (throwing_) {
        Vec3 d = throwAt_ - self.eye();
        float miss = 0;
        desiredYaw = std::atan2(d.z, d.x) * kRad2Deg;
        desiredPitch = throwPitch(self.eye(), throwAt_, miss);
        engage = false;
        cmd.weapon = WP_GRENADE;
        cmd.buttons &= ~BTN_RELOAD;
        if (self.throwMs >= kThrowRaiseMs) armUp_ = true;
        const bool onTarget = std::fabs(angleNormalize180(desiredYaw - aimYaw_)) < 4.0f && std::fabs(desiredPitch - aimPitch_) < 4.0f;
        if (self.weapon == WP_GRENADE && !(armUp_ && onTarget)) cmd.buttons |= BTN_ATTACK;  // hold until lined up
        // done once the arm is down again, or when it takes too long
        if ((armUp_ && self.throwMs <= 0) || self.ammo[WP_GRENADE] <= 0 || now - throwStartMs_ > 3000) throwing_ = false;
        if (!throwing_) cmd.buttons &= ~BTN_ATTACK;
    }
    // get away from a live grenade; beginners do not notice
    if (skill_ >= 2) {
        for (const Projectile& pr : world.projectiles()) {
            Vec3 d = self.pm.origin - pr.pos;
            if (pr.grenade && length(d) < kGrenadeSplashRadius && world.visible(self.eye(), pr.pos + Vec3{0, 4, 0})) {
                moveDir = normalize(Vec3{d.x, 0, d.z});
                break;
            }
        }
    }

    // The miss slides from one random offset to the next. It starts large and settles the longer the
    // target stays in view; a fast-moving target or running oneself keeps it larger.
    if (now >= nextAimErrMs_) {
        float seen = visible ? (now - target_.seenSinceMs) / 1000.0f : 0.0f;
        float size = sp.aimError * (1.0f + 1.1f * std::exp(-seen / sp.settleSec));
        if (visible) size *= 0.8f + 0.4f * std::min(1.0f, length(world.players()[target_.id].pm.velocity) / 320.0f);
        errGoalYaw_ = rng_.range(-size, size);
        errGoalPitch_ = rng_.range(-size, size) * 0.6f;
        nextAimErrMs_ = now + (uint32_t)rng_.range(250, 600);
    }
    aimErrYaw_ += (errGoalYaw_ - aimErrYaw_) * 0.12f;
    aimErrPitch_ += (errGoalPitch_ - aimErrPitch_) * 0.12f;
    const bool offset = visible && !throwing_;
    aimYaw_ = approachAngle(aimYaw_, desiredYaw + (offset ? aimErrYaw_ : 0), sp.turnSpeed);
    aimPitch_ = clampf(approachAngle(aimPitch_, desiredPitch + (offset ? aimErrPitch_ : 0), sp.turnSpeed), -85, 85);
    cmd.yaw = aimYaw_;
    cmd.pitch = aimPitch_;

    // raise the optic early enough that it has settled before the first shot
    if (visible && !throwing_ && targetDist > 350 && weaponHasOptic(cmd.weapon)) cmd.buttons |= BTN_AIM;

    if (engage) {
        if (now >= nextBurstMs_) {
            burstEndMs_ = now + (uint32_t)rng_.range((float)sp.burstMin, (float)sp.burstMax);
            nextBurstMs_ = burstEndMs_ + (uint32_t)rng_.range((float)sp.pauseMin, (float)sp.pauseMax);
        }
        // the easy ones do not gang up on a person who is already being shot at
        const Player& t = world.players()[target_.id];
        const bool taken = skill_ <= 2 && !t.isBot && t.lastAttacker >= 0 && t.lastAttacker != id_ && t.lastHurtMs > 0 &&
                           now - t.lastHurtMs < (skill_ == 1 ? 1800u : 900u);
        float err = std::fabs(angleNormalize180(desiredYaw - aimYaw_)) + std::fabs(desiredPitch - aimPitch_);
        float tol = cmd.weapon == WP_SNIPER ? 1.5f : (cmd.weapon == WP_LAUNCHER ? 6.0f : ((cmd.weapon == WP_STATIC_RIFLE || cmd.weapon == WP_CUTTER) ? 5.0f : 8.0f));
        if (err < tol + sp.aimError && now < burstEndMs_ && !taken) cmd.buttons |= BTN_ATTACK;
        // don't mortar point blank
        if (cmd.weapon == WP_LAUNCHER && targetDist < 110) cmd.buttons &= ~BTN_ATTACK;
    }

    // convert world move direction into forward/right relative to the view yaw
    if (lengthSq(moveDir) > 0) {
        Vec3 fwd = anglesToForward(cmd.yaw, 0), right = yawToRight(cmd.yaw);
        float f = dot(moveDir, fwd), r = dot(moveDir, right);
        float m = std::max(std::fabs(f), std::fabs(r));
        if (m > 0) { f /= m; r /= m; }
        cmd.forward = (int8_t)std::lround(clampf(f, -1, 1) * 127);
        cmd.right = (int8_t)std::lround(clampf(r, -1, 1) * 127);
    }
    if (wantJump) cmd.buttons |= BTN_JUMP;
    return cmd;
}

}  // namespace da
