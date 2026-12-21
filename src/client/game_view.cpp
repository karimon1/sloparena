#include "client/game_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "gameplay/game_world.h"
#include "renderer/models.h"

#include "core/log.h"
#include "core/rng.h"

namespace da {

namespace {
constexpr float kEyeStand = 48.0f, kEyeCrouch = 30.0f;
const Vec4 kCenterWhite{0.95f, 0.95f, 0.9f, 1};
const Vec4 kCenterRed{1.0f, 0.25f, 0.2f, 1};
const Vec4 kCenterGreen{0.5f, 1.0f, 0.5f, 1};
const Vec4 kCenterAmber{1.0f, 0.8f, 0.3f, 1};

Vec3 weaponColor(int w) {
    switch (w) {
        case WP_LAUNCHER: return {1.0f, 0.55f, 0.15f};
        case WP_SNIPER: return {1.0f, 0.85f, 0.6f};
        case WP_STATIC_RIFLE: return {1.0f, 0.58f, 0.2f};
        case WP_CUTTER: return {1.0f, 0.38f, 0.12f};
        default: return {1.0f, 0.75f, 0.4f};
    }
}
// How each weapon feels to fire. Presentation only; damage and accuracy live in WeaponDef.
struct WeaponFeel {
    SoundId sound;
    float kick;      // viewmodel shove
    float light;     // muzzle light radius
    float tracer;    // tracer width
    int sparks;      // surface impact
    bool casing;
};
const WeaponFeel& feel(int w) {
    static const WeaponFeel f[WP_COUNT] = {
        {SND_FIRE_NOISE, 0.35f, 130, 1.1f, 5, true},
        {SND_FIRE_MORTAR, 1.1f, 220, 0, 0, false},
        {SND_FIRE_SNIPER, 1.8f, 260, 2.4f, 14, false},
        {SND_FIRE_STATIC, 0.75f, 190, 1.6f, 8, true},
        {SND_FIRE_SHORTWAVE, 0.5f, 150, 1.2f, 5, true},
    };
    return f[std::clamp(w, 0, WP_COUNT - 1)];
}
float hlen(const Vec3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }
}  // namespace

void GameView::init(Renderer* r, Audio* a, Config* cfg) {
    r_ = r;
    a_ = a;
    cfg_ = cfg;
}

void GameView::reset() {
    killFeed.clear();
    chatLog.clear();
    center = {};
    pfx_ = {};
    lights_.clear();
    for (auto& [id, h] : rocketLoops_) a_->stopLoop(h);
    rocketLoops_.clear();
    grenadeFx_.clear();
    scorches_.clear();
    damageFx_ = flashFx_ = glitchFx_ = shake_ = deathFx_ = hitMarker_ = 0;
    kick_ = muzzleFlash_ = 0;
    recoil_ = {};
    clearOwnRockets();
    ownShots_.clear();
    predictedHits_.clear();
    ownBlasts_.clear();
    lastHealth_ = 100;
    wasAlive_ = true;
    pickupAge_ = 99;
    for (float& e : hurtEdge_) e = 0;
    hurtFrom_.clear();
    reloadBefore_ = 0;
    testVictim_ = -1;
    testLine_.clear();
    ads_ = 0;
    zoom_ = 1;
    sinceShot_ = nameAge_ = 99;
}

void GameView::stopAmbience() {
    for (int h : ambienceLoops_) a_->stopLoop(h);
    ambienceLoops_.clear();
    for (auto& [id, h] : rocketLoops_) a_->stopLoop(h);
    rocketLoops_.clear();
    if (staticLoop_ >= 0) a_->stopLoop(staticLoop_);
    staticLoop_ = -1;
}

void GameView::onMapLoaded(const MapData& map) {
    scorches_.clear();
    stopAmbience();
    // ballast hum at every unstable fixture, a facility drone everywhere, static on standby
    int n = 0;
    for (const MapLight& l : map.lights) {
        if (n >= 24) break;
        float g = l.style == LightStyle::Buzz ? 0.5f : (l.style == LightStyle::Flicker ? 0.35f : 0.18f);
        int h = a_->startLoop(SND_LOOP_HUM, l.pos, g, false, AudioBus::Ambience, 48.0f);
        if (h >= 0) ambienceLoops_.push_back(h);
        ++n;
    }
    int d = a_->startLoop(SND_LOOP_DRONE, {}, 0.35f, true, AudioBus::Ambience);
    if (d >= 0) ambienceLoops_.push_back(d);
    staticLoop_ = a_->startLoop(SND_LOOP_STATIC, {}, 0.0f, true, AudioBus::Ambience);
}

void GameView::centerMsg(const std::string& t, const std::string& sub, float dur, Vec4 color) {
    center.text = t;
    center.sub = sub;
    center.age = 0;
    center.duration = dur;
    center.color = color;
}

void GameView::addChat(const std::string& line) {
    chatLog.push_back({line, 0.0f});
    while (chatLog.size() > 6) chatLog.pop_front();
}

Vec3 GameView::muzzlePos(int weapon) const {
    Vec3 f = anglesToForward(localYaw_, localPitch_);
    Vec3 up = cross(yawToRight(localYaw_), f);
    float reach = 19.0f + kMuzzle[std::clamp(weapon, 0, WP_COUNT - 1)].x * 0.85f;
    return eyePos_ + f * reach + yawToRight(localYaw_) * (7.0f * (1.0f - ads_)) + up * (-6.2f + 1.2f * ads_);
}

// The magazine and the bolt are heard when the animation reaches them.
void GameView::reloadSounds(float before, float now, const Vec3* at) {
    if (now <= before || now <= 0) return;
    auto play = [&](SoundId id, float gain) {
        if (at) a_->play(id, *at, gain * 0.8f);
        else a_->play2D(id, gain);
    };
    if (before < kReloadMagOut && now >= kReloadMagOut) play(SND_MAG_OUT, 0.7f);
    if (before < kReloadMagIn && now >= kReloadMagIn) play(SND_MAG_IN, 0.8f);
    if (before < kReloadBolt && now >= kReloadBolt) play(SND_BOLT, 0.75f);
}

// The tracer and what it hits: sparks on the map, blood on a player.
void GameView::shotFx(int weapon, const Vec3& muzzle, const Vec3& end, const Vec3& dir, uint8_t what, bool head, ClientSession& s) {
    const WeaponFeel& wf = feel(weapon);
    if (dot(end - muzzle, dir) > 8.0f)
        r_->particles.tracer(muzzle, end, Vec4(weaponColor(weapon), weapon == WP_SNIPER ? 0.85f : 0.55f), wf.tracer,
                             weapon == WP_SNIPER ? 0.16f : 0.07f);
    if (what == SHOT_WORLD) {
        Vec3 normal = -dir;
        if (auto map = s.map()) {  // the shot carries no surface normal; look it up locally
            TraceResult tr = map->collision.traceRay(end - dir * 8.0f, end + dir * 8.0f, MASK_SHOT);
            if (tr.hit()) normal = tr.normal;
        }
        r_->particles.bulletImpact(end, normal, wf.sparks);
        a_->play(SND_IMPACT, end, weapon == WP_SNIPER ? 0.6f : 0.35f, 0.85f + hash01((uint32_t)(end.x * 7 + end.z * 13)) * 0.35f);
    } else if (what == SHOT_PLAYER) {
        r_->particles.blood(end, dir);
        if (head) r_->particles.blood(end + Vec3{0, 2, 0}, -dir);
        a_->play(SND_FLESH, end, 0.8f);
    }
}

// Own shots show their result the moment they are fired instead of a round trip later. The server
// still decides every hit; when the aim was steady enough to be sure, the hit marker comes now too.
void GameView::predictOwnShot(const LocalEvent& e, ClientSession& s) {
    auto map = s.map();
    if (!map || e.weapon == WP_GRENADE) return;
    if (e.weapon == WP_LAUNCHER) {
        if (ownRockets_.size() < 8) ownRockets_.push_back({launchRocket(map->collision, e.eye, e.yaw, e.pitch)});
        return;
    }
    const WeaponDef& def = weaponDef(e.weapon);
    PlayerMove pm = s.localMoveInterpolated();
    const float spread = shotSpread(e.weapon, ads_ * kAimTimeMs, 0.0f, (pm.flags & PMF_CROUCHED) && (pm.flags & PMF_ON_GROUND));
    Vec3 dir = anglesToForward(e.yaw, e.pitch);
    if (spread > 0) {  // the server draws its own spread; this one only places the tracer
        uint32_t seed = ++shotCount_ * 2654435761u;
        Vec3 rgt = normalize(cross(dir, Vec3{0, 1, 0})), up = cross(rgt, dir);
        float a = hash01(seed) * 2.0f * kPi, m = hash01(seed + 7u) * spread;
        dir = normalize(dir + rgt * (std::cos(a) * m) + up * (std::sin(a) * m));
    }
    ShotPrediction p = predictShot(map->collision, e.eye, dir, def.range, s.remotePlayers());
    shotFx(e.weapon, muzzlePos(e.weapon), p.end, dir, p.what, p.head, s);
    ownShots_.push_back({now_, p.what});
    const bool mate = s.teamMode() && p.victim >= 0 && s.teamOf(p.victim) == s.localTeam();  // no friendly fire: no marker
    if (p.what == SHOT_PLAYER && spread < 0.004f && !mate) {
        hitMarker_ = 1.0f;
        hitMarkerHead_ = p.head;
        hitMarkerKill_ = false;
        if (p.head) a_->play2D(SND_HEADSHOT, 0.85f);
        else a_->play2D(SND_HIT, 0.85f);
        predictedHits_.push_back({now_, p.head});
    }
}

void GameView::rocketBlast(const Vec3& at) {
            r_->particles.explosion(at);
            a_->play(SND_EXPLOSION, at, 1.0f, 0.9f + hash01((uint32_t)(at.x * 13 + at.z)) * 0.2f);
            lights_.push_back({{at, 380.0f, {1.6f, 0.9f, 0.4f}}, 0.45f, 0.45f});
            float d = length(at - eyePos_);
            if (d < 500) {
                shake_ = std::max(shake_, (1.0f - d / 500.0f) * 1.2f);
                flashFx_ = std::max(flashFx_, (1.0f - d / 500.0f) * 0.35f);
                glitchFx_ = std::max(glitchFx_, (1.0f - d / 500.0f) * 0.6f);
            }
}

// The server's explosion of an own rocket: already shown if the prediction saw the same impact.
bool GameView::claimOwnBlast(const Vec3& at) {
    for (auto it = ownBlasts_.begin(); it != ownBlasts_.end(); ++it)
        if (length(it->pos - at) < 128.0f) {
            ownBlasts_.erase(it);
            return true;
        }
    // it went off where the prediction did not expect (a player stepped into it): that rocket is gone
    if (!ownRockets_.empty()) {
        if (ownRockets_.front().loop >= 0) a_->stopLoop(ownRockets_.front().loop);
        ownRockets_.erase(ownRockets_.begin());
    }
    return false;
}

void GameView::clearOwnRockets() {
    for (OwnRocket& r : ownRockets_)
        if (r.loop >= 0) a_->stopLoop(r.loop);
    ownRockets_.clear();
}

void GameView::handleLocal(const LocalEvent& e, ClientSession& s) {
    PlayerMove pm = s.localMoveInterpolated();
    switch (e.type) {
        case LocalEvent::Jump: a_->play2D(SND_JUMP, 0.7f, 0.95f + hash01((uint32_t)(pm.origin.x * 7)) * 0.1f); break;
        case LocalEvent::Land:
            if (e.value > 300) {
                a_->play2D(SND_LAND, std::min(1.0f, e.value / 700.0f));
                landDip_ = std::min(10.0f, e.value / 60.0f);
            } else {
                a_->play2D((SoundId)(SND_STEP1 + (int)(hash01((uint32_t)(pm.origin.z * 3)) * 4) % 4), 0.5f);
            }
            break;
        case LocalEvent::Pad:
            a_->play2D(SND_PAD, 0.9f);
            r_->particles.padLaunch(pm.origin);
            break;
        case LocalEvent::Step: break;
        case LocalEvent::ThrowStart: a_->play2D(SND_GRENADE_PIN, 0.6f); break;
        case LocalEvent::Throw: a_->play2D(SND_GRENADE_THROW, 0.7f); break;
        case LocalEvent::Fire: {
            const WeaponFeel& wf = feel(e.weapon);
            uint32_t seed = (uint32_t)(pm.origin.x * 17 + pm.origin.z * 31) ^ (uint32_t)(e.weapon * 7919 + kick_ * 10000.0f);
            a_->play2D(wf.sound, 0.85f, 0.97f + hash01(seed) * 0.06f);
            kick_ = std::min(1.8f, kick_ + wf.kick);
            recoil_.fire(e.weapon, (pm.flags & PMF_CROUCHED) && (pm.flags & PMF_ON_GROUND), ads_, hash01(seed + 33u));
            muzzleFlash_ = 1.0f;
            muzzlePhase_ = hash01(seed + 81u) * 360.0f;
            sinceShot_ = 0;
            Vec3 f = anglesToForward(localYaw_, localPitch_), right = yawToRight(localYaw_);
            Vec3 pos = muzzlePos(e.weapon);
            Vec3 color = weaponColor(e.weapon);
            // smoke and sparks would hide the target behind an optic
            if (ads_ < 0.5f) {
                r_->particles.muzzle(pos, f, color);
                Particle smoke;
                smoke.pos = pos; smoke.vel = f * 20.0f + Vec3{0, 22, 0};
                smoke.color = {0.42f, 0.39f, 0.3f, 0.42f}; smoke.colorEnd = {0.22f, 0.23f, 0.2f, 0.0f};
                smoke.size = 3.0f; smoke.sizeEnd = 13.0f; smoke.life = smoke.maxLife = 0.24f;
                smoke.gravity = -5.0f; smoke.additive = false; r_->particles.emit(smoke);
            }
            if (wf.casing) {
                Particle casing;
                casing.pos = eyePos_ + f * 28.0f + right * (8.0f - 5.0f * ads_) - Vec3{0, 5.0f, 0};
                casing.vel = right * (65.0f + hash01(seed + 5u) * 30.0f) + Vec3{0, 60.0f, 0} + f * -14.0f + pm.velocity;
                casing.color = {0.82f, 0.56f, 0.2f, 1}; casing.colorEnd = {0.45f, 0.3f, 0.13f, 0};
                casing.size = 0.32f; casing.sizeEnd = 0.28f; casing.life = casing.maxLife = 0.55f;
                casing.gravity = 420.0f; casing.shape = PShape::Pixel; casing.additive = false;
                r_->particles.emit(casing);
            }
            lights_.push_back({{pos, wf.light, color * 1.6f}, 0.06f, 0.06f});
            if (e.weapon == WP_SNIPER) shake_ = std::max(shake_, 0.5f);
            predictOwnShot(e, s);
            break;
        }
    }
}

void GameView::handleEvent(const GameEvent& e, ClientSession& s, float time) {
    int me = s.clientId();
    auto name = [&](int id) { return s.playerName(id); };
    switch (e.type) {
        case EventType::Shot: {
            int weapon = std::clamp((int)e.c, 0, WP_COUNT - 1);
            const WeaponFeel& wf = feel(weapon);
            Vec3 dir = normalize(e.p1 - e.p0);
            if (e.a == me) {
                while (!ownShots_.empty() && now_ - ownShots_.front().time > 1.5f) ownShots_.pop_front();
                if (ownShots_.empty()) {
                    shotFx(weapon, muzzlePos(weapon), e.p1, dir, e.b, e.flags & EVF_HEADSHOT, s);
                } else {  // already drawn when it was fired; add blood the guess did not show
                    if (e.b == SHOT_PLAYER && ownShots_.front().what != SHOT_PLAYER) {
                        r_->particles.blood(e.p1, dir);
                        a_->play(SND_FLESH, e.p1, 0.8f);
                    }
                    ownShots_.pop_front();
                }
                break;
            }
            Vec3 right = yawToRight(std::atan2(dir.z, dir.x) * kRad2Deg);
            Vec3 muzzle = e.p0 + dir * 34.0f + right * 5.0f + Vec3{0, -6.0f, 0};
            shotFx(weapon, muzzle, e.p1, dir, e.b, e.flags & EVF_HEADSHOT, s);
            a_->play(wf.sound, muzzle, weapon == WP_SNIPER ? 1.0f : 0.75f, 0.97f + hash01((uint32_t)(time * 1000) + e.a) * 0.06f);
            r_->particles.muzzle(muzzle, dir, weaponColor(weapon));
            lights_.push_back({{muzzle, wf.light * 0.8f, weaponColor(weapon) * 1.5f}, 0.05f, 0.05f});
            break;
        }
        case EventType::RocketFire:
            if (e.a == me) break;  // the predicted rocket already left
            a_->play(SND_FIRE_MORTAR, e.p0, 0.9f);
            lights_.push_back({{e.p0, 140.0f, {1.0f, 0.6f, 0.2f}}, 0.1f, 0.1f});
            break;
        case EventType::GrenadeThrow:
            if (e.a != me) a_->play(SND_GRENADE_THROW, e.p0, 0.8f);
            break;
        case EventType::GrenadeBounce:
            a_->play(SND_GRENADE_BOUNCE, e.p0, 0.25f + std::min(0.65f, e.c / 900.0f), 0.92f + hash01((uint32_t)(e.p0.x * 11 + e.p0.z * 5)) * 0.16f);
            break;
        case EventType::Explosion: {
            if (e.b == 1) {
                Vec3 normal{0, 1, 0};
                bool ground = false;
                if (auto map = s.map()) {  // dust and debris follow the surface it lies on
                    TraceResult tr = map->collision.traceRay(e.p0, e.p0 - Vec3{0, 40, 0}, MASK_SHOT);
                    if ((ground = tr.hit())) normal = tr.normal;
                }
                r_->particles.grenadeExplosion(e.p0, normal);
                if (ground) {
                    scorches_.push_back({e.p0, 0});
                    if (scorches_.size() > 8) scorches_.pop_front();
                }
                a_->play(SND_GRENADE_EXPLOSION, e.p0, 1.0f, 0.94f + hash01((uint32_t)(e.p0.x * 13 + e.p0.z)) * 0.12f);
                lights_.push_back({{e.p0 + Vec3{0, 20, 0}, 560.0f, {2.4f, 1.9f, 1.2f}}, 0.1f, 0.1f});    // flash
                lights_.push_back({{e.p0 + Vec3{0, 24, 0}, 380.0f, {1.7f, 0.75f, 0.22f}}, 0.55f, 0.55f});  // fire
                float closeness = saturate(1.0f - length(e.p0 - eyePos_) / 800.0f);
                shake_ = std::max(shake_, closeness * 1.7f);
                flashFx_ = std::max(flashFx_, closeness * closeness * 0.45f);
                glitchFx_ = std::max(glitchFx_, closeness * closeness * 0.6f);
                break;
            }
            if (e.a == me && claimOwnBlast(e.p0)) break;
            rocketBlast(e.p0);
            break;
        }
        case EventType::Kill: {
            int killer = e.a == 255 ? -1 : e.a, victim = e.b;
            KillFeedEntry k;
            k.killer = (killer < 0 || killer == victim) ? "" : name(killer);
            k.victim = name(victim);
            k.weapon = e.c;
            k.headshot = e.flags & EVF_HEADSHOT;
            k.age = 0;
            k.involvesMe = killer == me || victim == me;
            killFeed.push_back(k);
            while (killFeed.size() > 5) killFeed.pop_front();
            if (victim < kMaxPlayers) r_->particles.deathGlitch(e.p0 + Vec3{0, 28, 0}, playerColor(victim));
            a_->play(SND_DEATH, e.p0, 0.9f);
            if (victim == me) for (float& edge : hurtEdge_) edge = 1.0f;
            if (killer == me && victim != me) {
                hitMarker_ = 1.0f;
                hitMarkerKill_ = true;
                if (victim == testVictim_) {
                    char buf[96];
                    snprintf(buf, sizeof(buf), "%s DOWN: %d HITS IN %.2f S", weaponDef(e.c).name, testHits_, time - testFirst_);
                    testLine_ = buf;
                    testVictim_ = -1;
                    testLast_ = time;
                }
                a_->play2D(SND_KILL, 0.8f);
                centerMsg(k.headshot ? "HEADSHOT" : "TERMINATED", name(victim), 1.6f, kCenterGreen);
            } else if (victim == me) {
                deathFx_ = 1.0f;
                glitchFx_ = 1.0f;
                if (killer >= 0 && killer != me) centerMsg("CANCELLED", "BY " + name(killer), 2.5f, kCenterRed);
                else centerMsg("SELF-CANCELLED", "THE PROGRAM CONTINUES WITHOUT YOU", 2.5f, kCenterRed);
            }
            break;
        }
        case EventType::Pickup: {
            Vec3 col{0.5f, 1.0f, 0.5f};
            SoundId snd = SND_PICKUP_HEALTH;
            switch (e.b) {
                case IT_ARMOR: case IT_SHARD: snd = SND_PICKUP_ARMOR; col = {1.0f, 0.8f, 0.3f}; break;
                case IT_LAUNCHER: case IT_SNIPER: case IT_STATIC_RIFLE: case IT_SHORTWAVE_CARBINE:
                case IT_GRENADES:
                case IT_AMMO_LAUNCHER: case IT_AMMO_SNIPER: case IT_AMMO_NOISE: case IT_AMMO_STATIC: case IT_AMMO_SHORTWAVE:
                    snd = SND_PICKUP_WEAPON;
                    col = {0.4f, 0.9f, 1.0f};
                    break;
                case IT_MEGA: col = {1.0f, 0.4f, 1.0f}; break;
                default: break;
            }
            r_->particles.pickup(e.p0 + Vec3{0, 12, 0}, col);
            if (e.a == me) {
                a_->play2D(snd, 0.8f);
                pickupText_ = itemDef(e.b).label;
                pickupAge_ = 0;
                flashFx_ = std::max(flashFx_, e.b == IT_MEGA ? 0.4f : 0.12f);
            } else {
                a_->play(snd, e.p0, 0.6f);
            }
            break;
        }
        case EventType::Hit:
            if (e.b < kMaxPlayers) pfx_[e.b].hitFlash = 1.0f;
            if (e.a == me && e.b != me) {
                bool head = e.flags & EVF_HEADSHOT;
                // a hit the client already showed: no second marker or sound, unless it was a headshot after all
                while (!predictedHits_.empty() && now_ - predictedHits_.front().time > 0.6f) predictedHits_.pop_front();
                bool shown = false;
                if (!predictedHits_.empty()) {
                    shown = predictedHits_.front().head == head;
                    predictedHits_.pop_front();
                }
                // a body hit right after a headshot must not mask it
                hitMarkerHead_ = head || (hitMarkerHead_ && hitMarker_ > 0.6f);
                if (!shown) hitMarker_ = 1.0f;
                hitMarkerKill_ = false;
                if (e.b != testVictim_ || time - testLast_ > 2.0f) {
                    testVictim_ = e.b;
                    testDealt_ = testHits_ = 0;
                    testFirst_ = time;
                }
                testDealt_ += e.c;
                ++testHits_;
                testLast_ = time;
                char buf[96];
                snprintf(buf, sizeof(buf), "%d DAMAGE%s  //  %d IN %d HIT%s", e.c, head ? " (HEAD)" : "", testDealt_, testHits_, testHits_ == 1 ? "" : "S");
                testLine_ = buf;
                if (shown) {
                } else if (head) a_->play2D(SND_HEADSHOT, 0.85f);
                else a_->play2D(SND_HIT, 0.85f, 1.05f - std::min(1.0f, e.c / 100.0f) * 0.3f);
            }
            break;
        case EventType::Respawn:
            r_->particles.respawn(e.p0);
            if (e.a == me) {
                a_->play2D(SND_RESPAWN, 0.8f);
                nameAge_ = 0;
                glitchFx_ = std::max(glitchFx_, 0.8f);
                deathFx_ = 0;
            } else {
                a_->play(SND_RESPAWN, e.p0, 0.7f);
            }
            if (e.a < kMaxPlayers) pfx_[e.a].deadSince = -1;
            break;
        case EventType::JumpPad:
            if (e.a != me) {
                a_->play(SND_PAD, e.p0, 0.8f);
                r_->particles.padLaunch(e.p0);
            }
            break;
        case EventType::Jump:
            if (e.a != me) a_->play(SND_JUMP, e.p0, 0.5f);
            break;
        case EventType::Pain:
            if (e.a == me) {
                a_->play2D(SND_PAIN, 0.8f);
                // red on the side it came from; everywhere when it has no direction
                const float strength = clampf(0.45f + e.c / 55.0f, 0.45f, 1.0f);
                Vec3 d = e.p1 - e.p0;
                const bool directed = hlen(d) > 1.0f;
                const float yaw = std::atan2(d.z, d.x) * kRad2Deg;
                const float rel = angleNormalize180(yaw - localYaw_) * kDeg2Rad;
                const float toward[4] = {std::cos(rel), std::sin(rel), -std::cos(rel), -std::sin(rel)};
                for (int i = 0; i < 4; ++i)
                    hurtEdge_[i] = std::max(hurtEdge_[i], strength * (directed ? 0.35f + 0.65f * std::max(0.0f, toward[i]) : 0.8f));
                if (directed && e.b != me) {
                    hurtFrom_.push_back({yaw, 1.0f});
                    if (hurtFrom_.size() > 4) hurtFrom_.pop_front();
                }
                shake_ = std::max(shake_, 0.35f + 0.5f * strength);
            } else {
                a_->play(SND_PAIN, e.p0, 0.6f);
            }
            break;
        case EventType::MatchStart:
            LOGD("match live");
            a_->play2D(SND_MATCH_START, 0.9f, 1.0f, AudioBus::Ui);
            centerMsg("ON AIR", "THE PROGRAM HAS BEGUN. ALL FRAGS ARE NOW RECORDED.", 3.0f, kCenterRed);
            glitchFx_ = 1.0f;
            break;
        case EventType::MatchEnd: {
            a_->play2D(SND_MATCH_END, 0.9f, 1.0f, AudioBus::Ui);
            if (e.b == 3) {
                centerMsg("OFF AIR", "DRAW: THE TEAMS ARE LEVEL", 5.0f, kCenterAmber);
            } else if (e.b == 1 || e.b == 2) {
                const int t = e.b - 1;
                centerMsg(t == s.localTeam() ? "YOUR TEAM WINS" : "YOUR TEAM LOSES", std::string(teamName(t)) + " TEAM TAKES THE PROGRAM", 5.0f,
                          t == s.localTeam() ? kCenterGreen : kCenterRed);
            } else {
                std::string winner = e.a < kMaxPlayers ? name(e.a) : "NOBODY";
                centerMsg("OFF AIR", "WINNER: " + winner, 5.0f, e.a == me ? kCenterGreen : kCenterAmber);
            }
            break;
        }
        case EventType::FlagTaken:
        case EventType::FlagDropped:
        case EventType::FlagReturned:
        case EventType::FlagCaptured: {
            const int t = e.b & 1;
            const bool ours = t == s.localTeam();
            const std::string flagName = std::string(teamName(t)) + " FLAG", who = e.a == 255 ? "" : (e.a == me ? "YOU" : name(e.a));
            Vec3 col = teamColor(t);
            r_->particles.pickup(e.p0 + Vec3{0, 30, 0}, col);
            if (e.type == EventType::FlagTaken) {
                a_->play2D(ours ? SND_PAIN : SND_PICKUP_WEAPON, 0.6f, ours ? 0.7f : 1.2f, AudioBus::Ui);
                if (e.a == me) centerMsg("YOU HAVE THE FLAG", "BRING IT HOME TO YOUR OWN FLAG", 3.0f, kCenterGreen);
                else centerMsg(ours ? "OUR FLAG IS TAKEN" : "ENEMY FLAG TAKEN", who + " HAS THE " + flagName, 2.5f, ours ? kCenterRed : kCenterGreen);
            } else if (e.type == EventType::FlagDropped) {
                centerMsg(flagName + " DROPPED", ours ? "TOUCH IT TO SEND IT HOME" : "PICK IT UP", 2.0f, kCenterAmber);
            } else if (e.type == EventType::FlagReturned) {
                a_->play2D(SND_RESPAWN, 0.7f, 1.0f, AudioBus::Ui);
                centerMsg(flagName + " RETURNED", who.empty() ? "IT WAS LEFT TOO LONG" : "BY " + who, 2.0f, ours ? kCenterGreen : kCenterAmber);
            } else {
                a_->play2D(ours ? SND_MATCH_END : SND_MATCH_START, 0.9f, 1.0f, AudioBus::Ui);
                const int scorer = 1 - t;
                centerMsg(scorer == s.localTeam() ? "WE SCORED" : "THEY SCORED", who + " CAPTURED THE " + flagName, 3.0f,
                          scorer == s.localTeam() ? kCenterGreen : kCenterRed);
                flashFx_ = std::max(flashFx_, 0.25f);
            }
            break;
        }
        case EventType::Countdown:
            a_->play2D(SND_COUNTDOWN, 0.7f, e.a <= 1 ? 1.5f : 1.0f, AudioBus::Ui);
            centerMsg(std::to_string(e.a), "PROGRAM BEGINS", 0.9f, kCenterWhite);
            break;
    }
    (void)time;
}

void GameView::update(float dt, float time, ClientSession& s, float yaw, float pitch, int wishWeapon, bool ads) {
    localYaw_ = yaw;
    localPitch_ = pitch;
    now_ = time;
    PlayerMove pm = s.localMoveInterpolated();
    bool alive = s.localAlive();
    bool crouched = pm.flags & PMF_CROUCHED;
    float targetEye = alive ? (crouched ? kEyeCrouch : kEyeStand) : 10.0f;
    eyeHeight_ += (targetEye - eyeHeight_) * std::min(1.0f, dt * (alive ? 14.0f : 6.0f));
    eyePos_ = pm.origin + Vec3{0, eyeHeight_, 0};

    for (const LocalEvent& e : s.takeLocalEvents()) handleLocal(e, s);
    for (const GameEvent& e : s.takeEvents()) handleEvent(e, s, time);
    for (const ChatLine& c : s.takeChat()) {
        addChat(c.from == 255 ? "*** " + c.text : s.playerName(c.from) + ": " + c.text);
        a_->play2D(SND_UI_MOVE, 0.6f, 0.7f, AudioBus::Ui);
    }

    // own damage
    int hp = s.lastSnapshot().health;
    if (alive && hp < lastHealth_) damageFx_ = std::min(1.0f, damageFx_ + (lastHealth_ - hp) / 40.0f);
    lastHealth_ = hp;
    if (alive && !wasAlive_) deathFx_ = 0;
    wasAlive_ = alive;

    // footsteps (own): distance based on the ground
    float speed = hlen(pm.velocity);
    if (alive && (pm.flags & PMF_ON_GROUND) && speed > 120) {
        stepAccum_ += speed * dt;
        if (stepAccum_ > 110.0f) {
            stepAccum_ = 0;
            a_->play2D((SoundId)(SND_STEP1 + (int)(hash01((uint32_t)(time * 1000)) * 4) % 4), crouched ? 0.15f : 0.35f);
        }
    }
    // view bob
    float bobTarget = (alive && (pm.flags & PMF_ON_GROUND)) ? std::min(1.0f, speed / 320.0f) : 0.0f;
    bobAmount_ += (bobTarget - bobAmount_) * std::min(1.0f, dt * 8.0f);
    bobPhase_ += dt * (6.0f + speed / 60.0f);
    // weapon switch dip
    int shown = s.lastSnapshot().weapon;
    bool throwing = s.localThrowMs() > 0 || s.localReload() > 0;
    reloadSounds(reloadBefore_, s.localReload(), nullptr);
    reloadBefore_ = s.localReload();
    if (wishWeapon != shown || shown != lastWeaponShown_) weaponLower_ = std::min(1.0f, weaponLower_ + dt * 8.0f);
    else weaponLower_ = std::max(0.0f, weaponLower_ - dt * 5.0f);
    if (weaponLower_ >= 0.99f || weaponLower_ <= 0.0f) {
        if (lastWeaponShown_ != shown) {
            nameAge_ = 0;
            LOGD("holding %s", weaponDef(shown).name);
        }
        lastWeaponShown_ = shown;
    }
    nameAge_ += dt;
    sinceShot_ += dt;
    // optic: exponential approach, so the raise takes the same time at any frame rate
    bool aimed = ads && alive && !throwing && weaponHasOptic(lastWeaponShown_) && shown == lastWeaponShown_ && wishWeapon == shown;
    float adsTarget = aimed ? 1.0f : 0.0f;
    float adsBefore = ads_;
    ads_ += (adsTarget - ads_) * (1.0f - std::exp(-dt * 16.0f));
    if (std::fabs(adsTarget - ads_) < 0.003f) ads_ = adsTarget;
    if (ads_ != adsBefore && ads_ == adsTarget) LOGD("optic %s: %s", aimed ? "up" : "down", weaponDef(lastWeaponShown_).name);
    zoom_ = std::pow(weaponDef(lastWeaponShown_).adsZoom, ads_);

    auto decay = [&](float& v, float rate) { v = std::max(0.0f, v - dt * rate); };
    decay(landDip_, 40.0f);
    decay(kick_, 5.0f);
    decay(muzzleFlash_, 24.0f);
    recoil_.step(dt);
    // camera roll into strafes, more when dead
    float side = dot(pm.velocity, yawToRight(yaw));
    float rollTarget = alive ? clampf(side / 320.0f, -1.0f, 1.0f) * 1.5f * cfg_->getFloat("cl_roll", 1.0f) : 35.0f;
    rollSmooth_ += (rollTarget - rollSmooth_) * (1.0f - std::exp(-dt * 10.0f));
    decay(damageFx_, 1.6f);
    for (float& e : hurtEdge_) decay(e, alive ? 1.25f : 0.5f);
    for (HurtFrom& h : hurtFrom_) decay(h.strength, 0.9f);
    while (!hurtFrom_.empty() && hurtFrom_.front().strength <= 0) hurtFrom_.pop_front();
    if (time - testLast_ > 4.0f) testLine_.clear();
    decay(flashFx_, 2.5f);
    decay(glitchFx_, 2.5f);
    decay(shake_, 3.0f);
    decay(hitMarker_, 4.0f);
    center.age += dt;
    pickupAge_ += dt;
    for (auto& k : killFeed) k.age += dt;
    while (!killFeed.empty() && killFeed.front().age > 6.0f) killFeed.pop_front();
    for (auto& c : chatLog) c.second += dt;

    // remote players: walk cycles, death times, hit flashes, footsteps
    for (auto& f : pfx_) decay(f.hitFlash, 5.0f);
    for (const RemotePlayerView& p : s.remotePlayers()) {
        if (p.id >= kMaxPlayers) continue;
        PlayerFx& f = pfx_[p.id];
        bool palive = p.flags & NPF_ALIVE;
        if (!palive && f.wasAlive) f.deadSince = time;
        if (palive) f.deadSince = -1;
        f.wasAlive = palive;
        if (palive) reloadSounds(f.reload, p.reload, &p.origin);
        f.reload = p.reload;
        float sp = hlen(p.velocity);
        bool ground = p.flags & NPF_GROUND;
        if (palive) f.anim.update(dt, p.velocity, p.yaw, ground, p.flags & NPF_CROUCH);
        if (palive && ground && sp > 150) {
            f.stepAccum += sp * dt;
            if (f.stepAccum > 120.0f) {
                f.stepAccum = 0;
                a_->play((SoundId)(SND_STEP1 + p.id % 4), p.origin, 0.4f);
            }
        }
        if (palive && ground && !f.wasOnGround) a_->play(SND_LAND, p.origin, 0.4f);
        f.wasOnGround = ground;
    }

    // rockets: trails + looping whine
    std::vector<ProjectileView> rockets = s.projectiles();
    for (auto& [id, g] : grenadeFx_) g.age += dt;
    std::erase_if(grenadeFx_, [](const auto& g) { return g.second.age > 4.0f; });
    for (const ProjectileView& r : rockets)
        if (r.grenade) grenadeFx_[r.id].spin += length(r.vel) * dt * 1.1f;  // tumbles in the air, rolls out on the ground
    const int me = s.clientId();
    std::erase_if(rockets, [&](const ProjectileView& r) { return r.grenade || r.owner == me; });  // own ones are predicted
    if (auto map = s.map()) {
        const std::vector<RemotePlayerView> others = s.remotePlayers();
        for (OwnRocket& r : ownRockets_) {
            Vec3 at;
            if (stepRocket(map->collision, r.r, dt, others, at)) {
                r.done = true;
                rocketBlast(at);
                ownBlasts_.push_back({at, now_});
                if (r.loop >= 0) a_->stopLoop(r.loop);
                continue;
            }
            r_->particles.rocketTrail(r.r.pos);
            if (r.loop < 0) r.loop = a_->startLoop(SND_LOOP_ROCKET, r.r.pos, 0.7f, false, AudioBus::Sfx, 120.0f);
            else a_->setLoop(r.loop, r.r.pos, 0.7f);
        }
        std::erase_if(ownRockets_, [](const OwnRocket& r) { return r.done; });
    }
    while (!ownBlasts_.empty() && now_ - ownBlasts_.front().time > 1.5f) ownBlasts_.pop_front();
    for (Scorch& c : scorches_) c.age += dt;
    while (!scorches_.empty() && scorches_.front().age > 14.0f) scorches_.pop_front();
    for (auto it = rocketLoops_.begin(); it != rocketLoops_.end();) {
        bool live = std::any_of(rockets.begin(), rockets.end(), [&](const ProjectileView& r) { return r.id == it->first; });
        if (!live) {
            a_->stopLoop(it->second);
            it = rocketLoops_.erase(it);
        } else {
            ++it;
        }
    }
    for (const ProjectileView& r : rockets) {
        r_->particles.rocketTrail(r.pos);
        auto it = rocketLoops_.find(r.id);
        if (it == rocketLoops_.end()) {
            if (rocketLoops_.size() < 6) rocketLoops_[r.id] = a_->startLoop(SND_LOOP_ROCKET, r.pos, 0.7f, false, AudioBus::Sfx, 120.0f);
        } else {
            a_->setLoop(it->second, r.pos, 0.7f);
        }
    }

    for (auto& l : lights_) l.life -= dt;
    lights_.erase(std::remove_if(lights_.begin(), lights_.end(), [](const TempLight& l) { return l.life <= 0; }), lights_.end());

    // signal static when the link is down or we're dead
    float lost = s.state() == ConnState::SignalLost ? 1.0f : 0.0f;
    if (staticLoop_ >= 0) a_->setLoop(staticLoop_, {}, std::max(lost * 0.6f, alive ? 0.0f : 0.08f));

    r_->particles.update(dt);
    a_->setListener(eyePos_, anglesToForward(yaw, pitch), pm.velocity);
}

void GameView::buildScene(SceneView& v, ClientSession& s, float yaw, float pitch, float time, float aspect) {
    bool alive = s.localAlive();
    v.time = time;
    Camera& cam = v.cam;
    float bob = std::sin(bobPhase_) * bobAmount_;
    float bobUp = std::fabs(std::cos(bobPhase_)) * bobAmount_ * 1.5f * cfg_->getFloat("cl_bob", 1.0f);
    // The server fires from the eye along the sent yaw/pitch. Aiming removes every camera offset, so
    // the screen center is that exact line.
    float hip = 1.0f - ads_;
    cam.pos = eyePos_ + Vec3{0, (bobUp - landDip_) * hip, 0};
    float sh = shake_ * shake_ * hip;
    cam.yaw = yaw + (hash01((uint32_t)(time * 60)) - 0.5f) * sh * 3.0f;
    cam.pitch = pitch + (hash01((uint32_t)(time * 60) + 99u) - 0.5f) * sh * 3.0f;
    cam.roll = rollSmooth_ * (alive ? hip : 1.0f);
    float fov = clampf(cfg_->getFloat("cl_fov", 100.0f), 60.0f, 130.0f);
    fov = 2.0f * std::atan(std::tan(fov * kDeg2Rad * 0.5f) / zoom_) * kRad2Deg;
    cam.fovY = Camera::vfovFromHfov43(fov);
    cam.aspect = aspect;
    (void)bob;

    // remote players
    v.players.clear();
    for (const RemotePlayerView& p : s.remotePlayers()) {
        RenderPlayer rp;
        rp.id = p.id;
        rp.origin = p.origin;
        rp.velocity = p.velocity;
        rp.yaw = p.yaw;
        rp.pitch = p.pitch;
        rp.alive = p.flags & NPF_ALIVE;
        rp.crouched = p.flags & NPF_CROUCH;
        rp.onGround = p.flags & NPF_GROUND;
        rp.weapon = p.weapon;
        const int team = s.teamMode() ? s.teamOf(p.id) : -1;
        rp.color = team >= 0 ? teamColor(team) : playerColor(p.id);
        rp.team = team >= 0;
        rp.protectedFlicker = p.flags & NPF_PROTECTED;
        if (p.id < kMaxPlayers) {
            const PlayerFx& f = pfx_[p.id];
            rp.hitFlash = f.hitFlash * 0.4f;
            rp.anim = f.anim;
            rp.anim.flinch = f.hitFlash * f.hitFlash;
            rp.anim.reload = p.reload;
            rp.anim.throwMs = p.throwMs;
            rp.deadTime = f.deadSince < 0 ? 0 : time - f.deadSince;
        }
        v.players.push_back(rp);
    }
    // flags, and screen markers for flags and teammates
    v.flags.clear();
    markers_.clear();
    const Mat4 vp = cam.viewProj();
    auto mark = [&](const Vec3& at, int team, bool flag, const std::string& label) {
        Vec4 c = vp * Vec4(at, 1.0f);
        if (c.w < 1.0f) return;
        float x = c.x / c.w, y = c.y / c.w;
        if (std::fabs(x) > 1.0f || std::fabs(y) > 1.0f) return;
        markers_.push_back({0.5f + 0.5f * x, 0.5f - 0.5f * y, team, flag, length(at - eyePos_), label});
    };
    if (const auto map = s.map(); map && s.mode() == GM_CTF) {
        for (int t = 0; t < 2; ++t) {
            const NetFlag& f = s.lastSnapshot().flags[t];
            RenderFlag rf;
            rf.pos = f.pos;
            rf.base = map->flagBase[t];
            rf.color = teamColor(t);
            rf.carried = f.state == FlagState::Carried;
            rf.show = !(rf.carried && f.carrier == s.clientId());
            for (const RemotePlayerView& p : s.remotePlayers())
                if (rf.carried && p.id == f.carrier) { rf.pos = p.origin; rf.carrierYaw = p.yaw; }
            v.flags.push_back(rf);
            if (rf.show) mark(rf.pos + Vec3{0, 72, 0}, t, true, f.state == FlagState::Dropped ? "DROPPED" : (rf.carried ? "TAKEN" : ""));
        }
    }
    if (s.teamMode() && alive)
        for (const RemotePlayerView& p : s.remotePlayers())
            if ((p.flags & NPF_ALIVE) && s.teamOf(p.id) == s.localTeam()) mark(p.origin + Vec3{0, 74, 0}, s.localTeam(), false, s.playerName(p.id));
    // items
    v.items.clear();
    if (const auto map = s.map()) {
        uint64_t mask = s.itemMask();
        for (size_t i = 0; i < map->items.size() && i < 64; ++i)
            if (mask & (1ull << i)) v.items.push_back({map->items[i].type, map->items[i].pos, (float)i * 1.7f});
    }
    // projectiles
    v.rockets.clear();
    v.dyn.clear();
    v.scorches.clear();
    for (const Scorch& c : scorches_) v.scorches.push_back({c.pos, 46.0f * std::min(1.0f, c.age * 12.0f) * saturate((14.0f - c.age) / 3.0f)});
    for (const ProjectileView& r : s.projectiles()) {
        if (r.grenade) {
            auto fx = grenadeFx_.find(r.id);
            float age = fx == grenadeFx_.end() ? 0.0f : fx->second.age;
            v.rockets.push_back({r.pos, r.vel, true, fx == grenadeFx_.end() ? 0.0f : fx->second.spin});
            // a red lamp that blinks faster as the fuse runs down
            if (std::fmod(age * (2.5f + age * 2.5f), 1.0f) < 0.45f) v.dyn.push_back({r.pos + Vec3{0, 5, 0}, 70.0f, {1.3f, 0.12f, 0.06f}});
            continue;
        }
        if (r.owner == s.clientId()) continue;  // drawn from the prediction below
        v.rockets.push_back({r.pos, r.vel});
        v.dyn.push_back({r.pos, 200.0f, {1.0f, 0.55f, 0.2f}});
    }
    for (const OwnRocket& r : ownRockets_) {
        v.rockets.push_back({r.r.pos, r.r.vel});
        v.dyn.push_back({r.r.pos, 200.0f, {1.0f, 0.55f, 0.2f}});
    }
    for (const TempLight& l : lights_) {
        DynamicLight d = l.l;
        d.color = d.color * (l.life / l.maxLife);
        v.dyn.push_back(d);
    }
    if (muzzleFlash_ > 0) v.dyn.push_back({eyePos_ + anglesToForward(yaw, pitch) * 30.0f, 180.0f, weaponColor(s.lastSnapshot().weapon) * muzzleFlash_});
    std::sort(v.dyn.begin(), v.dyn.end(), [&](const DynamicLight& a, const DynamicLight& b) {
        return length(a.pos - eyePos_) < length(b.pos - eyePos_);
    });
    if (v.dyn.size() > 8) v.dyn.resize(8);

    // first-person weapon
    bool scoped = weaponSight(lastWeaponShown_).overlay > 0 && ads_ > 0.8f;  // the HUD scope replaces the gun
    v.vm.show = alive && !scoped && cfg_->getBool("cl_drawgun", true);
    v.vm.weapon = lastWeaponShown_;
    v.vm.offset = {bob * 1.2f, -std::fabs(bob) * 0.8f, 0};  // faded out by the renderer while aiming
    v.vm.kick = kick_;
    v.vm.throwMs = s.localThrowMs();
    v.vm.lower = weaponLower_;
    v.vm.reload = lastWeaponShown_ == s.heldWeapon() ? s.localReload() : 0.0f;
    v.vm.grenades = s.lastSnapshot().ammo[WP_GRENADE];
    v.vm.flash = muzzleFlash_;
    v.vm.flashPhase = muzzlePhase_;
    v.vm.ads = ads_;
    float b = clampf((sinceShot_ - 0.3f) / 0.6f, 0.0f, 1.0f);
    v.vm.bolt = std::sin(b * kPi);
}

void GameView::fillHud(HudData& h, ClientSession& s, bool singlePlayer) {
    const SnapshotMsg& sn = s.lastSnapshot();
    h.health = sn.health;
    h.armor = sn.armor;
    h.weapon = sn.weapon;
    h.weaponMask = sn.weaponMask;
    h.mag = sn.weapon == s.heldWeapon() ? s.localMag() : sn.mag[sn.weapon];
    h.reserve = std::max(0, (int)sn.ammo[sn.weapon] - (int)sn.mag[sn.weapon]);
    h.reload = s.localReload();
    h.grenades = sn.ammo[WP_GRENADE];
    h.hitMarkerKill = hitMarkerKill_;
    for (int i = 0; i < 4; ++i) h.hurtEdge[i] = hurtEdge_[i];
    for (const HurtFrom& f : hurtFrom_) h.hurtFrom.push_back({angleNormalize180(f.yaw - localYaw_), std::min(1.0f, f.strength * 1.5f)});
    h.testLine = testLine_;
    h.timeLimited = s.welcome().timeLimitSec > 0;
    h.weaponNameAge = nameAge_;
    h.redDot = lastWeaponShown_ == WP_NOISE ? ads_ : 0.0f;
    h.scope = weaponSight(lastWeaponShown_).overlay > 0 ? ads_ : 0.0f;
    h.scopeKind = weaponSight(lastWeaponShown_).overlay;
    h.ironSight = weaponSight(lastWeaponShown_).overlay == 0 && lastWeaponShown_ != WP_NOISE ? ads_ : 0.0f;
    h.hitMarkerHead = hitMarkerHead_;
    h.alive = sn.selfAlive != 0;
    h.respawnIn = sn.respawnMs / 1000.0f;
    h.matchState = sn.matchState;
    h.timeLeftMs = s.timeLeftMs();
    h.fragLimit = s.welcome().fragLimit;
    h.myId = s.clientId();
    h.scores = &s.scores();
    h.mapName = s.map() ? s.map()->name : "";
    h.serverName = s.welcome().serverName;
    h.ping = s.pingMs();
    h.inBps = s.bytesInPerSec();
    h.outBps = s.bytesOutPerSec();
    h.loss = s.packetLoss();
    h.snapsPerSec = s.snapshotsPerSec();
    h.predError = s.predictionErrorUnits();
    h.singlePlayer = singlePlayer;
    h.hitMarker = hitMarker_;
    h.speed = hlen(s.localMoveInterpolated().velocity);
    h.killFeed = &killFeed;
    h.chat = &chatLog;
    h.center = &center;
    h.pickupText = pickupText_;
    h.mode = s.mode();
    h.myTeam = s.teamMode() ? s.localTeam() : -1;
    h.captureLimit = s.welcome().captureLimit;
    for (int t = 0; t < 2; ++t) {
        h.teamScore[t] = sn.teamScore[t];
        h.flagState[t] = (int)sn.flags[t].state;
        if (sn.flags[t].state == FlagState::Carried && sn.flags[t].carrier == s.clientId()) h.carryingFlag = true;
    }
    h.markers = markers_;
    h.pickupAge = pickupAge_;
}

PostFrameFx GameView::frameFx(const ClientSession& s) const {
    PostFrameFx fx;
    fx.damage = damageFx_;
    fx.flash = flashFx_;
    fx.glitch = std::min(1.0f, glitchFx_);
    fx.signalLoss = s.state() == ConnState::SignalLost ? 0.85f : (s.localAlive() ? 0.0f : 0.12f);
    return fx;
}

}  // namespace da
