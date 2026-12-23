// Team deathmatch and capture the flag: teams, spawns, friendly fire, flags, scores and the wire format.
#include <algorithm>
#include <set>

#include "bots/bot.h"
#include "bots/navgraph.h"
#include "core/fs.h"
#include "gameplay/game_world.h"
#include "networking/protocol.h"
#include "test_framework.h"

using namespace da;

namespace {
// Flat floor: red spawns and flag on the -x end, blue on the +x end, a free-for-all spawn in the middle.
std::shared_ptr<MapData> teamMap(bool flags = true) {
    std::string err;
    std::string text =
        "box -2048 -32 -2048 2048 0 2048 concrete\n"
        "spawn 0 1 600 0\n"
        "spawn -1500 1 -100 0 red\nspawn -1500 1 100 0 red\n"
        "spawn 1500 1 -100 180 blue\nspawn 1500 1 100 180 blue\n";
    if (flags) text += "flag red -1700 0 0\nflag blue 1700 0 0\n";
    auto m = parseMap(text, err);
    if (!m) fprintf(stderr, "map error: %s\n", err.c_str());
    return m;
}

void passWarmup(GameWorld& w) {
    for (int i = 0; i < (int)(kWarmupMs / 1000.0f * kTickRate) + 5; ++i) w.tick();
}

MatchRules rules(int mode) {
    MatchRules r;
    r.mode = mode;
    r.timeLimitSec = 600;
    r.fragLimit = 3;
    r.captureLimit = 2;
    return r;
}

int countEvents(const std::vector<GameEvent>& ev, EventType t) {
    int n = 0;
    for (const GameEvent& e : ev) n += e.type == t;
    return n;
}

// Fires the sniper from a at b (placed on the +x axis) until something happens.
void shoot(GameWorld& w, int a, int b) {
    auto& P = w.players();
    P[a].pm.origin = {0, 0, 0};
    P[b].pm.origin = {400, 0, 0};
    P[a].spawnProtectMs = P[b].spawnProtectMs = 0;
    P[a].hasWeapon[WP_SNIPER] = true;
    P[a].ammo[WP_SNIPER] = 10;
    P[a].mag[WP_SNIPER] = 5;
    for (int i = 0; i < 30; ++i) w.tick();
    P[a].weaponReadyMs = P[a].reloadMs = 0;
    UserCmd c;
    c.yaw = 0;
    c.weapon = WP_SNIPER;
    c.buttons = BTN_AIM;
    for (int i = 0; i < 15; ++i) { c.viewTimeMs = w.timeMs(); w.runPlayerCmd(a, c); w.tick(); }
    c.buttons = BTN_ATTACK | BTN_AIM;
    for (int i = 0; i < 6; ++i) { c.viewTimeMs = w.timeMs(); w.runPlayerCmd(a, c); w.tick(); }
}
}  // namespace

TEST(map_team_spawns_and_flags_parse) {
    auto m = teamMap();
    CHECK(m != nullptr);
    if (!m) return;
    CHECK(m->hasFlags());
    CHECK(m->spawns[0].team == -1 && m->spawns[1].team == TEAM_RED && m->spawns[4].team == TEAM_BLUE);
    CHECK_NEAR(m->flagBase[TEAM_BLUE].x, 1700.0f, 1e-4f);
    std::string err;
    CHECK(!parseMap("box -64 -32 -64 64 0 64 concrete\nspawn 0 1 0 0 green\n", err));
    CHECK(!parseMap("box -64 -32 -64 64 0 64 concrete\nspawn 0 1 0 0\nflag purple 0 0 0\n", err));
    CHECK(!teamMap(false)->hasFlags());
}

TEST(team_deathmatch_teams_spawns_and_friendly_fire) {
    GameWorld w(teamMap(), 3);
    w.setRules(rules(GM_TDM));
    int ids[4];
    for (int i = 0; i < 4; ++i) ids[i] = w.addPlayer("P" + std::to_string(i), i > 0);
    auto& P = w.players();
    CHECK(w.teamSize(TEAM_RED) == 2 && w.teamSize(TEAM_BLUE) == 2);
    passWarmup(w);
    for (int id : ids) {  // everyone starts on the own side
        const float side = P[id].team == TEAM_RED ? -1.0f : 1.0f;
        CHECK(P[id].pm.origin.x * side > 1000.0f);
    }
    int mate = -1, enemy = -1;
    for (int i = 1; i < 4; ++i) (P[ids[i]].team == P[ids[0]].team ? mate : enemy) = ids[i];
    CHECK(mate >= 0 && enemy >= 0);
    shoot(w, ids[0], mate);
    CHECK(P[mate].health == 100);  // no friendly fire
    w.takeEvents();
    P[mate].pm.origin = {0, 0, 900};
    shoot(w, ids[0], enemy);
    CHECK(P[enemy].health < 100);
    // frags count for the team; the frag limit is the team's
    for (int k = 0; k < 5 && w.matchState() == MatchState::Live; ++k) {
        P[enemy].alive = true;
        P[enemy].health = 100;
        w.killPlayer(enemy, ids[0], WP_SNIPER);
    }
    CHECK(w.teamScore(P[ids[0]].team) == 3);
    CHECK(w.matchState() == MatchState::Intermission);
    bool ended = false;
    for (const GameEvent& e : w.takeEvents())
        if (e.type == EventType::MatchEnd) ended = e.b == P[ids[0]].team + 1;
    CHECK(ended);
}

TEST(team_deathmatch_works_on_maps_without_team_spawns_and_balances) {
    std::string err;
    auto m = loadMap("sublevel9", err);
    CHECK(m != nullptr);
    if (!m) return;
    GameWorld w(m, 5);
    w.setRules(rules(GM_TDM));
    std::vector<int> ids;
    for (int i = 0; i < 6; ++i) ids.push_back(w.addPlayer("B" + std::to_string(i), true));
    CHECK(w.teamSize(TEAM_RED) == 3 && w.teamSize(TEAM_BLUE) == 3);
    // two of one team leave: a bot of the other team changes sides
    int gone = 0;
    for (int id : ids)
        if (w.players()[id].team == TEAM_RED && gone < 2) { w.removePlayer(id); ++gone; }
    w.tick();
    CHECK(std::abs(w.teamSize(TEAM_RED) - w.teamSize(TEAM_BLUE)) <= 1);
}

TEST(capture_the_flag_take_drop_return_capture) {
    GameWorld w(teamMap(), 7);
    w.setRules(rules(GM_CTF));
    CHECK(w.mode() == GM_CTF);
    int red = w.addPlayer("RED", false), blue = w.addPlayer("BLUE", false), red2 = w.addPlayer("RED2", false);
    auto& P = w.players();
    CHECK(P[red].team == TEAM_RED && P[blue].team == TEAM_BLUE && P[red2].team != P[blue].team);
    // red2 joined a 1-1 game: the team behind on a tie is red
    passWarmup(w);
    w.takeEvents();
    // own flag cannot be taken
    P[red].pm.origin = w.flag(TEAM_RED).pos;
    w.tick();
    CHECK(w.flag(TEAM_RED).state == FlagState::Home);
    // red walks onto the blue flag
    P[red].pm.origin = w.flag(TEAM_BLUE).pos + Vec3{10, 0, 0};
    w.tick();
    CHECK(w.flag(TEAM_BLUE).state == FlagState::Carried && w.flag(TEAM_BLUE).carrier == red);
    P[red].pm.origin = {300, 0, 0};
    w.tick();
    CHECK_NEAR(w.flag(TEAM_BLUE).pos.x, 300.0f, 1e-3f);  // it follows the carrier
    // dies: the flag drops where he fell, on the floor
    w.killPlayer(red, blue, WP_SNIPER);
    CHECK(w.flag(TEAM_BLUE).state == FlagState::Dropped);
    CHECK(std::fabs(w.flag(TEAM_BLUE).pos.y) < 1.0f);
    // a blue player touches it: home again
    P[blue].pm.origin = w.flag(TEAM_BLUE).pos;
    w.tick();
    CHECK(w.flag(TEAM_BLUE).state == FlagState::Home);
    auto ev = w.takeEvents();
    CHECK(countEvents(ev, EventType::FlagTaken) == 1 && countEvents(ev, EventType::FlagDropped) == 1 &&
          countEvents(ev, EventType::FlagReturned) == 1);
    // red2 takes it and brings it home twice: the capture limit ends the match
    for (int k = 0; k < 2; ++k) {
        P[blue].pm.origin = {0, 0, 1500};
        P[red2].pm.origin = w.flag(TEAM_BLUE).pos;
        w.tick();
        CHECK(w.flag(TEAM_BLUE).carrier == red2);
        P[red2].pm.origin = w.map().flagBase[TEAM_RED];
        w.tick();
        CHECK(w.flag(TEAM_BLUE).state == FlagState::Home);
    }
    CHECK(w.teamScore(TEAM_RED) == 2 && P[red2].captures == 2);
    CHECK(w.matchState() == MatchState::Intermission);
    ev = w.takeEvents();
    CHECK(countEvents(ev, EventType::FlagCaptured) == 2);
    bool redWon = false;
    for (const GameEvent& e : ev)
        if (e.type == EventType::MatchEnd) redWon = e.b == TEAM_RED + 1 && e.a == red2;
    CHECK(redWon);
}

TEST(capture_needs_the_own_flag_home_and_dropped_flags_return_by_themselves) {
    GameWorld w(teamMap(), 8);
    w.setRules(rules(GM_CTF));
    int red = w.addPlayer("RED", false), blue = w.addPlayer("BLUE", false);
    auto& P = w.players();
    passWarmup(w);
    P[red].pm.origin = w.flag(TEAM_BLUE).pos;
    P[blue].pm.origin = w.flag(TEAM_RED).pos;
    w.tick();
    CHECK(w.flag(TEAM_BLUE).carrier == red && w.flag(TEAM_RED).carrier == blue);
    P[red].pm.origin = w.map().flagBase[TEAM_RED];
    P[blue].pm.origin = {0, 0, 1500};
    w.tick();
    CHECK(w.teamScore(TEAM_RED) == 0);  // the own flag is away: no capture
    w.killPlayer(blue, red, WP_NOISE);
    CHECK(w.flag(TEAM_RED).state == FlagState::Dropped);
    P[red].pm.origin = {0, 0, -1500};
    for (int i = 0; i < kFlagReturnMs * kTickRate / 1000 + 5; ++i) w.tick();
    CHECK(w.flag(TEAM_RED).state == FlagState::Home);
    // removing the carrier drops the flag too
    w.removePlayer(red);
    CHECK(w.flag(TEAM_BLUE).state == FlagState::Dropped);
}

TEST(capture_the_flag_falls_back_to_team_deathmatch_without_flags) {
    GameWorld w(teamMap(false), 9);
    w.setRules(rules(GM_CTF));
    CHECK(w.mode() == GM_TDM);
}

TEST(protocol_carries_modes_teams_and_flags) {
    WelcomeMsg wm;
    wm.mode = GM_CTF;
    wm.captureLimit = 7;
    ByteWriter w1;
    writeWelcome(w1, wm);
    ByteReader r1(w1.data().data() + 1, w1.data().size() - 1);
    auto wr = readWelcome(r1);
    CHECK(wr && wr->mode == GM_CTF && wr->captureLimit == 7);

    SnapshotMsg sm;
    sm.teamScore[0] = 4;
    sm.teamScore[1] = -1;
    sm.flags[1] = {FlagState::Carried, 3, {10, 20, 30}};
    sm.flags[0] = {FlagState::Dropped, 255, {-5, 0, 7}};
    NetPlayer np;
    np.id = 3;
    np.flags = NPF_ALIVE | NPF_TEAM_BLUE | NPF_HAS_FLAG;
    sm.players.push_back(np);
    ByteWriter w2;
    writeSnapshot(w2, sm);
    ByteReader r2(w2.data().data() + 1, w2.data().size() - 1);
    auto sr = readSnapshot(r2);
    CHECK(sr.has_value());
    if (sr) {
        CHECK(sr->teamScore[0] == 4 && sr->teamScore[1] == -1);
        CHECK(sr->flags[1].state == FlagState::Carried && sr->flags[1].carrier == 3);
        CHECK_NEAR(sr->flags[1].pos.z, 30.0f, 0.01f);
        CHECK(sr->flags[0].state == FlagState::Dropped);
        CHECK(sr->players[0].flags == (NPF_ALIVE | NPF_TEAM_BLUE | NPF_HAS_FLAG));
    }
    // a carried flag needs a real carrier
    sm.flags[1].carrier = 200;
    ByteWriter w3;
    writeSnapshot(w3, sm);
    ByteReader r3(w3.data().data() + 1, w3.data().size() - 1);
    CHECK(!readSnapshot(r3));

    ScoresMsg sc;
    sc.entries.push_back({2, "X", 5, 1, 30, true, TEAM_BLUE, 2});
    ByteWriter w4;
    writeScores(w4, sc);
    ByteReader r4(w4.data().data() + 1, w4.data().size() - 1);
    auto scr = readScores(r4);
    CHECK(scr && scr->entries[0].team == TEAM_BLUE && scr->entries[0].captures == 2 && scr->entries[0].bot);

    std::vector<GameEvent> ev = {{EventType::FlagCaptured, 1, 0, 0, {1, 2, 3}, {}}};
    ByteWriter w5;
    writeEvents(w5, ev);
    ByteReader r5(w5.data().data() + 1, w5.data().size() - 1);
    auto er = readEvents(r5);
    CHECK(er && (*er)[0].type == EventType::FlagCaptured);
}

// Bots (medium skill, as most people play them) on every shipped map with flag bases play capture the flag and bring flags home.
TEST(bots_capture_flags_on_every_ctf_map) {
    int maps = 0, allCaps = 0, allTaken = 0;
    for (const std::string& f : fsListDir(fsDataPath("maps"), ".dam")) {
        std::string err;
        auto m = loadMap(f.substr(0, f.size() - 4), err);
        if (!m || !m->hasFlags()) continue;
        ++maps;
        GameWorld w(m, 11);
        MatchRules r = rules(GM_CTF);
        r.fragLimit = 0;
        r.captureLimit = 0;
        w.setRules(r);
        NavGraph nav;
        nav.build(*m, w.moveParams());
        CHECK(nav.nearestNode(m->flagBase[0], 220.0f) >= 0 && nav.nearestNode(m->flagBase[1], 220.0f) >= 0);
        std::vector<std::unique_ptr<Bot>> bots;
        for (int i = 0; i < 6; ++i) {
            int id = w.addPlayer(botName(i), true, 2);
            bots.push_back(std::make_unique<Bot>(id, 2, 300 + i));
        }
        w.restartMatch();
        int taken = 0, caps = 0;
        for (int t = 0; t < 60 * 300; ++t) {
            for (auto& b : bots) w.runPlayerCmd(b->playerId(), b->think(w, nav));
            w.tick();
            for (const GameEvent& e : w.takeEvents()) {
                taken += e.type == EventType::FlagTaken;
                caps += e.type == EventType::FlagCaptured;
            }
        }
        fprintf(stderr, "    %s: flags taken %d, captured %d in 5 min (red %d, blue %d)\n", m->file.c_str(), taken, caps,
                w.teamScore(0), w.teamScore(1));
        CHECK(taken >= 1);
        allTaken += taken;
        allCaps += caps;
    }
    fprintf(stderr, "    %d maps with flags, %d taken, %d captures\n", maps, allTaken, allCaps);
    CHECK(maps >= 3);
    CHECK(allTaken >= 3 * maps);
    CHECK(allCaps >= maps);
}

// Every walkable spot on every shipped map leads back to the rest of the map: no pits a bot can fall into
// and never leave (relayfarm's trench was one, its floor under the bridges had no nodes).
TEST(nav_has_no_traps_on_any_map) {
    for (const std::string& f : fsListDir(fsDataPath("maps"), ".dam")) {
        std::string err;
        auto m = loadMap(f.substr(0, f.size() - 4), err);
        if (!m || m->spawns.empty()) continue;
        GameWorld w(m, 1);
        NavGraph nav;
        nav.build(*m, w.moveParams());
        const auto& N = nav.nodes();
        const int start = nav.nearestNode(m->spawns[0].pos, 200.0f);
        CHECK(start >= 0);
        if (start < 0) continue;
        std::vector<std::vector<int>> rev(N.size());
        for (int i = 0; i < (int)N.size(); ++i)
            for (const NavLink& l : N[i].links) rev[l.to].push_back(i);
        std::vector<char> back(N.size(), 0);
        std::vector<int> todo{start};
        back[start] = 1;
        while (!todo.empty()) {
            int u = todo.back();
            todo.pop_back();
            for (int v : rev[u]) if (!back[v]) { back[v] = 1; todo.push_back(v); }
        }
        int traps = 0;
        for (int i = 0; i < (int)N.size(); ++i)
            if (!back[i] && !N[i].hazard && traps++ < 3)
                fprintf(stderr, "    %s: no way back from %.0f %.0f %.0f\n", m->file.c_str(), N[i].pos.x, N[i].pos.y, N[i].pos.z);
        CHECK(traps == 0);
    }
}

// Bots keep moving: none stands for long next to an item it can't step onto, or in a corner it walks into.
TEST(bots_do_not_get_stuck) {
    for (const char* name : {"longwave", "twinstudios", "relayfarm", "sublevel9"}) {
        for (GameMode mode : {GM_DM, GM_CTF}) {
            std::string err;
            auto m = loadMap(name, err);
            CHECK(m != nullptr);
            if (!m) continue;
            GameWorld w(m, 7);
            MatchRules r = rules(mode);
            r.fragLimit = 0;
            r.captureLimit = 0;
            r.timeLimitSec = 0;
            w.setRules(r);
            NavGraph nav;
            nav.build(*m, w.moveParams());
            std::vector<std::unique_ptr<Bot>> bots;
            for (int i = 0; i < 4; ++i) {
                int id = w.addPlayer(botName(i), true, 2);
                bots.push_back(std::make_unique<Bot>(id, 2, 100 + i));
            }
            w.restartMatch();
            std::vector<Vec3> last(bots.size());
            std::vector<int> still(bots.size(), 0);
            int longest = 0;
            for (int t = 0; t < 60 * 180; ++t) {
                for (auto& b : bots) w.runPlayerCmd(b->playerId(), b->think(w, nav));
                w.tick();
                w.takeEvents();
                if (t % 60) continue;
                for (size_t i = 0; i < bots.size(); ++i) {
                    const Player& p = w.players()[bots[i]->playerId()];
                    const bool moved = length(p.pm.origin - last[i]) >= 40.0f;
                    last[i] = p.pm.origin;
                    still[i] = (!p.alive || moved) ? 0 : still[i] + 1;
                    longest = std::max(longest, still[i]);
                }
            }
            fprintf(stderr, "    %s %s: longest stand %d s\n", name, mode == GM_DM ? "dm" : "ctf", longest);
            CHECK(longest < 25);  // a flag carrier waits at home for its own flag a while, never for minutes
        }
    }
}

// The bright maps stay bright: at chest height over the walkable area, hardly any dark spots.
TEST(bright_maps_have_no_dark_corners) {
    for (const char* name : {"longwave", "twinstudios", "relayfarm"}) {
        std::string err;
        auto m = loadMap(name, err);
        CHECK(m != nullptr);
        if (!m) continue;
        GameWorld w(m, 1);
        NavGraph nav;
        nav.build(*m, w.moveParams());
        std::vector<float> v;
        for (const auto& n : nav.nodes()) v.push_back(mapBrightness(*m, n.pos + Vec3{0, 40, 0}));
        std::sort(v.begin(), v.end());
        const float p10 = v[v.size() / 10];
        const size_t dark = (size_t)(std::lower_bound(v.begin(), v.end(), 0.4f) - v.begin());
        fprintf(stderr, "    %s: p10 %.2f, median %.2f, %zu of %zu spots dark\n", name, p10, v[v.size() / 2], dark, v.size());
        CHECK(p10 >= 0.6f);
        CHECK(dark * 50 < v.size());  // under 2 %
        CHECK(v[v.size() / 2] < 1.6f);  // and not washed out
    }
}
