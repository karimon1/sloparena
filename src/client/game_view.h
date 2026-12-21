// SLOPARENA - in-game presentation of a ClientSession: builds the render scene, turns network
// and predicted events into particles / sounds / HUD messages, drives ambience and camera feel.
#pragma once

#include <array>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "audio/audio.h"
#include "client/client_session.h"
#include "core/config.h"
#include "gameplay/recoil.h"
#include "renderer/renderer.h"
#include "ui/hud.h"

namespace da {

class GameView {
public:
    void init(Renderer* r, Audio* a, Config* cfg);
    void reset();  // new connection
    // Called when a (new) map is active: starts positional ambience.
    void onMapLoaded(const MapData& map);
    void stopAmbience();

    // Per-frame: consume events from the session, update effects. yaw/pitch = local view angles.
    void update(float dt, float time, ClientSession& s, float yaw, float pitch, int wishWeapon, bool ads = false);
    void buildScene(SceneView& out, ClientSession& s, float yaw, float pitch, float time, float aspect);
    void fillHud(HudData& h, ClientSession& s, bool singlePlayer);
    PostFrameFx frameFx(const ClientSession& s) const;
    void addChat(const std::string& line);
    float aimPitchOffset() const { return recoil_.pitch; }
    float aimYawOffset() const { return recoil_.yaw; }
    float ads() const { return ads_; }    // 0 hip .. 1 aimed
    float zoom() const { return zoom_; }  // current magnification (look sensitivity is divided by it)
    void debugMuzzleFlash() { muzzleFlash_ = 1.0f; muzzlePhase_ = 137.0f; }

    std::deque<KillFeedEntry> killFeed;
    std::deque<std::pair<std::string, float>> chatLog;
    CenterMessage center;

private:
    struct TempLight {
        DynamicLight l;
        float life, maxLife;
    };
    struct PlayerFx {
        float hitFlash = 0;
        float deadSince = -1;
        RigAnim anim;
        float reload = 0;
        float stepAccum = 0;
        bool wasAlive = true;
        bool wasOnGround = true;
    };
    void handleEvent(const GameEvent& e, ClientSession& s, float time);
    void handleLocal(const LocalEvent& e, ClientSession& s);
    void predictOwnShot(const LocalEvent& e, ClientSession& s);
    void shotFx(int weapon, const Vec3& muzzle, const Vec3& end, const Vec3& dir, uint8_t what, bool head, ClientSession& s);
    void rocketBlast(const Vec3& at);
    bool claimOwnBlast(const Vec3& at);
    void clearOwnRockets();
    void reloadSounds(float before, float now, const Vec3* at);
    void centerMsg(const std::string& t, const std::string& sub, float dur, Vec4 color);
    Vec3 muzzlePos(int weapon) const;  // own gun, matching the first-person model
    Vec3 eyePos_;
    float eyeHeight_ = 48.0f;
    float localYaw_ = 0, localPitch_ = 0;

    Renderer* r_ = nullptr;
    Audio* a_ = nullptr;
    Config* cfg_ = nullptr;
    std::array<PlayerFx, kMaxPlayers> pfx_{};
    std::vector<TempLight> lights_;
    std::map<uint16_t, int> rocketLoops_;
    struct GrenadeFx {
        float age = 0, spin = 0;
    };
    std::map<uint16_t, GrenadeFx> grenadeFx_;
    // Own shots are drawn when fired; the server's report of them only adds what the guess missed.
    float now_ = 0;
    struct OwnShot {
        float time;
        uint8_t what;
    };
    std::deque<OwnShot> ownShots_;
    struct OwnHit {
        float time;
        bool head;
    };
    std::deque<OwnHit> predictedHits_;  // hit markers already shown, waiting for the server
    struct OwnRocket {
        PredictedRocket r;
        int loop = -1;
        bool done = false;
    };
    std::vector<OwnRocket> ownRockets_;
    struct OwnBlast {
        Vec3 pos;
        float time;
    };
    std::deque<OwnBlast> ownBlasts_;
    uint32_t shotCount_ = 0;
    struct Scorch {
        Vec3 pos;
        float age = 0;
    };
    std::deque<Scorch> scorches_;
    std::vector<int> ambienceLoops_;
    int staticLoop_ = -1;

    // local feel
    float bobPhase_ = 0, bobAmount_ = 0;
    float landDip_ = 0, kick_ = 0, weaponLower_ = 0, muzzleFlash_ = 0;
    float muzzlePhase_ = 0;
    Recoil recoil_;
    float ads_ = 0, zoom_ = 1;
    float sinceShot_ = 99;   // drives the bolt animation
    float nameAge_ = 99;     // time since the held weapon changed
    float damageFx_ = 0, flashFx_ = 0, glitchFx_ = 0, shake_ = 0, deathFx_ = 0;
    float hitMarker_ = 0;
    bool hitMarkerHead_ = false, hitMarkerKill_ = false;
    float hurtEdge_[4] = {};
    struct HurtFrom {
        float yaw, strength;  // world direction of the attacker
    };
    std::deque<HurtFrom> hurtFrom_;
    float reloadBefore_ = 0;
    // test room read-out: what the current target has taken
    int testVictim_ = -1, testDealt_ = 0, testHits_ = 0;
    float testFirst_ = 0, testLast_ = -99;
    std::string testLine_;
    std::vector<HudData::Marker> markers_;  // projected in buildScene, shown by the HUD
    float stepAccum_ = 0;
    float rollSmooth_ = 0;
    int lastHealth_ = 100;
    int lastWeaponShown_ = 0;
    std::string pickupText_;
    float pickupAge_ = 99;
    bool wasAlive_ = true;
};

}  // namespace da
