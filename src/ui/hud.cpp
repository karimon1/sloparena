#include "ui/hud.h"

#include <algorithm>
#include <cstdio>

#include "core/rng.h"

namespace da {

namespace {
const Vec4 kGreen{0.55f, 1.0f, 0.55f, 1.0f};
const Vec4 kAmber{1.0f, 0.8f, 0.3f, 1.0f};
const Vec4 kRed{1.0f, 0.25f, 0.2f, 1.0f};
const Vec4 kHead{1.0f, 0.92f, 0.35f, 1.0f};
const Vec4 kWhite{0.95f, 0.95f, 0.9f, 1.0f};
const Vec4 kDim{0.6f, 0.65f, 0.6f, 0.8f};
const Vec4 kPanel{0.02f, 0.03f, 0.02f, 0.62f};

Vec4 alpha(Vec4 c, float a) { c.w *= a; return c; }

void bar(UIDraw& ui, float x, float y, float w, float h, float frac, const Vec4& c) {
    ui.rect(x, y, w, h, {0, 0, 0, 0.5f});
    int segs = (int)(w / 7);
    int lit = (int)(std::clamp(frac, 0.0f, 1.0f) * segs + 0.5f);
    for (int i = 0; i < segs; ++i) ui.rect(x + i * 7 + 1, y + 1, 5, h - 2, i < lit ? c : Vec4{c.x * 0.2f, c.y * 0.2f, c.z * 0.2f, 0.6f});
}

float ramp(float a, float b, float x) { return std::clamp((x - a) / (b - a), 0.0f, 1.0f); }

// Red closing in from the edges, strongest on the side the damage came from.
void drawHurt(UIDraw& ui, const HudData& d, float W, float H, float s, float t) {
    float low = d.alive && d.health <= 30 ? (0.16f + 0.08f * std::sin(t * 5.0f)) * (1.0f - d.health / 60.0f) * 2.0f : 0.0f;
    const Vec4 clear{0.5f, 0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 4; ++i) {
        float k = std::clamp(std::max(d.hurtEdge[i], low), 0.0f, 1.0f);
        if (k <= 0.01f) continue;
        const bool side = i == 1 || i == 3, farSide = i == 1 || i == 2;
        const float span = side ? W : H;
        // a wide soft glow under a dense rim
        for (auto [depth, a] : {std::pair<float, float>{0.34f, 0.42f}, {0.13f, 0.55f}}) {
            float size = span * depth * (0.65f + 0.35f * k);
            Vec4 rim{0.62f, 0.02f, 0.02f, a * k};
            float at = farSide ? span - size : 0.0f;
            if (side) ui.gradient(at, 0, size, H, farSide ? clear : rim, farSide ? rim : clear, true);
            else ui.gradient(0, at, W, size, farSide ? clear : rim, farSide ? rim : clear, false);
        }
    }
    // an arc around the crosshair points at each attacker
    for (auto [angle, k] : d.hurtFrom) {
        const float r = 118 * s;
        for (int i = -9; i <= 9; ++i) {
            float a = (angle + i * 2.6f) * kDeg2Rad, fade = 1.0f - std::fabs((float)i) / 10.0f;
            float px = (2.5f + 5.0f * fade) * s;
            ui.rect(W / 2 + std::sin(a) * r - px / 2, H / 2 - std::cos(a) * r - px / 2, px, px, {0.95f, 0.08f, 0.05f, 0.75f * k * (0.35f + 0.65f * fade)});
        }
    }
}

// Collimated aiming point: exactly on the screen center, which is the line the server fires along.
void drawRedDot(UIDraw& ui, float cx, float cy, float s, float aim) {
    float a = ramp(0.5f, 0.95f, aim);
    if (a <= 0) return;
    float r = 2.5f * s;
    ui.rect(cx - r * 1.8f, cy - r * 0.8f, r * 3.6f, r * 1.6f, {1.0f, 0.1f, 0.05f, 0.28f * a});  // halo
    ui.rect(cx - r * 0.8f, cy - r * 1.8f, r * 1.6f, r * 3.6f, {1.0f, 0.1f, 0.05f, 0.28f * a});
    ui.rect(cx - r, cy - r, 2 * r, 2 * r, {1.0f, 0.1f, 0.06f, a});
    ui.rect(cx - r * 0.4f, cy - r * 0.4f, r * 0.8f, r * 0.8f, {1.0f, 0.65f, 0.5f, a});
}

// Telescopic sight: a round window cut out of black by horizontal strips, with a fine reticle.
void drawScope(UIDraw& ui, float W, float H, float s, float aim, int kind) {
    float a = ramp(0.6f, 0.9f, aim);
    if (a <= 0) return;
    const float cx = W / 2, cy = H / 2, R = H * 0.46f, step = std::max(2.0f, std::floor(2 * s));
    const Vec4 black{0, 0, 0, a}, edge{0, 0, 0, 0.45f * a};
    for (float y = 0; y < H; y += step) {
        float dy = y + step * 0.5f - cy;
        float in = R * R - dy * dy, out = (R + 7 * s) * (R + 7 * s) - dy * dy;
        float hx = in > 0 ? std::sqrt(in) : 0.0f, ox = out > 0 ? std::sqrt(out) : 0.0f;
        ui.rect(0, y, cx - ox, step, black);
        ui.rect(cx + ox, y, W - cx - ox, step, black);
        if (ox > hx) {
            ui.rect(cx - ox, y, ox - hx, step, edge);
            ui.rect(cx + hx, y, ox - hx, step, edge);
        }
    }
    if (kind == 2) {  // BLACKOUT: a lit chevron over a stadia line, ring marks for 1 and 2 blast radii at 300 units
        const Vec4 amber{1.0f, 0.62f, 0.15f, 0.85f * a}, dark{0, 0, 0, 0.9f * a};
        const float thin = std::max(1.0f, s);
        ui.rect(cx - R, cy - thin / 2, R * 0.75f, thin, dark);
        ui.rect(cx + R * 0.25f, cy - thin / 2, R * 0.75f, thin, dark);
        ui.rect(cx - thin / 2, cy + R * 0.25f, thin, R * 0.75f, dark);
        for (int i = 0; i < 14; ++i) {  // chevron
            float o = i * 2.2f * s;
            ui.rect(cx - o - thin, cy + o, 2 * thin, 2 * thin, amber);
            ui.rect(cx + o - thin, cy + o, 2 * thin, 2 * thin, amber);
        }
        for (float k : {0.12f, 0.24f}) {
            const float r = R * k;
            for (int i = 0; i < 48; ++i) {
                float t = i * 2.0f * kPi / 48;
                ui.rect(cx + std::cos(t) * r - thin / 2, cy + std::sin(t) * r - thin / 2, thin, thin, alpha(amber, 0.5f * a));
            }
        }
        return;
    }
    const Vec4 line{0.95f, 0.16f, 0.08f, 0.75f * a}, post{0, 0, 0, 0.95f * a};  // lit center, black posts
    const float gap = 9 * s, thin = std::max(1.0f, s), thick = 4 * s, mid = R * 0.42f;
    for (float d : {-1.0f, 1.0f}) {
        auto h = [&](float from, float to, float w, const Vec4& line) { ui.rect(cx + (d > 0 ? from : -to), cy - w / 2, to - from, w, line); };
        auto v = [&](float from, float to, float w, const Vec4& line) { ui.rect(cx - w / 2, cy + (d > 0 ? from : -to), w, to - from, line); };
        h(gap, mid, thin, line);
        h(mid, R, thick, post);
        v(gap, mid, thin, line);
        if (d > 0) v(mid, R, thick, post);
        for (int i = 1; i <= 3; ++i) {  // range marks
            float o = gap + (mid - gap) * i / 4.0f;
            ui.rect(cx + d * o - thin / 2, cy - 4 * s, thin, 8 * s, line);
            if (d > 0) ui.rect(cx - 4 * s, cy + o - thin / 2, 8 * s, thin, line);
        }
    }
    float r = 1.5f * s;
    ui.rect(cx - r, cy - r, 2 * r, 2 * r, {1.0f, 0.12f, 0.06f, a});
}
}  // namespace

std::string formatClock(int ms) {
    int s = std::max(0, ms) / 1000;
    char buf[32];
    snprintf(buf, sizeof(buf), "%02d:%02d", s / 60, s % 60);
    return buf;
}

void drawHud(UIDraw& ui, const HudData& d, float t) {
    float W = (float)ui.width(), H = (float)ui.height();
    float s = std::clamp(H / 720.0f, 0.75f, 2.0f);  // ui scale

    drawHurt(ui, d, W, H, s, t);
    if (d.alive) drawScope(ui, W, H, s, d.scope, d.scopeKind);  // under the rest of the HUD

    // ---- channel bug, top left
    ui.rect(14 * s, 14 * s, 150 * s, 30 * s, kPanel);
    ui.text(22 * s, 17 * s, "CH 09", 22 * s, kWhite, TXT_ITALIC);
    if (std::fmod(t, 1.0f) < 0.6f) ui.rect(100 * s, 23 * s, 10 * s, 10 * s, kRed);
    ui.text(114 * s, 20 * s, "LIVE", 16 * s, kRed);
    ui.text(16 * s, 48 * s, d.mapName, 13 * s, kDim);
    char tc[64];
    int frames = (int)(t * 30) % 30;
    snprintf(tc, sizeof(tc), "TC %s:%02d", formatClock((int)(t * 1000)).c_str(), frames);
    ui.text(16 * s, 64 * s, tc, 13 * s, kDim);

    // ---- match clock, top center
    std::string clock = d.timeLimited || d.matchState != MatchState::Live ? formatClock(d.timeLeftMs) : "--:--";
    const char* phase = d.matchState == MatchState::Warmup ? "PRE-SHOW" : (d.testRoom ? "TEST ROOM" : d.matchState == MatchState::Live ? "PROGRAM" : "SIGN-OFF");
    ui.rect(W / 2 - 80 * s, 10 * s, 160 * s, 46 * s, kPanel);
    ui.text(W / 2, 12 * s, clock, 30 * s, d.timeLimited && d.timeLeftMs < 30000 && d.matchState == MatchState::Live ? kRed : kWhite,
            TXT_CENTER | TXT_CHROMA);
    ui.text(W / 2, 42 * s, phase, 11 * s, kAmber, TXT_CENTER);
    if (d.mode != GM_DM) {
        // team scores either side of the clock, flag state under them
        const Vec4 tc[2] = {{0.95f, 0.25f, 0.18f, 1}, {0.3f, 0.6f, 1.0f, 1}};
        static const char* flagWord[3] = {"FLAG AT BASE", "FLAG TAKEN", "FLAG DROPPED"};
        for (int t = 0; t < 2; ++t) {
            const float px = t == 0 ? W / 2 - 80 * s - 96 * s : W / 2 + 80 * s + 6 * s;
            ui.rect(px, 10 * s, 90 * s, 46 * s, alpha(tc[t], t == d.myTeam ? 0.55f : 0.32f));
            if (t == d.myTeam) ui.rectOutline(px, 10 * s, 90 * s, 46 * s, 2, kWhite);
            ui.text(px + 45 * s, 12 * s, std::to_string(d.teamScore[t]), 30 * s, kWhite, TXT_CENTER | TXT_SHADOW);
            ui.text(px + 45 * s, 42 * s, teamName(t), 11 * s, kWhite, TXT_CENTER);
            if (d.mode == GM_CTF) {
                const int fs = std::clamp(d.flagState[t], 0, 2);
                const bool blink = fs != 0 && std::fmod(t * 0.5f + d.timeLeftMs / 1000.0f, 1.0f) < 0.5f;
                ui.text(px + 45 * s, 60 * s, flagWord[fs], 11 * s, fs == 0 ? kDim : (blink ? kWhite : tc[t]), TXT_CENTER | TXT_SHADOW);
            }
        }
        char buf[64];
        if (d.mode == GM_CTF) snprintf(buf, sizeof(buf), "CAPTURES TO WIN %d", d.captureLimit);
        else snprintf(buf, sizeof(buf), "TEAM FRAGS TO WIN %d", d.fragLimit);
        ui.text(W / 2, 60 * s, buf, 12 * s, kDim, TXT_CENTER);
        // markers over teammates and flags
        for (const HudData::Marker& m : d.markers) {
            const float x = m.x * W, y = m.y * H;
            const Vec4 c = tc[m.team & 1];
            if (m.flag) {
                const float r = 7 * s;
                for (int i = 0; i < (int)r; ++i) ui.rect(x - i, y - r + i, 2 * i + 1, 1, alpha(c, 0.9f));
                for (int i = 0; i < (int)r; ++i) ui.rect(x - (r - i), y + i, 2 * (r - i) + 1, 1, alpha(c, 0.9f));
                char db[48];
                snprintf(db, sizeof(db), "%s%s%dM", m.label.c_str(), m.label.empty() ? "" : " ", (int)(m.dist / 40.0f));
                ui.text(x, y + r + 2 * s, db, 11 * s, kWhite, TXT_CENTER | TXT_SHADOW);
            } else {
                ui.rect(x - 4 * s, y - 4 * s, 8 * s, 8 * s, alpha(c, 0.85f));
                if (m.dist < 1400.0f) ui.text(x, y - 18 * s, m.label, 11 * s, alpha(kWhite, 0.85f), TXT_CENTER | TXT_SHADOW);
            }
        }
        // capture the flag: what has to happen next. A flag can only be brought home while the own one is there.
        const int mine = d.myTeam & 1, theirs = 1 - mine;
        const bool ownAway = d.flagState[mine] != (int)FlagState::Home;
        const bool weHaveTheirs = d.flagState[theirs] == (int)FlagState::Carried;  // only our team can carry it
        std::string msg, sub;
        if (d.mode == GM_CTF && d.myTeam >= 0 && d.alive) {
            if (d.carryingFlag && !ownAway) msg = "YOU HAVE THE FLAG  //  TAKE IT TO YOUR OWN FLAG";
            else if (d.carryingFlag) {
                msg = "YOUR OWN FLAG IS GONE  //  YOU CANNOT SCORE UNTIL IT IS BACK";
                sub = d.flagState[mine] == (int)FlagState::Dropped ? "A TEAM MATE HAS TO TOUCH IT TO SEND IT HOME" : "YOUR TEAM HAS TO KILL THEIR FLAG CARRIER";
            } else if (weHaveTheirs && ownAway) {
                msg = "STANDOFF  //  YOUR TEAM HAS THEIR FLAG, THEY HAVE YOURS";
                sub = d.flagState[mine] == (int)FlagState::Dropped ? "TOUCH YOUR DROPPED FLAG SO YOUR CARRIER CAN SCORE"
                                                                   : "KILL THEIR CARRIER AND RETURN YOUR FLAG SO YOURS CAN SCORE";
            }
        }
        if (!msg.empty()) {
            const float mw = std::max(ui.textWidth(msg, 15 * s), ui.textWidth(sub, 12 * s));
            const float bh = sub.empty() ? 24 * s : 40 * s;
            const Vec4 bg = ownAway ? tc[mine] : tc[theirs];
            ui.rect(W / 2 - mw / 2 - 10 * s, H - 150 * s, mw + 20 * s, bh, alpha(bg, std::fmod(t, 0.8f) < 0.4f ? 0.7f : 0.45f));
            ui.text(W / 2, H - 146 * s, msg, 15 * s, kWhite, TXT_CENTER | TXT_SHADOW);
            if (!sub.empty()) ui.text(W / 2, H - 128 * s, sub, 12 * s, kWhite, TXT_CENTER | TXT_SHADOW);
        }
    } else if (d.scores && d.myId >= 0) {  // frag lead
        int mine = 0, best = -9999;
        for (const ScoreEntry& e : d.scores->entries) {
            if (e.id == d.myId) mine = e.frags;
            else best = std::max(best, (int)e.frags);
        }
        char buf[64];
        snprintf(buf, sizeof(buf), "FRAGS %d  LEAD %+d  LIMIT %d", mine, best == -9999 ? 0 : mine - best, d.fragLimit);
        ui.text(W / 2, 60 * s, buf, 12 * s, kDim, TXT_CENTER);
    }

    // ---- telemetry, top right (dense technical readout)
    if (d.netGraph) {
        float x = W - 14 * s;
        float y = 14 * s;
        char buf[128];
        auto line = [&](const char* txt, const Vec4& c) {
            ui.text(x, y, txt, 12 * s, c, TXT_RIGHT);
            y += 14 * s;
        };
        snprintf(buf, sizeof(buf), "FPS %4.0f  %5.2fMS", d.fps, d.frameMs);
        line(buf, kDim);
        if (!d.singlePlayer) {
            snprintf(buf, sizeof(buf), "LATENCY %4dMS", d.ping);
            line(buf, d.ping > 150 ? kRed : (d.ping > 80 ? kAmber : kGreen));
            snprintf(buf, sizeof(buf), "RX %5.1fKB/S TX %4.1fKB/S", d.inBps / 1024.0f, d.outBps / 1024.0f);
            line(buf, kDim);
            snprintf(buf, sizeof(buf), "LOSS %4.1f%%  SNAP %2d/S", d.loss * 100.0f, d.snapsPerSec);
            line(buf, d.loss > 0.05f ? kRed : kDim);
            snprintf(buf, sizeof(buf), "PRED.ERR %5.2fU", d.predError);
            line(buf, kDim);
        } else {
            line("LOCAL LOOP // NO CARRIER REQUIRED", kDim);
        }
        snprintf(buf, sizeof(buf), "VELOCITY %4.0f U/S", d.speed);
        line(buf, d.speed > 400 ? kAmber : kDim);
    }
    if (!d.shaderError.empty()) ui.text(14 * s, H - 200 * s, ("SHADER FAULT: " + d.shaderError).substr(0, 140), 12 * s, kRed);

    // ---- kill feed ("transmission log"), right
    if (d.killFeed) {
        float y = 110 * s;
        for (const KillFeedEntry& k : *d.killFeed) {
            float a = std::clamp(5.0f - k.age, 0.0f, 1.0f);
            std::string txt = k.killer.empty() ? (k.victim + "  ::  SIGNAL TERMINATED")
                                               : (k.killer + "  >>[" + weaponDef(k.weapon).name + (k.headshot ? " / HEAD" : "") + "]>>  " + k.victim);
            float tw = ui.textWidth(txt, 13 * s);
            ui.rect(W - tw - 24 * s, y - 2 * s, tw + 12 * s, 18 * s, alpha(k.involvesMe ? Vec4{0.3f, 0.05f, 0.05f, 0.7f} : kPanel, a));
            ui.text(W - 18 * s, y, txt, 13 * s, alpha(k.headshot ? kHead : (k.involvesMe ? kAmber : kWhite), a), TXT_RIGHT);
            y += 20 * s;
        }
    }

    // ---- chat, left above vitals
    if (d.chat) {
        float y = H - 170 * s;
        for (auto it = d.chat->rbegin(); it != d.chat->rend(); ++it) {
            float a = std::clamp(9.0f - it->second, 0.0f, 1.0f);
            if (a <= 0) continue;
            ui.text(16 * s, y, it->first, 13 * s, alpha(kWhite, a), TXT_SHADOW);
            y -= 16 * s;
        }
        if (d.chatting) {
            ui.rect(14 * s, H - 150 * s, 420 * s, 20 * s, kPanel);
            ui.text(18 * s, H - 148 * s, "SAY> " + d.chatInput + (std::fmod(t, 1.0f) < 0.5f ? "_" : ""), 14 * s, kGreen);
        }
    }

    if (!d.alive) {
        ui.rect(0, H * 0.42f, W, 70 * s, {0, 0, 0, 0.55f});
        ui.text(W / 2, H * 0.42f + 6 * s, "SIGNAL INTERRUPTED", 36 * s, kRed, TXT_CENTER | TXT_CHROMA | TXT_ITALIC);
        ui.text(W / 2, H * 0.42f + 46 * s,
                d.respawnIn > 0 ? "RE-TRANSMISSION AVAILABLE IN " + std::to_string((int)std::ceil(d.respawnIn)) : "PRESS FIRE TO RESUME TRANSMISSION",
                14 * s, kWhite, TXT_CENTER);
    } else {
        // ---- crosshair
        float cx = W / 2, cy = H / 2;
        Vec4 cc = d.crosshairColor;
        if (d.redDot > 0) drawRedDot(ui, cx, cy, s, d.redDot);
        cc.w *= 1.0f - ramp(0.0f, 0.4f, std::max(std::max(d.redDot, d.scope), d.ironSight));  // the optic replaces the crosshair
        if (cc.w > 0.01f) switch (d.crosshair) {
            case 0: break;
            case 1:
                ui.rect(cx - 9 * s, cy - 1, 6 * s, 2, cc);
                ui.rect(cx + 3 * s, cy - 1, 6 * s, 2, cc);
                ui.rect(cx - 1, cy - 9 * s, 2, 6 * s, cc);
                ui.rect(cx - 1, cy + 3 * s, 2, 6 * s, cc);
                break;
            case 2: ui.rect(cx - 2, cy - 2, 4, 4, cc); break;
            default:
                ui.rectOutline(cx - 6 * s, cy - 6 * s, 12 * s, 12 * s, 2, cc);
                break;
        }
        if (d.hitMarker > 0) {
            // four diagonal strokes that snap outward: white for a hit, gold for the head, red for a kill
            Vec4 hc = alpha(d.hitMarkerKill ? kRed : (d.hitMarkerHead ? kHead : kWhite), std::min(1.0f, d.hitMarker * 1.6f));
            float o = (d.hitMarkerKill ? 10 : 7) * s + (1 - d.hitMarker) * 7 * s, px = (d.hitMarkerKill ? 3.4f : 2.6f) * s;
            int len = d.hitMarkerKill ? 6 : (d.hitMarkerHead ? 5 : 4);
            for (int i = 0; i < len; ++i)
                for (float sx : {-1.0f, 1.0f})
                    for (float sy : {-1.0f, 1.0f}) ui.rect(cx + sx * (o + i * px) - px / 2, cy + sy * (o + i * px) - px / 2, px, px, hc);
        }

        // ---- vitals, bottom left
        float bx = 16 * s, by = H - 110 * s;
        ui.rect(bx - 4 * s, by - 6 * s, 270 * s, 100 * s, kPanel);
        ui.text(bx, by, "VITALS", 11 * s, kDim);
        Vec4 hc = d.health > 50 ? kGreen : (d.health > 25 ? kAmber : kRed);
        if (d.health <= 25 && std::fmod(t, 0.5f) < 0.25f) hc = kWhite;
        ui.text(bx, by + 10 * s, std::to_string(std::max(0, d.health)), 54 * s, hc, TXT_CHROMA | TXT_ITALIC, 1.15f);
        bar(ui, bx + 2 * s, by + 70 * s, 120 * s, 10 * s, d.health / 100.0f, hc);
        ui.text(bx + 140 * s, by, "PLATING", 11 * s, kDim);
        ui.text(bx + 140 * s, by + 22 * s, std::to_string(d.armor), 36 * s, d.armor > 0 ? kAmber : kDim, TXT_ITALIC);
        bar(ui, bx + 142 * s, by + 70 * s, 112 * s, 10 * s, d.armor / 100.0f, kAmber);

        // ---- held weapon, bottom right: loaded rounds / reserve
        float rx = W - 18 * s;
        const WeaponDef& def = weaponDef(d.weapon);
        if (def.magSize > 0) {
            std::string reserve = " / " + std::to_string(d.reserve);
            float rw = ui.textWidth(reserve, 18 * s);
            const bool few = d.mag * 4 <= def.magSize;
            ui.text(rx, H - 34 * s, reserve, 18 * s, d.reserve == 0 ? kRed : kDim, TXT_RIGHT | TXT_SHADOW);
            ui.text(rx - rw, H - 46 * s, std::to_string(d.mag), 32 * s, d.mag == 0 ? kRed : (few ? kAmber : kWhite), TXT_RIGHT | TXT_SHADOW);
            if (d.reload > 0) {
                float bw = 120 * s, y = H / 2 + 46 * s;
                ui.rect(W / 2 - bw / 2 - 1, y - 1, bw + 2, 6 * s + 2, {0, 0, 0, 0.55f});
                ui.rect(W / 2 - bw / 2, y, bw * d.reload, 6 * s, alpha(kAmber, 0.9f));
                ui.text(W / 2, y + 9 * s, "RELOADING", 11 * s, kAmber, TXT_CENTER | TXT_SHADOW);
            } else if (few && d.reserve > 0 && !d.reloadKey.empty()) {
                ui.text(W / 2, H / 2 + 46 * s, "[" + d.reloadKey + "] RELOAD", 12 * s, kAmber, TXT_CENTER | TXT_SHADOW);
            }
        } else {
            ui.text(rx, H - 46 * s, std::to_string(d.grenades), 32 * s, kWhite, TXT_RIGHT | TXT_SHADOW);
        }
        // everything carried, for a moment after changing weapons
        float na = std::clamp(2.5f - d.weaponNameAge, 0.0f, 1.0f);
        if (na > 0) {
            float y = H - 66 * s;
            for (int w = WP_COUNT - 1; w >= 0; --w) {
                if (!(d.weaponMask & (1u << w))) continue;
                std::string row = std::to_string(w + 1) + "  " + weaponDef(w).name + (w == WP_GRENADE ? " x" + std::to_string(d.grenades) : "");
                const bool held = w == d.weapon;
                if (held) ui.rect(rx - ui.textWidth(row, 14 * s) - 6 * s, y - 1 * s, ui.textWidth(row, 14 * s) + 12 * s, 18 * s, alpha(kPanel, na));
                ui.text(rx, y, row, 14 * s, alpha(held ? kAmber : kDim, na), TXT_RIGHT | TXT_SHADOW);
                y -= 19 * s;
            }
        }
        if (d.testRoom) {
            const std::string keys = "F5 TARGET WHERE YOU LOOK   F6 FIGHTING BOT   F7 CLEAR BOTS";
            const float kw = ui.textWidth(keys, 12 * s), ky = 74 * s;
            ui.rect(W / 2 - kw / 2 - 8 * s, ky - 4 * s, kw + 16 * s, 20 * s, kPanel);
            ui.text(W / 2, ky, keys, 12 * s, kWhite, TXT_CENTER | TXT_SHADOW);
            if (!d.testLine.empty()) ui.text(W / 2, H * 0.66f, d.testLine, 15 * s, kWhite, TXT_CENTER | TXT_SHADOW);
        }
    }

    if (d.pickupAge < 2.5f) {
        float a = std::clamp(2.5f - d.pickupAge, 0.0f, 1.0f);
        ui.text(W / 2, H * 0.72f, "RECEIVED: " + d.pickupText, 16 * s, alpha(kGreen, a), TXT_CENTER | TXT_SHADOW);
    }

    // ---- center messages (countdowns, kills, program announcements)
    if (d.center && d.center->age < d.center->duration) {
        float a = std::clamp((d.center->duration - d.center->age) * 2.0f, 0.0f, 1.0f);
        float jitter = d.center->age < 0.15f ? (hash01((uint32_t)(t * 100)) - 0.5f) * 20 * s : 0;
        ui.text(W / 2 + jitter, H * 0.26f, d.center->text, 44 * s, alpha(d.center->color, a), TXT_CENTER | TXT_CHROMA | TXT_ITALIC,
                1.2f);
        if (!d.center->sub.empty()) ui.text(W / 2, H * 0.26f + 52 * s, d.center->sub, 15 * s, alpha(kWhite, a), TXT_CENTER);
    }

    if (d.showScores || d.matchState == MatchState::Intermission)
        drawScoreboard(ui, d, t, d.matchState == MatchState::Intermission);
}

void drawScoreboard(UIDraw& ui, const HudData& d, float t, bool intermission) {
    if (!d.scores) return;
    float W = (float)ui.width(), H = (float)ui.height();
    float s = std::clamp(H / 720.0f, 0.75f, 2.0f);
    float w = 640 * s, x = W / 2 - w / 2, y = H * 0.18f;
    std::vector<ScoreEntry> rows = d.scores->entries;
    const bool teams = d.mode != GM_DM;
    // team modes: the leading team first, each team by captures and frags
    const int lead = d.teamScore[1] > d.teamScore[0] ? 1 : 0;
    std::sort(rows.begin(), rows.end(), [&](const ScoreEntry& a, const ScoreEntry& b) {
        if (teams && a.team != b.team) return (a.team == lead) > (b.team == lead);
        if (a.captures != b.captures) return a.captures > b.captures;
        return a.frags != b.frags ? a.frags > b.frags : a.deaths < b.deaths;
    });
    float h = (90 + rows.size() * 26 + (teams ? 2 * 30 : 0)) * s;
    ui.rect(x, y, w, h, {0.01f, 0.02f, 0.015f, 0.85f});
    ui.rectOutline(x, y, w, h, 2, {0.4f, 0.9f, 0.4f, 0.6f});
    ui.rect(x, y, w, 34 * s, {0.5f, 0.06f, 0.05f, 0.9f});
    ui.text(x + 12 * s, y + 5 * s, intermission ? "END OF PROGRAM // FINAL ROSTER" : "PARTICIPANT ROSTER", 22 * s, kWhite,
            TXT_ITALIC | TXT_CHROMA);
    ui.text(x + w - 12 * s, y + 10 * s, d.serverName, 12 * s, kWhite, TXT_RIGHT);
    float ry = y + 44 * s;
    ui.text(x + 16 * s, ry, "#   SUBJECT", 12 * s, kDim);
    if (d.mode == GM_CTF) ui.text(x + w * 0.44f, ry, "CAPS", 12 * s, kDim);
    ui.text(x + w * 0.55f, ry, "FRAGS", 12 * s, kDim);
    ui.text(x + w * 0.68f, ry, "DEATHS", 12 * s, kDim);
    ui.text(x + w * 0.82f, ry, "LATENCY", 12 * s, kDim);
    ry += 20 * s;
    int rank = 1, header = -1;
    for (const ScoreEntry& e : rows) {
        if (teams && e.team != header) {
            header = e.team;
            rank = 1;
            const Vec4 tcol = e.team == 1 ? Vec4{0.15f, 0.3f, 0.6f, 0.85f} : Vec4{0.55f, 0.1f, 0.08f, 0.85f};
            ui.rect(x + 4 * s, ry - 2 * s, w - 8 * s, 24 * s, tcol);
            ui.text(x + 16 * s, ry + 1 * s, std::string(teamName(e.team)) + " TEAM", 16 * s, kWhite, TXT_ITALIC);
            ui.text(x + w - 16 * s, ry + 1 * s, std::to_string(d.teamScore[e.team & 1]), 16 * s, kWhite, TXT_RIGHT);
            ry += 30 * s;
        }
        bool me = e.id == d.myId;
        if (me) ui.rect(x + 4 * s, ry - 2 * s, w - 8 * s, 22 * s, {0.2f, 0.4f, 0.15f, 0.5f});
        Vec4 c = me ? kGreen : kWhite;
        char buf[64];
        snprintf(buf, sizeof(buf), "%02d  %s%s", rank++, e.name.c_str(), e.bot ? "  [MACHINE]" : "");
        ui.text(x + 16 * s, ry, buf, 15 * s, c);
        if (d.mode == GM_CTF) ui.text(x + w * 0.44f, ry, std::to_string(e.captures), 15 * s, c);
        ui.text(x + w * 0.55f, ry, std::to_string(e.frags), 15 * s, c);
        ui.text(x + w * 0.68f, ry, std::to_string(e.deaths), 15 * s, c);
        ui.text(x + w * 0.82f, ry, e.bot ? "--" : std::to_string(e.ping) + "MS", 15 * s, c);
        ry += 26 * s;
    }
    if (intermission && !rows.empty()) {
        std::string win = "WINNER: " + rows[0].name;
        if (teams) win = d.teamScore[0] == d.teamScore[1] ? "DRAW" : std::string("WINNER: ") + teamName(lead) + " TEAM";
        ui.text(W / 2, y + h + 14 * s, win, 30 * s, kAmber, TXT_CENTER | TXT_CHROMA | TXT_ITALIC);
        ui.text(W / 2, y + h + 52 * s, "NEXT PROGRAM BEGINS SHORTLY. DO NOT ADJUST YOUR SET.", 13 * s, kDim, TXT_CENTER);
    }
    (void)t;
}

}  // namespace da
