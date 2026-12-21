// SLOPARENA - client network session (no rendering/SDL dependencies, usable headless).
//
//  * Client-side prediction: every 60 Hz tick the local input becomes a UserCmd that is both sent
//    to the server and immediately simulated with the shared pmove code.
//  * Server reconciliation: each snapshot carries the authoritative local state plus the last
//    executed command sequence; unacknowledged commands are replayed on top, and any residual
//    error is blended out visually.
//  * Entity interpolation: remote players and projectiles are rendered `interpMs` in the past,
//    interpolated between buffered snapshots.
//  * Connection loss: silence or an ENet disconnect triggers automatic reconnection using the
//    server-issued token so the score survives.
#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include <enet/enet.h>

#include "gameplay/map.h"
#include "networking/net_common.h"
#include "networking/protocol.h"

namespace da {

enum class ConnState { Disconnected, Connecting, Connected, SignalLost, Rejected };

struct InputSample {
    float yaw = 0, pitch = 0;
    float forward = 0, right = 0;  // -1..1
    uint8_t buttons = 0;
    uint8_t weapon = 0;
};

struct RemotePlayerView {
    uint8_t id = 0;
    uint8_t flags = 0;
    uint8_t weapon = 0;
    Vec3 origin, velocity;
    float yaw = 0, pitch = 0;
    float throwMs = 0;
    float reload = 0;
};

struct ProjectileView {
    uint16_t id;
    uint8_t owner;
    Vec3 pos, vel;
    bool grenade;
};

// Locally predicted events for immediate feedback (sounds/fx) on the own player.
struct LocalEvent {
    enum Type { Jump, Land, Pad, Step, Fire, ThrowStart, Throw } type;
    float value = 0;
    int weapon = 0;
    float yaw = 0, pitch = 0;  // Fire: the aim of the command
    Vec3 eye{};                // Fire: where the server will fire it from
};

// Where a shot from this client lands as far as it can tell: the map, and the other players where they
// are drawn, which is where the server's lag compensation tests them.
struct ShotPrediction {
    uint8_t what = 0;  // ShotHit
    Vec3 end{};
    int victim = -1;
    bool head = false;
};
ShotPrediction predictShot(const CollisionWorld& world, const Vec3& eye, const Vec3& dir, float range,
                           const std::vector<RemotePlayerView>& others);

// A rocket from this client, flown ahead of the server's copy so it leaves the launcher at once.
struct PredictedRocket {
    Vec3 pos{}, vel{};
    float lifeMs = 8000;
};
PredictedRocket launchRocket(const CollisionWorld& world, const Vec3& eye, float yaw, float pitch);
// Moves it dt seconds; true and the point of impact when it goes off.
bool stepRocket(const CollisionWorld& world, PredictedRocket& r, float dt, const std::vector<RemotePlayerView>& others, Vec3& at);

struct ChatLine {
    int from;  // 255 = server
    std::string text;
};

class ClientSession {
public:
    ClientSession();
    ~ClientSession();

    bool connect(const std::string& host, uint16_t port, const std::string& name, std::string& error);
    void disconnect();
    void update(double dt, const InputSample& input);

    // ---- state
    ConnState state() const { return state_; }
    const std::string& statusMessage() const { return status_; }
    bool inGame() const { return state_ == ConnState::Connected && haveSnapshot_; }
    int clientId() const { return clientId_; }
    const WelcomeMsg& welcome() const { return welcome_; }
    std::shared_ptr<MapData> map() const { return map_; }
    int reconnectAttempt() const { return reconnectAttempt_; }
    int maxReconnectAttempts() const { return maxReconnect_; }

    // ---- local player (predicted)
    PlayerMove localMoveInterpolated() const;  // smoothed between ticks + error correction
    const PlayerMove& localMove() const { return pred_; }
    const SnapshotMsg& lastSnapshot() const { return last_; }
    float localThrowMs() const;  // own grenade throw (predicted), 0 = none
    int localMag() const;        // rounds in the held magazine (predicted)
    float localReload() const;   // own reload 0..1 (predicted), 0 = none
    int heldWeapon() const { return lastWeapon_; }
    bool localAlive() const { return last_.selfAlive != 0; }
    bool spawnedSinceLastQuery();  // true once after each respawn (for view snap)
    float spawnYaw() const { return last_.selfYaw; }
    float predictionErrorUnits() const { return lastPredError_; }
    int pendingCmds() const;

    // ---- world
    std::vector<RemotePlayerView> remotePlayers() const;  // interpolated, excludes self
    std::vector<ProjectileView> projectiles() const;      // interpolated
    uint64_t itemMask() const { return last_.itemMask; }
    const ScoresMsg& scores() const { return scores_; }
    std::string playerName(int id) const;
    int mode() const { return welcome_.mode; }
    bool teamMode() const { return welcome_.mode != GM_DM; }
    int teamOf(int id) const;  // TeamId, -1 unknown
    int localTeam() const { return teamOf(clientId_); }
    uint32_t renderServerTimeMs() const;
    MatchState matchState() const { return last_.matchState; }
    int timeLeftMs() const;

    std::vector<GameEvent> takeEvents();
    std::vector<LocalEvent> takeLocalEvents();
    std::vector<ChatLine> takeChat();

    // ---- net stats
    int pingMs() const;
    float bytesInPerSec() const { return meter_.inBps; }
    float bytesOutPerSec() const { return meter_.outBps; }
    float packetLoss() const;
    int snapshotsPerSec() const { return snapRate_; }

    // ---- requests
    void sendChat(const std::string& text);
    void sendCommand(ClientCommand c);
    // Drops the transport without notifying the server (tests / debug: simulates a cable pull).
    void simulateConnectionLoss();

    float interpMs = 100.0f;
    float timeoutSec = 3.0f;
    bool frozen = false;  // single-player pause: keep servicing the link but stop predicting

private:
    void service();
    void onPacket(const uint8_t* data, size_t len);
    void onSnapshot(const SnapshotMsg& s);
    void runTick(const InputSample& in);
    void sendInput();
    bool beginConnect(std::string& error);
    void enterSignalLost(const std::string& why);
    void resetGameState();

    ENetHost* host_ = nullptr;
    ENetPeer* peer_ = nullptr;
    std::string hostName_;
    uint16_t port_ = 0;
    std::string name_;
    ConnState state_ = ConnState::Disconnected;
    std::string status_;
    double sinceRecv_ = 0;
    double connectTimer_ = 0;
    bool transportUp_ = false;
    bool helloSent_ = false;

    uint64_t token_ = 0;
    int clientId_ = -1;
    WelcomeMsg welcome_;
    std::shared_ptr<MapData> map_;
    MoveParams moveParams_;

    int reconnectAttempt_ = 0;
    int maxReconnect_ = 15;
    double reconnectTimer_ = 0;

    // prediction
    double tickAccum_ = 0;
    uint32_t cmdSeq_ = 0;
    std::deque<UserCmd> cmdHistory_;
    PlayerMove pred_, predPrev_;
    Vec3 errorOffset_;
    float lastPredError_ = 0;
    bool haveSnapshot_ = false;
    uint8_t lastSpawnCount_ = 0;
    bool spawnFlag_ = false;
    float weaponReadyMs_ = 0;
    float throwMs_ = 0, throwPrevMs_ = 0;
    uint8_t lastWeapon_ = 0;
    float reloadMs_ = 0, reloadPrevMs_ = 0;
    uint32_t reloadSeq_ = 0;             // command that last started or ended the predicted reload
    std::deque<uint32_t> shotSeqs_;      // predicted shots the server has not confirmed yet

    // snapshots
    SnapshotMsg last_;
    std::deque<std::pair<double, SnapshotMsg>> snaps_;  // (unused local time, snapshot)
    double serverTimeEst_ = 0;
    bool timeSynced_ = false;
    int snapCount_ = 0, snapRate_ = 0;
    double snapRateTimer_ = 0;

    ScoresMsg scores_;
    std::vector<GameEvent> events_;
    std::vector<LocalEvent> localEvents_;
    std::vector<ChatLine> chat_;
    BandwidthMeter meter_;
    bool netInited_ = false;
};

}  // namespace da
