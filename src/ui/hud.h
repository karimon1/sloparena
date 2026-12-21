// SLOPARENA - in-game heads-up display, styled as a hostile broadcast overlay.
#pragma once

#include <deque>
#include <string>
#include <vector>

#include "networking/protocol.h"
#include "ui/ui_draw.h"

namespace da {

struct KillFeedEntry {
    std::string killer, victim;
    int weapon;
    float age;
    bool involvesMe;
    bool headshot = false;
};

struct CenterMessage {
    std::string text;
    std::string sub;
    float age = 0, duration = 0;
    Vec4 color{1, 1, 1, 1};
};

struct HudData {
    // vitals
    int health = 100, armor = 0;
    int weapon = 0;
    unsigned weaponMask = 1;
    int grenades = 0;
    int mag = 0, reserve = 0;  // held weapon: loaded rounds, rounds left to load
    float reload = 0;          // 0..1, 0 = not reloading
    std::string reloadKey;
    float weaponNameAge = 99;  // seconds since it was drawn
    bool alive = true;
    float respawnIn = 0;
    // match
    MatchState matchState = MatchState::Warmup;
    int timeLeftMs = 0;
    bool timeLimited = true;
    int fragLimit = 0;
    int myId = -1;
    const ScoresMsg* scores = nullptr;
    std::string mapName, serverName;
    bool showScores = false;
    // net / perf
    int ping = 0;
    float inBps = 0, outBps = 0, loss = 0;
    int snapsPerSec = 0;
    float fps = 0, frameMs = 0;
    float predError = 0;
    bool netGraph = true;
    bool singlePlayer = false;
    // effects
    float hitMarker = 0;
    bool hitMarkerHead = false;
    bool hitMarkerKill = false;
    float hurtEdge[4] = {};    // red at the top, right, bottom and left edge, 0..1
    std::vector<std::pair<float, float>> hurtFrom;  // direction relative to the view (degrees, + = right), strength
    bool testRoom = false;
    std::string testLine;
    float speed = 0;
    int crosshair = 1;
    float redDot = 0, scope = 0;  // optic raised, 0..1
    int scopeKind = 1;            // 1 SIGNOFF, 2 BLACKOUT
    float ironSight = 0;          // iron sights raised: the post is the aiming point
    Vec4 crosshairColor{0.6f, 1.0f, 0.6f, 0.9f};
    std::deque<KillFeedEntry>* killFeed = nullptr;
    std::deque<std::pair<std::string, float>>* chat = nullptr;
    CenterMessage* center = nullptr;
    std::string chatInput;
    bool chatting = false;
    std::string pickupText;
    float pickupAge = 99;
    std::string shaderError;
    // team modes
    int mode = 0;               // GameMode
    int myTeam = -1;
    int teamScore[2] = {0, 0};
    int captureLimit = 0;
    int flagState[2] = {0, 0};  // FlagState
    bool carryingFlag = false;
    struct Marker {
        float x, y;             // screen, 0..1 from the top left
        int team;
        bool flag;              // a flag, else a teammate
        float dist;
        std::string label;
    };
    std::vector<Marker> markers;
};

void drawHud(UIDraw& ui, const HudData& d, float time);
void drawScoreboard(UIDraw& ui, const HudData& d, float time, bool intermission);
std::string formatClock(int ms);

}  // namespace da
