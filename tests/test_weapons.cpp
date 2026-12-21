// Hit zones, damage, accuracy, weapon selection and the character rig.
#include "gameplay/recoil.h"
#include "assets/player_rig.h"
#include "bots/bot.h"
#include "bots/navgraph.h"
#include "client/weapon_input.h"
#include "gameplay/game_world.h"
#include "gameplay/hitbox.h"
#include "test_framework.h"

using namespace da;

namespace {
// Shooter at the origin looking down +X, target `dist` ahead, match live.
struct Range {
    std::shared_ptr<MapData> map;
    std::unique_ptr<GameWorld> w;
    int a = 0, b = 0;
    explicit Range(float dist = 400) {
        std::string err;
        map = parseMap("box -4096 -32 -4096 4096 0 4096 concrete\nspawn 0 1 0 0\nspawn 500 1 0 180\n", err);
        w = std::make_unique<GameWorld>(map, 5);
        a = w->addPlayer("A", false);
        b = w->addPlayer("B", false);
        while (w->matchState() != MatchState::Live) w->tick();
        shooter().pm = target().pm = PlayerMove{};
        target().pm.origin = {dist, 0, 0};
        shooter().spawnProtectMs = target().spawnProtectMs = 0;
        for (int i = 0; i < WP_COUNT; ++i) { shooter().hasWeapon[i] = true; shooter().ammo[i] = weaponDef(i).maxAmmo; shooter().mag[i] = weaponDef(i).magSize; }
        for (int i = 0; i < 30; ++i) w->tick();
        w->takeEvents();
    }
    Player& shooter() { return w->players()[a]; }
    Player& target() { return w->players()[b]; }
    UserCmd cmd(int weapon, Vec3 at, uint8_t buttons) {
        Vec3 d = at - shooter().eye();
        UserCmd c;
        c.weapon = (uint8_t)weapon;
        c.buttons = buttons;
        c.yaw = std::atan2(d.z, d.x) * kRad2Deg;
        c.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * kRad2Deg;
        c.viewTimeMs = w->timeMs();
        return c;
    }
    void step(const UserCmd& c, int ticks = 1) {
        for (int i = 0; i < ticks; ++i) {
            UserCmd n = c;
            n.viewTimeMs = w->timeMs();
            w->runPlayerCmd(a, n);
            w->tick();
        }
    }
    // Draws and aims the weapon, then fires exactly one shot; returns all events of that tick.
    std::vector<GameEvent> shoot(int weapon, Vec3 at) {
        step(cmd(weapon, at, BTN_AIM), 30);
        w->takeEvents();
        shooter().weaponReadyMs = 0;
        step(cmd(weapon, at, BTN_AIM | BTN_ATTACK));
        return w->takeEvents();
    }
};
const GameEvent* find(const std::vector<GameEvent>& v, EventType t) {
    for (const GameEvent& e : v) if (e.type == t) return &e;
    return nullptr;
}
}  // namespace

TEST(hitbox_zones) {
    float t = 0;
    const Vec3 ray{1000, 0, 0};
    CHECK(tracePlayerHit({-500, 52, 0}, ray, {}, false, t) == HitZone::Head);
    CHECK_NEAR(t, 0.4935, 1e-4);
    CHECK(tracePlayerHit({-500, 58, 0}, ray, {}, false, t) == HitZone::Head);   // the top of the visible head counts
    CHECK(tracePlayerHit({-500, 30, 0}, ray, {}, false, t) == HitZone::Body);
    CHECK(tracePlayerHit({-500, 3, 0}, ray, {}, false, t) == HitZone::Body);
    CHECK(tracePlayerHit({-500, 52, 11}, ray, {}, false, t) == HitZone::None);  // beside the head, over the shoulder
    CHECK(tracePlayerHit({-500, 61, 0}, ray, {}, false, t) == HitZone::None);   // over the head
    CHECK(tracePlayerHit({-500, 30, 16}, ray, {}, false, t) == HitZone::None);
    // a rising shot at the face clips the edge of the wide body volume but is still a headshot
    CHECK(tracePlayerHit({-100, 12, 0}, Vec3{100, 40, 0} * 2.0f, {}, false, t) == HitZone::Head);
    // straight down onto the head, and up through the feet
    CHECK(tracePlayerHit({0, 200, 0}, {0, -300, 0}, {}, false, t) == HitZone::Head);
    CHECK(tracePlayerHit({0, -100, 0}, {0, 300, 0}, {}, false, t) == HitZone::Body);
    // crouching lowers both zones
    CHECK(tracePlayerHit({-500, 35, 0}, ray, {}, true, t) == HitZone::Head);
    CHECK(tracePlayerHit({-500, 52, 0}, ray, {}, true, t) == HitZone::None);
    CHECK(tracePlayerHit({-500, 20, 0}, ray, {}, true, t) == HitZone::Body);
}

TEST(server_scores_body_and_head_hits) {
    const WeaponDef& d = weaponDef(WP_SNIPER);
    {
        Range r;
        auto ev = r.shoot(WP_SNIPER, {400, 30, 0});
        const GameEvent *shot = find(ev, EventType::Shot), *hit = find(ev, EventType::Hit);
        CHECK(shot && shot->b == SHOT_PLAYER && !(shot->flags & EVF_HEADSHOT));
        CHECK(hit && hit->c == d.damage && !(hit->flags & EVF_HEADSHOT));
        CHECK(r.target().alive && r.target().health == 100 - d.damage);
    }
    {
        Range r;
        r.target().armor = 100;  // even plating does not save a full-health player
        auto ev = r.shoot(WP_SNIPER, {400, 52, 0});
        const GameEvent *hit = find(ev, EventType::Hit), *kill = find(ev, EventType::Kill);
        CHECK(hit && (hit->flags & EVF_HEADSHOT) && hit->c == (int)std::lround(d.damage * d.headMul));
        CHECK(kill && (kill->flags & EVF_HEADSHOT) && kill->c == WP_SNIPER && kill->b == r.b);
        CHECK(!r.target().alive);
    }
    {
        Range r;
        auto ev = r.shoot(WP_SNIPER, {400, 53, 12});
        CHECK(!find(ev, EventType::Hit));
        CHECK(r.target().health == 100);
    }
}

TEST(armor_absorbs_its_share_without_rounding_up) {
    Range r;
    r.target().armor = 50;
    r.shoot(WP_NOISE, {400, 30, 0});
    const int dmg = weaponDef(WP_NOISE).damage;
    const int save = (int)(dmg * kArmorAbsorb);
    CHECK(save > 0 && r.target().armor == 50 - save);
    CHECK(r.target().health == 100 - (dmg - save));
}

TEST(automatics_kill_without_emptying_the_magazine) {
    for (int weapon : {WP_NOISE, WP_STATIC_RIFLE, WP_CUTTER}) {
        // theoretical: full health, every bullet a body hit
        int need = (100 + weaponDef(weapon).damage - 1) / weaponDef(weapon).damage;
        CHECK(need <= 5);
        CHECK(need >= 4);  // still a fight, not a one-tap
        CHECK(need * 3 <= weaponDef(weapon).magSize);  // a magazine is worth several players
        // practical: sustained fire from the hip at 250 units, spread and bloom included
        Range r(250);
        r.step(r.cmd(weapon, {250, 30, 0}, 0), 30);
        int before = r.shooter().ammo[weapon], ticks = 0;
        while (r.target().alive && ticks++ < 180) r.step(r.cmd(weapon, {250, 30, 0}, BTN_ATTACK));
        int used = before - r.shooter().ammo[weapon];
        fprintf(stderr, "    %s: %d rounds, %.2f s\n", weaponDef(weapon).name, used, ticks / kTickRate);
        CHECK(!r.target().alive);
        CHECK(used <= 8);
    }
}

TEST(aimed_shots_follow_the_sent_view_angles) {
    for (int weapon : {WP_NOISE, WP_SNIPER}) {
        float worstAimed = 0, worstHip = 0;
        for (int mode = 0; mode < 2; ++mode) {
            Range r;
            r.target().pm.origin = {0, 0, 2000};
            uint8_t aim = mode ? BTN_AIM : 0;
            UserCmd c;
            c.weapon = (uint8_t)weapon;
            c.yaw = 37;
            c.pitch = 21;
            c.buttons = aim;
            r.step(c, 30);
            for (int i = 0; i < 15; ++i) {
                r.w->takeEvents();
                r.shooter().mag[weapon] = 1;
                r.shooter().weaponReadyMs = 0;
                c.buttons = aim | BTN_ATTACK;
                r.step(c);
                auto ev = r.w->takeEvents();
                const GameEvent* s = find(ev, EventType::Shot);
                CHECK(s != nullptr);
                if (!s) continue;
                CHECK(length(s->p0 - r.shooter().eye()) < 0.01f);  // from the eye, where the camera is
                float off = length(normalize(s->p1 - s->p0) - anglesToForward(37, 21));
                (mode ? worstAimed : worstHip) = std::max(mode ? worstAimed : worstHip, off);
            }
        }
        fprintf(stderr, "    %s: hip %.4f rad, aimed %.4f rad\n", weaponDef(weapon).name, worstHip, worstAimed);
        CHECK(worstAimed <= weaponDef(weapon).adsSpread + 1e-4f);
        CHECK(worstHip > worstAimed * 2);
    }
}

TEST(lag_compensation_clamps_future_view_times) {
    Range r;
    // the target was at z=0 until now and has just moved well clear
    r.step(r.cmd(WP_SNIPER, {400, 30, 0}, BTN_AIM), 30);
    for (int i = 0; i < 6; ++i) { r.target().pm.origin = {400, 0, 200}; r.step(r.cmd(WP_SNIPER, {400, 30, 0}, BTN_AIM)); }
    UserCmd c = r.cmd(WP_SNIPER, {400, 30, 0}, BTN_AIM | BTN_ATTACK);
    c.viewTimeMs = r.w->timeMs() + 5000;  // a fast clock must not buy a 300 ms rewind
    r.shooter().weaponReadyMs = 0;
    r.w->runPlayerCmd(r.a, c);
    CHECK(r.target().health == 100);
    c.viewTimeMs = r.w->timeMs() - 200;  // an honest delay still is compensated
    r.shooter().weaponReadyMs = 0;
    r.w->runPlayerCmd(r.a, c);
    CHECK(r.target().health < 100);
}

TEST(empty_weapon_falls_back_while_firing) {
    Range r;
    r.target().pm.origin = {0, 0, 2000};
    UserCmd c = r.cmd(WP_SNIPER, {400, 30, 0}, 0);
    r.step(c, 20);
    r.shooter().ammo[WP_SNIPER] = r.shooter().mag[WP_SNIPER] = 0;
    c.buttons = BTN_ATTACK;  // the client still asks for the empty weapon
    r.step(c, 60);
    CHECK(r.shooter().weapon == WP_NOISE);
    CHECK(r.shooter().ammo[WP_NOISE] < weaponDef(WP_NOISE).maxAmmo);
    c.buttons = 0;
    r.step(c, 20);
    CHECK(r.shooter().weapon == WP_SNIPER);  // selecting it on purpose stays possible
}

TEST(weapon_cycling_skips_missing_and_wraps) {
    const unsigned mask = (1 << WP_NOISE) | (1 << WP_SNIPER) | (1 << WP_CUTTER);
    CHECK(cycleWeapon(WP_NOISE, mask, 1) == WP_SNIPER);
    CHECK(cycleWeapon(WP_SNIPER, mask, 1) == WP_CUTTER);
    CHECK(cycleWeapon(WP_CUTTER, mask, 1) == WP_NOISE);
    CHECK(cycleWeapon(WP_NOISE, mask, -1) == WP_CUTTER);
    CHECK(cycleWeapon(WP_CUTTER, mask, -1) == WP_SNIPER);
    CHECK(cycleWeapon(WP_NOISE, 1 << WP_NOISE, 1) == WP_NOISE);
    CHECK(cycleWeapon(WP_NOISE, 1 << WP_NOISE, -1) == WP_NOISE);
}

TEST(wheel_changes_weapon_exactly_once) {
    const int keys[WP_COUNT] = {30, 31, 32, 33, 34, 35};
    const unsigned all = (1 << WP_COUNT) - 1;
    CHECK(wheelWeapon(false, keys, 20, false, WP_NOISE, all) == WP_LAUNCHER);
    CHECK(wheelWeapon(true, keys, 20, false, WP_NOISE, all) == WP_GRENADE);
    // bound to a slot: that weapon, without an extra step; a missing weapon changes nothing
    const int slot[WP_COUNT] = {30, 31, kBindWheelUp, 33, 34, 35};
    CHECK(wheelWeapon(true, slot, 20, false, WP_NOISE, all) == WP_SNIPER);
    CHECK(wheelWeapon(true, slot, 20, false, WP_NOISE, 1 << WP_NOISE) == WP_NOISE);
    CHECK(wheelWeapon(false, slot, 20, false, WP_NOISE, all) == WP_LAUNCHER);
    // NEXT WEAPON on either direction goes forward there and backward on the other
    CHECK(wheelWeapon(true, keys, kBindWheelUp, false, WP_NOISE, all) == WP_LAUNCHER);
    CHECK(wheelWeapon(false, keys, kBindWheelUp, false, WP_NOISE, all) == WP_GRENADE);
    CHECK(wheelWeapon(false, keys, kBindWheelDown, false, WP_NOISE, all) == WP_LAUNCHER);
    CHECK(wheelWeapon(true, keys, 20, true, WP_SNIPER, all) == WP_SNIPER);  // wheel used for e.g. jump
}

TEST(mouse_2_is_the_right_button) {
    const int sdlLeft = 1, sdlMiddle = 2, sdlRight = 3;
    CHECK(mouseNumber(sdlLeft) == 1);
    CHECK(mouseNumber(sdlRight) == 2);
    CHECK(mouseNumber(sdlMiddle) == 3);
    for (int b = 1; b <= 5; ++b) CHECK(mouseNumber(mouseNumber(b)) == b);
}

TEST(wheel_notches_accumulate) {
    WheelNotches n;
    CHECK(n.add(1) == 1);
    CHECK(n.add(-2) == -2);
    int sum = 0;
    for (int i = 0; i < 8; ++i) sum += n.add(0.25f);
    CHECK(sum == 2);
    n.add(0.75f);
    CHECK(n.add(-0.5f) == 0);  // reversing discards the partial notch
    CHECK(n.add(-0.5f) == -1);
}

TEST(rig_speed_is_frame_rate_independent) {
    RigAnim slow, fast;
    Vec3 v{250, 0, 60};
    for (int i = 0; i < 30 * 2; ++i) slow.update(1 / 30.0f, v, 10, true, false);
    for (int i = 0; i < 144 * 2; ++i) fast.update(1 / 144.0f, v, 10, true, false);
    CHECK_NEAR(slow.phase, fast.phase, 0.01);
    CHECK_NEAR(slow.fwd, fast.fwd, 0.001);
    CHECK_NEAR(slow.side, fast.side, 0.001);
    for (int i = 0; i < 3; ++i) slow.update(1 / 30.0f, {}, 10, true, true);
    for (int i = 0; i < 15; ++i) fast.update(1 / 150.0f, {}, 10, true, true);
    CHECK_NEAR(slow.crouch, fast.crouch, 0.001);
}

TEST(rig_bends_knees_idles_and_stays_inside_the_hitboxes) {
    auto kneeAngle = [](const RigPose& p, int i) {
        Vec3 thigh{p.thigh[i].at(1, 0), p.thigh[i].at(1, 1), p.thigh[i].at(1, 2)};
        Vec3 shin{p.shin[i].at(1, 0), p.shin[i].at(1, 1), p.shin[i].at(1, 2)};
        return std::acos(clampf(dot(thigh, shin), -1, 1)) * kRad2Deg;
    };
    RigAnim run;
    float lo[2] = {180, 180}, hi[2] = {0, 0}, apart = 0;
    for (int i = 0; i < 120; ++i) {
        run.update(1 / 60.0f, {320, 0, 0}, 0, true, false);
        RigPose p = poseRig(run, 0, i / 60.0f, 0.3f);
        float k[2] = {kneeAngle(p, 0), kneeAngle(p, 1)};
        for (int l = 0; l < 2; ++l) { lo[l] = std::min(lo[l], k[l]); hi[l] = std::max(hi[l], k[l]); }
        apart = std::max(apart, std::fabs(k[0] - k[1]));
    }
    CHECK(hi[0] - lo[0] > 25 && hi[1] - lo[1] > 25);  // each knee works through a real range...
    CHECK(apart > 20);                                // ...and the legs alternate

    // standing still: visible but small movement, feet planted
    RigAnim still;
    RigPose first = poseRig(still, 0, 0, 0.3f);
    float sway = 0, slide = 0;
    const Vec3 ankle{0, -rig::kShin, 0}, crown{0, 58, 0};
    for (int i = 0; i < 600; ++i) {
        RigPose p = poseRig(still, 0, i / 60.0f, 0.3f);
        sway = std::max(sway, length(p.head.transformPoint(crown) - first.head.transformPoint(crown)));
        slide = std::max(slide, length(p.shin[0].transformPoint(ankle) - first.shin[0].transformPoint(ankle)));
    }
    CHECK(sway > 0.2f && sway < 3.0f);
    CHECK(slide < 0.3f);

    // the visible head lies in the head volume in every stance and view pitch
    for (int crouched = 0; crouched < 2; ++crouched)
        for (float speed : {0.0f, 320.0f})
            for (float pitch : {-60.0f, 0.0f, 60.0f}) {
                RigAnim a;
                for (int i = 0; i < 90; ++i) a.update(1 / 60.0f, {speed * (crouched ? 0.37f : 1.0f), 0, 0}, 0, true, crouched);
                Vec3 c = poseRig(a, pitch, 1.0f, 0.3f).head.transformPoint({0, 52.5f, 0});
                AABB head = playerHitboxes({}, crouched).head;
                CHECK(head.contains(c));
            }
}

// ---------------------------------------------------------------- grenades
TEST(grenade_waits_in_the_hand_then_flies_bounces_and_explodes) {
    Range r(3000);
    const int carried = r.shooter().ammo[WP_GRENADE];
    UserCmd c = r.cmd(WP_GRENADE, {3000, 48, 0}, 0);
    r.step(c, 30);  // drawn like any other weapon
    CHECK(r.shooter().weapon == WP_GRENADE && r.shooter().throwMs == 0);
    c.buttons = BTN_ATTACK;
    r.step(c, 120);  // held for two seconds
    CHECK(r.w->projectiles().empty());
    CHECK_NEAR(r.shooter().throwMs, kThrowRaiseMs, 0.01);
    CHECK(r.shooter().ammo[WP_GRENADE] == carried);
    r.w->takeEvents();
    c.buttons = 0;
    int released = -1, exploded = -1, bounces = 0;
    float top = 0;
    Vec3 blast;
    for (int i = 0; i < 200; ++i) {
        r.step(c);
        for (const Projectile& p : r.w->projectiles()) {
            top = std::max(top, p.pos.y);
            CHECK(p.pos.y > 0);  // never through the floor
        }
        for (const GameEvent& e : r.w->takeEvents()) {
            if (e.type == EventType::GrenadeThrow) released = i;
            if (e.type == EventType::GrenadeBounce) ++bounces;
            if (e.type == EventType::Explosion) { exploded = i; blast = e.p0; CHECK(e.b == 1 && e.a == r.a); }
        }
    }
    CHECK(released >= 3 && released <= 7);
    CHECK_NEAR((exploded - released) * 1000.0f / kTickRate, kGrenadeFuseMs, 40);
    CHECK(bounces >= 2 && bounces < 12);
    CHECK(top > 55);
    CHECK(blast.x > 500 && blast.x < 1400 && blast.y < 20);
    CHECK(r.shooter().ammo[WP_GRENADE] == carried - 1);
    CHECK(r.shooter().weapon == WP_GRENADE);  // there are more: it stays in the hand
    CHECK(r.shooter().throwMs == 0);
    CHECK(r.w->projectiles().empty());
    fprintf(stderr, "    flew %.0f units, %d bounces\n", blast.x, bounces);
}

TEST(grenade_count_is_limited) {
    Range r(3000);
    r.shooter().ammo[WP_GRENADE] = 2;
    r.step(r.cmd(WP_SNIPER, {3000, 48, 0}, 0), 30);
    UserCmd c = r.cmd(WP_GRENADE, {3000, 48, 0}, 0);
    r.step(c, 30);
    int thrown = 0;
    for (int i = 0; i < 400; ++i) {
        c.buttons = i % 60 < 5 ? BTN_ATTACK : 0;
        r.step(c);
        for (const GameEvent& e : r.w->takeEvents()) thrown += e.type == EventType::GrenadeThrow;
    }
    CHECK(thrown == 2);
    CHECK(r.shooter().ammo[WP_GRENADE] == 0 && r.shooter().throwMs == 0);
    CHECK(!r.shooter().hasWeapon[WP_GRENADE]);
    CHECK(r.shooter().weapon == WP_SNIPER);  // back to what was held before
}

TEST(putting_the_grenade_away_cancels_the_throw) {
    Range r(3000);
    r.step(r.cmd(WP_GRENADE, {3000, 48, 0}, 0), 30);
    r.step(r.cmd(WP_GRENADE, {3000, 48, 0}, BTN_ATTACK), 60);
    CHECK_NEAR(r.shooter().throwMs, kThrowRaiseMs, 0.01);
    r.step(r.cmd(WP_NOISE, {3000, 48, 0}, 0), 60);
    CHECK(r.shooter().weapon == WP_NOISE && r.shooter().throwMs == 0);
    CHECK(r.w->projectiles().empty());
    CHECK(r.shooter().ammo[WP_GRENADE] == weaponDef(WP_GRENADE).maxAmmo);
}

// ---------------------------------------------------------------- magazines
TEST(magazine_empties_then_reloads_from_the_reserve) {
    for (int weapon = 0; weapon < WP_GRENADE; ++weapon) {
        const WeaponDef& d = weaponDef(weapon);
        Range r;
        r.target().pm.origin = {0, 0, 3000};
        UserCmd c = r.cmd(weapon, {400, 60, 0}, 0);
        r.step(c, 30);
        r.shooter().ammo[weapon] = d.magSize + 2;  // one full magazine and two loose rounds
        c.buttons = BTN_ATTACK;
        int shots = 0, gap = 0, longest = 0;
        for (int i = 0; i < 60 * 16; ++i) {
            int before = r.shooter().ammo[weapon];
            r.step(c);
            if (r.shooter().weapon != weapon) break;  // nothing left at all
            gap = r.shooter().ammo[weapon] < before ? 0 : gap + 1;
            shots += before - r.shooter().ammo[weapon];
            if (shots == d.magSize) longest = std::max(longest, gap);
        }
        CHECK(shots == d.magSize + 2);
        CHECK(longest * 1000.0f / kTickRate >= d.reloadMs);  // no shooting during the reload
        CHECK(longest * 1000.0f / kTickRate <= d.reloadMs + d.refireMs + 60);
    }
}

TEST(reload_can_be_started_by_hand_and_is_lost_on_a_weapon_change) {
    Range r;
    r.target().pm.origin = {0, 0, 3000};
    Player& p = r.shooter();
    const WeaponDef& d = weaponDef(WP_NOISE);
    r.step(r.cmd(WP_NOISE, {400, 60, 0}, BTN_RELOAD), 30);
    CHECK(p.reloadMs == 0);  // full magazine: nothing to do
    p.mag[WP_NOISE] = 10;
    int total = p.ammo[WP_NOISE];
    r.step(r.cmd(WP_NOISE, {400, 60, 0}, BTN_RELOAD));
    CHECK(p.reloadMs > 0);
    r.step(r.cmd(WP_NOISE, {400, 60, 0}, 0), 30);
    CHECK(p.reloadMs > 0 && p.mag[WP_NOISE] == 10);  // it runs on by itself
    r.step(r.cmd(WP_SNIPER, {400, 60, 0}, 0), 5);
    r.step(r.cmd(WP_NOISE, {400, 60, 0}, 0), 5);
    CHECK(p.reloadMs == 0 && p.mag[WP_NOISE] == 10);
    r.step(r.cmd(WP_NOISE, {400, 60, 0}, BTN_RELOAD), (int)(d.reloadMs / 1000.0f * kTickRate) + 3);
    CHECK(p.mag[WP_NOISE] == d.magSize);
    CHECK(p.ammo[WP_NOISE] == total);  // a reload moves rounds, it does not make or lose any
}

TEST(sandbox_gives_people_everything_and_never_runs_dry) {
    std::string err;
    auto map = parseMap("box -4096 -32 -4096 4096 0 4096 concrete\nspawn 0 1 0 0\n", err);
    GameWorld w(map, 5);
    MatchRules rules;
    rules.sandbox = true;
    rules.timeLimitSec = rules.fragLimit = 0;
    w.setRules(rules);
    int a = w.addPlayer("A", false), b = w.addPlayer("B", true);
    w.restartMatch();
    CHECK(w.matchState() == MatchState::Live);
    Player& p = w.players()[a];
    for (int i = 0; i < WP_COUNT; ++i) CHECK(p.hasWeapon[i] && p.ammo[i] == weaponDef(i).maxAmmo);
    CHECK(!w.players()[b].hasWeapon[WP_SNIPER]);
    UserCmd c;
    c.weapon = WP_STATIC_RIFLE;
    c.pitch = 60;
    c.buttons = BTN_ATTACK;
    int low = 99;
    for (int i = 0; i < 60 * 30; ++i) { w.runPlayerCmd(a, c); w.tick(); low = std::min(low, p.mag[WP_STATIC_RIFLE]); }
    CHECK(low == 0);  // magazines still have to be changed
    CHECK(p.ammo[WP_STATIC_RIFLE] == weaponDef(WP_STATIC_RIFLE).maxAmmo);
    CHECK(w.matchState() == MatchState::Live);
    // a target returns to the spot where it was placed
    w.placePlayer(b, {700, 0, 40}, 180);
    w.killPlayer(b, a, WP_NOISE);
    for (int i = 0; i < 60 * 6; ++i) w.tick();
    CHECK(w.players()[b].alive && length(w.players()[b].pm.origin - Vec3{700, 0, 40}) < 1);
}

// Seconds one bot needs to kill a person who strafes at medium range without shooting back.
TEST(bot_difficulty_rises_in_clear_steps) {
    std::string err;
    auto map = parseMap("box -1500 -32 -1500 1500 0 1500 concrete\nspawn 0 1 0 0\nspawn 500 1 0 180\n", err);
    NavGraph nav;
    float mean[6] = {};
    for (int skill = 1; skill <= 5; ++skill) {
        float total = 0;
        const int rounds = 24;
        for (int k = 0; k < rounds; ++k) {
            GameWorld w(map, 900 + k);
            if (nav.empty()) nav.build(*map, w.moveParams());
            int a = w.addPlayer("HUMAN", false), b = w.addPlayer("BOT", true, skill);
            Bot bot(b, skill, 40 + k * 7);
            while (w.matchState() != MatchState::Live) w.tick();
            Player &pa = w.players()[a], &pb = w.players()[b];
            pa.pm = pb.pm = PlayerMove{};
            pa.pm.origin = {450, 0, 0};
            pb.yaw = 0;
            pa.spawnProtectMs = pb.spawnProtectMs = 0;
            int t = 0;
            for (; t < 60 * 40 && pa.alive; ++t) {
                UserCmd c;
                c.yaw = 180;
                c.right = (t / 45) % 2 ? 127 : -127;
                w.runPlayerCmd(a, c);
                w.runPlayerCmd(b, bot.think(w, nav));
                w.tick();
                w.takeEvents();
            }
            total += t / kTickRate;
        }
        mean[skill] = total / rounds;
        fprintf(stderr, "    %s: %.1f s\n", botSkillName(skill), mean[skill]);
    }
    for (int s = 1; s < 5; ++s) CHECK(mean[s] > mean[s + 1] * 1.2f);
    CHECK(mean[1] > 9.0f);   // an INTERN leaves plenty of time to respond
    CHECK(mean[5] < 2.5f);
}

TEST(grenade_damage_falls_off_and_walls_stop_it) {
    auto blast = [](const char* extra, Vec3 victim, bool& killedBy) {
        std::string err;
        auto map = parseMap(std::string("box -4096 -32 -4096 4096 0 4096 concrete\nspawn 0 1 0 0\nspawn 500 1 0 180\n") + extra, err);
        GameWorld w(map, 5);
        int a = w.addPlayer("A", false), b = w.addPlayer("B", false);
        while (w.matchState() != MatchState::Live) w.tick();
        Player &pa = w.players()[a], &pb = w.players()[b];
        pa.pm = pb.pm = PlayerMove{};
        pa.pm.origin = {-1500, 0, 0};
        pa.spawnProtectMs = pb.spawnProtectMs = 0;
        UserCmd c;
        c.pitch = -80;  // straight down: it stays close to the thrower's feet
        Vec3 at;
        killedBy = false;
        for (int i = 0; i < 200; ++i) {
            c.weapon = WP_GRENADE;
            c.buttons = i >= 20 && i < 23 ? BTN_ATTACK : 0;
            w.runPlayerCmd(a, c);
            if (!w.projectiles().empty()) {
                at = w.projectiles()[0].pos;
                pa.pm.origin = {-3000, 0, 0};
                pb.pm.origin = {at.x + victim.x, 0, at.z + victim.z};  // kept at a fixed distance from it
            }
            w.tick();
            for (const GameEvent& e : w.takeEvents()) killedBy |= e.type == EventType::Kill && e.c == WP_GRENADE && e.a == a && e.b == b;
        }
        return 100 - pb.health;
    };
    bool killed = false;
    blast("", {20, 0, 0}, killed);
    CHECK(killed);
    int mid = blast("", {120, 0, 0}, killed), edge = blast("", {190, 0, 0}, killed);
    CHECK(mid > 45 && mid < 95);
    CHECK(edge > 5 && edge < mid);
    CHECK(blast("", {260, 0, 0}, killed) == 0);
    CHECK(blast("box -1440 0 -400 -1424 200 400 concrete\n", {120, 0, 0}, killed) == 0);
}

TEST(bots_throw_grenades_at_enemies) {
    std::string err;
    auto map = loadMap("sublevel9", err);
    CHECK(map != nullptr);
    if (!map) return;
    NavGraph nav;
    GameWorld w(map, 77);
    nav.build(*map, w.moveParams());
    std::vector<Bot> bots;
    for (int i = 0; i < 6; ++i) bots.emplace_back(w.addPlayer("BOT", true, 4), 4, 100 + i);
    MatchRules rules;
    rules.fragLimit = 0;
    w.setRules(rules);
    int thrown = 0, kills = 0, own = 0;
    for (int i = 0; i < 60 * 120; ++i) {
        for (Bot& b : bots) w.runPlayerCmd(b.playerId(), b.think(w, nav));
        w.tick();
        for (const GameEvent& e : w.takeEvents()) {
            thrown += e.type == EventType::GrenadeThrow;
            if (e.type == EventType::Kill && e.c == WP_GRENADE) ++(e.a == e.b ? own : kills);
        }
    }
    fprintf(stderr, "    2 minutes, 6 bots: %d grenades, %d kills, %d own goals\n", thrown, kills, own);
    CHECK(thrown >= 8);
    CHECK(own <= thrown / 6);
}

TEST(rig_raises_the_arm_and_throws) {
    auto hand = [](float ms, float pitch = 0, bool crouched = false) {
        RigAnim a;
        for (int i = 0; i < 60; ++i) a.update(1 / 60.0f, {}, 0, true, crouched);
        a.weapon = WP_GRENADE;
        a.throwMs = ms;
        RigPose p = poseRig(a, pitch, 0, 0.3f);
        return std::make_pair(p.foreArm[1].transformPoint({0, -rig::kForeArm, 0}), p.holdsGrenade);
    };
    const float headTop = 58;
    auto idle = hand(0), up = hand(kThrowRaiseMs), rel = hand(kThrowReleaseMs - 1), after = hand(kThrowReleaseMs + 70);
    CHECK(idle.second && up.second && rel.second && !after.second);
    CHECK(up.first.y > headTop - 2);                  // raised to the top of the head...
    CHECK(up.first.x < -2);                           // ...and drawn back behind it
    CHECK(rel.first.x > up.first.x + 15);             // swung forward at the release, still high
    CHECK(rel.first.y > 50);
    CHECK(after.first.y < rel.first.y - 12);          // follows through downward
    CHECK(length(hand(kThrowTotalMs - 0.01f).first - idle.first) < 0.2f);
    for (float ms = 1; ms < kThrowTotalMs; ms += 2)   // no jumps anywhere on the way
        CHECK(length(hand(ms + 2).first - hand(ms).first) < 2.6f);
    for (int c = 0; c < 2; ++c)
        for (float ms = 0; ms < kThrowTotalMs; ms += 20) {
            RigAnim a;
            for (int i = 0; i < 60; ++i) a.update(1 / 60.0f, {}, 0, true, c);
            a.weapon = WP_GRENADE;
            a.throwMs = ms;
            CHECK(playerHitboxes({}, c).head.contains(poseRig(a, 0, 1, 0.3f).head.transformPoint({0, 52.5f, 0})));
        }
}

TEST(rig_reload_moves_the_left_hand_to_the_magazine_and_back) {
    for (int weapon = 0; weapon < WP_GRENADE; ++weapon) {
        auto hand = [&](float k) {
            RigAnim a;
            a.weapon = weapon;
            a.reload = k;
            return poseRig(a, 0, 0, 0.3f).foreArm[0].transformPoint({0, -rig::kForeArm, 0});
        };
        float travel = 0;
        for (float k = 0; k < 1.0f; k += 0.004f) {
            CHECK(length(hand(k + 0.004f) - hand(k)) < 2.5f);  // no jumps
            travel = std::max(travel, length(hand(k) - hand(0)));
        }
        CHECK(travel > 5);
        CHECK(length(hand(0.9999f) - hand(0)) < 0.2f);
    }
    CHECK(!reloadPose(0.43f).magVisible && reloadPose(0.1f).magVisible && reloadPose(0.9f).magVisible);
    CHECK(reloadPose(0.1f).magOut == 0 && reloadPose(0.7f).magOut == 0);
}

TEST(recoil_climbs_less_crouched_and_settles_at_any_frame_rate) {
    auto spray = [](bool crouched) {
        Recoil r;
        for (int i = 0; i < 10; ++i) {
            r.fire(WP_STATIC_RIFLE, crouched, 0, 0.5f);
            r.step(0.1f);
        }
        return r.pitch;
    };
    const float stand = spray(false), crouch = spray(true);
    CHECK(stand > 3.0f);
    CHECK(crouch > 0.5f && crouch < stand * 0.65f);
    Recoil sniper;
    sniper.fire(WP_SNIPER, false, 0, 0.5f);
    sniper.step(0.06f);
    CHECK(sniper.pitch > 1.5f);
    sniper.step(1.2f);
    CHECK(std::fabs(sniper.pitch) < 0.1f && std::fabs(sniper.yaw) < 0.05f);
    Recoil slow, fast;
    slow.fire(WP_NOISE, false, 0, 0.3f);
    fast.fire(WP_NOISE, false, 0, 0.3f);
    for (int i = 0; i < 9; ++i) slow.step(1.0f / 30);
    for (int i = 0; i < 43; ++i) fast.step(0.3f / 43);
    CHECK_NEAR(slow.pitch, fast.pitch, 0.03f);
}

TEST(crouching_on_the_ground_tightens_the_spread) {
    for (int w : {WP_NOISE, WP_SNIPER, WP_STATIC_RIFLE, WP_CUTTER}) {
        CHECK(shotSpread(w, 0, 0, true) < shotSpread(w, 0, 0, false) * 0.7f);
        CHECK(shotSpread(w, 0, 0.01f, false) > shotSpread(w, 0, 0, false));
    }
    CHECK(shotSpread(WP_SNIPER, kAimTimeMs, 0, false) == 0.0f);
}
