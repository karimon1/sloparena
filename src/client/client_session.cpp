#include "client/client_session.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "core/log.h"
#include "gameplay/game_world.h"
#include "gameplay/hitbox.h"

namespace da {

namespace {
constexpr int kSendRedundancy = 4;
constexpr size_t kMaxSnapshots = 48;
constexpr size_t kMaxCmdHistory = 256;
constexpr float kTickMs = 1000.0f / kTickRate;

float lerpAngle(float a, float b, float t) { return a + angleNormalize180(b - a) * t; }
}  // namespace

ClientSession::ClientSession() {}
ClientSession::~ClientSession() { disconnect(); }

bool ClientSession::connect(const std::string& host, uint16_t port, const std::string& name, std::string& error) {
    disconnect();
    if (!netInit()) {
        error = "network init failed";
        return false;
    }
    netInited_ = true;
    hostName_ = host;
    port_ = port;
    name_ = sanitizeName(name);
    token_ = 0;
    reconnectAttempt_ = 0;
    map_.reset();
    return beginConnect(error);
}

bool ClientSession::beginConnect(std::string& error) {
    if (!host_) {
        host_ = enet_host_create(nullptr, 1, kNumChannels, 0, 0);
        if (!host_) {
            error = "could not create client socket";
            return false;
        }
    }
    ENetAddress addr;
    if (enet_address_set_host(&addr, hostName_.c_str()) != 0) {
        error = "cannot resolve host '" + hostName_ + "'";
        state_ = ConnState::Disconnected;
        status_ = "NO CARRIER: " + error;
        return false;
    }
    addr.port = port_;
    peer_ = enet_host_connect(host_, &addr, kNumChannels, 0);
    if (!peer_) {
        error = "no free peer";
        return false;
    }
    state_ = ConnState::Connecting;
    status_ = "DIALING " + hostName_ + ":" + std::to_string(port_);
    connectTimer_ = 0;
    transportUp_ = false;
    helloSent_ = false;
    sinceRecv_ = 0;
    LOGI("connecting to %s:%u%s", hostName_.c_str(), port_, token_ ? " (reconnect)" : "");
    return true;
}

void ClientSession::disconnect() {
    if (host_) {
        if (peer_) {
            enet_peer_disconnect_now(peer_, 0);
            enet_host_flush(host_);
        }
        enet_host_destroy(host_);
    }
    host_ = nullptr;
    peer_ = nullptr;
    if (state_ != ConnState::Rejected) state_ = ConnState::Disconnected;
    resetGameState();
    if (netInited_) {
        netShutdown();
        netInited_ = false;
    }
}

void ClientSession::resetGameState() {
    haveSnapshot_ = false;
    timeSynced_ = false;
    snaps_.clear();
    cmdHistory_.clear();
    errorOffset_ = Vec3{};
    tickAccum_ = 0;
    reloadMs_ = reloadPrevMs_ = 0;
    reloadSeq_ = 0;
    shotSeqs_.clear();
    last_ = SnapshotMsg{};
}

void ClientSession::enterSignalLost(const std::string& why) {
    LOGW("signal lost: %s", why.c_str());
    if (peer_) enet_peer_reset(peer_);
    peer_ = nullptr;
    state_ = ConnState::SignalLost;
    status_ = why;
    reconnectTimer_ = 1.0;
    resetGameState();
}

void ClientSession::service() {
    ENetEvent ev;
    int guard = 0;
    while (host_ && enet_host_service(host_, &ev, 0) > 0 && guard++ < 1024) {
        switch (ev.type) {
            case ENET_EVENT_TYPE_CONNECT: {
                transportUp_ = true;
                enet_peer_timeout(ev.peer, 32, 3000, 6000);
                HelloMsg h;
                h.name = name_;
                h.reconnectToken = token_;
                ByteWriter w;
                writeHello(w, h);
                sendPacket(ev.peer, kChannelReliable, w, true);
                helloSent_ = true;
                status_ = "HANDSHAKE";
                break;
            }
            case ENET_EVENT_TYPE_RECEIVE:
                sinceRecv_ = 0;
                onPacket(ev.packet->data, ev.packet->dataLength);
                enet_packet_destroy(ev.packet);
                break;
            case ENET_EVENT_TYPE_DISCONNECT:
                peer_ = nullptr;
                if (state_ == ConnState::Rejected) break;
                if (state_ == ConnState::Connected) {
                    enterSignalLost("CARRIER DROPPED BY REMOTE");
                } else if (state_ == ConnState::Connecting) {
                    if (reconnectAttempt_ > 0) {
                        state_ = ConnState::SignalLost;
                        reconnectTimer_ = 2.0;
                    } else {
                        state_ = ConnState::Disconnected;
                        status_ = "NO CARRIER: server did not answer";
                    }
                }
                break;
            default: break;
        }
    }
}

void ClientSession::update(double dt, const InputSample& input) {
    if (!host_) return;
    service();
    meter_.update(host_, dt);

    switch (state_) {
        case ConnState::Connecting:
            connectTimer_ += dt;
            if (connectTimer_ > 5.0) {
                if (peer_) enet_peer_reset(peer_);
                peer_ = nullptr;
                if (reconnectAttempt_ > 0) {
                    state_ = ConnState::SignalLost;
                    reconnectTimer_ = 1.0;
                } else {
                    state_ = ConnState::Disconnected;
                    status_ = "NO CARRIER: connection timed out";
                }
            }
            break;
        case ConnState::Connected: {
            sinceRecv_ += dt;
            if (sinceRecv_ > timeoutSec) {
                enterSignalLost("NO SIGNAL FOR " + std::to_string((int)timeoutSec) + " SECONDS");
                break;
            }
            serverTimeEst_ += dt * 1000.0;
            if (haveSnapshot_) {
                tickAccum_ += frozen ? 0.0 : dt;  // frozen: local pause, no new commands
                int n = 0;
                while (tickAccum_ >= kTickDt && n < 6) {
                    tickAccum_ -= kTickDt;
                    runTick(input);
                    ++n;
                }
                if (tickAccum_ > kTickDt * 4) tickAccum_ = 0;
            }
            errorOffset_ *= (float)std::exp(-dt * 10.0);
            break;
        }
        case ConnState::SignalLost:
            reconnectTimer_ -= dt;
            if (reconnectTimer_ <= 0) {
                if (reconnectAttempt_ >= maxReconnect_) {
                    state_ = ConnState::Disconnected;
                    status_ = "SIGNAL PERMANENTLY LOST";
                    break;
                }
                ++reconnectAttempt_;
                std::string err;
                if (!beginConnect(err)) {
                    state_ = ConnState::SignalLost;
                    reconnectTimer_ = 2.0;
                }
                status_ = "RE-ESTABLISHING SIGNAL (" + std::to_string(reconnectAttempt_) + "/" +
                          std::to_string(maxReconnect_) + ")";
            }
            break;
        default: break;
    }

    snapRateTimer_ += dt;
    if (snapRateTimer_ >= 1.0) {
        snapRate_ = snapCount_;
        snapCount_ = 0;
        snapRateTimer_ = 0;
    }
    if (host_) enet_host_flush(host_);
}

void ClientSession::onPacket(const uint8_t* data, size_t len) {
    if (len == 0) return;
    ByteReader r(data, len);
    MsgType t = (MsgType)r.u8();
    switch (t) {
        case MsgType::S_Welcome: {
            auto w = readWelcome(r);
            if (!w) { LOGW("malformed welcome"); return; }
            if (!map_ || map_->file != w->mapFile) {
                std::string err;
                map_ = loadMap(w->mapFile, err);
                if (!map_) {
                    state_ = ConnState::Rejected;
                    status_ = "MISSING MAP '" + w->mapFile + "': " + err;
                    if (peer_) enet_peer_disconnect(peer_, 0);
                    return;
                }
            }
            welcome_ = *w;
            clientId_ = w->clientId;
            token_ = w->token;
            moveParams_ = MoveParams{};
            moveParams_.autoHop = w->autoHop;
            state_ = ConnState::Connected;
            status_.clear();
            reconnectAttempt_ = 0;
            resetGameState();
            serverTimeEst_ = w->serverTimeMs;
            LOGI("welcome: id %d on '%s' map %s%s", clientId_, w->serverName.c_str(), w->mapFile.c_str(),
                 w->restored ? " (score restored)" : "");
            break;
        }
        case MsgType::S_Reject: {
            auto reason = readReject(r);
            state_ = ConnState::Rejected;
            status_ = "REJECTED: " + (reason ? *reason : std::string("?"));
            LOGW("%s", status_.c_str());
            break;
        }
        case MsgType::S_Snapshot: {
            if (state_ != ConnState::Connected) return;
            auto s = readSnapshot(r);
            if (!s) { LOGW("malformed snapshot"); return; }
            onSnapshot(*s);
            break;
        }
        case MsgType::S_Events: {
            auto e = readEvents(r);
            if (!e) { LOGW("malformed events"); return; }
            events_.insert(events_.end(), e->begin(), e->end());
            if (events_.size() > 512) events_.erase(events_.begin(), events_.begin() + 256);
            break;
        }
        case MsgType::S_Scores: {
            auto s = readScores(r);
            if (s) scores_ = *s;
            break;
        }
        case MsgType::S_Chat: {
            auto c = readChat(r);
            if (c) chat_.push_back({c->first, c->second});
            break;
        }
        default: LOGW("unknown server message %d", (int)t); break;
    }
}

void ClientSession::onSnapshot(const SnapshotMsg& s) {
    if (haveSnapshot_ && s.tick <= last_.tick) return;  // stale / out of order
    ++snapCount_;
    if (!timeSynced_) {
        serverTimeEst_ = s.serverTimeMs;
        timeSynced_ = true;
    } else {
        double delta = (double)s.serverTimeMs - serverTimeEst_;
        if (std::fabs(delta) > 300.0) serverTimeEst_ = s.serverTimeMs;
        else serverTimeEst_ += delta * 0.1;
    }
    snaps_.push_back({0.0, s});
    while (snaps_.size() > kMaxSnapshots) snaps_.pop_front();
    bool first = !haveSnapshot_;
    last_ = s;
    haveSnapshot_ = true;

    bool respawned = first || s.selfSpawnCount != lastSpawnCount_;
    if (respawned) {
        lastSpawnCount_ = s.selfSpawnCount;
        spawnFlag_ = true;
        throwMs_ = throwPrevMs_ = reloadMs_ = reloadPrevMs_ = 0;
        lastWeapon_ = s.weapon;
        shotSeqs_.clear();
    }
    while (!shotSeqs_.empty() && shotSeqs_.front() <= s.ackCmdSeq) shotSeqs_.pop_front();
    if (s.ackCmdSeq >= reloadSeq_ && s.weapon == lastWeapon_) {  // the server has seen it: follow its clock
        float now = s.reloadMs > 0 ? (float)s.reloadMs + (float)(cmdSeq_ - s.ackCmdSeq) * kTickMs : 0.0f;
        if (now >= (float)weaponDef(s.weapon).reloadMs) now = 0;
        if ((now > 0) != (reloadMs_ > 0) || std::fabs(now - reloadMs_) > 100.0f) reloadMs_ = reloadPrevMs_ = now;
    }

    // ---- reconciliation
    Vec3 before = pred_.origin;
    while (!cmdHistory_.empty() && cmdHistory_.front().seq <= s.ackCmdSeq) cmdHistory_.pop_front();
    pred_ = s.selfPm;
    if (s.selfAlive && map_) {
        for (const UserCmd& c : cmdHistory_) pmove(pred_, c, map_->collision, moveParams_);
    }
    Vec3 delta = pred_.origin - before;
    lastPredError_ = length(delta);
    if (respawned || lastPredError_ > 64.0f) {
        errorOffset_ = Vec3{};
        predPrev_ = pred_;
    } else {
        errorOffset_ -= delta;
        predPrev_.origin += delta;
    }
}

int ClientSession::pendingCmds() const { return (int)cmdHistory_.size(); }

void ClientSession::runTick(const InputSample& in) {
    UserCmd c;
    c.seq = ++cmdSeq_;
    c.yaw = in.yaw;
    c.pitch = clampf(in.pitch, -89, 89);
    c.forward = (int8_t)std::lround(clampf(in.forward, -1, 1) * 127);
    c.right = (int8_t)std::lround(clampf(in.right, -1, 1) * 127);
    c.buttons = in.buttons;
    c.weapon = in.weapon < WP_COUNT ? in.weapon : 0;
    c.viewTimeMs = renderServerTimeMs();
    cmdHistory_.push_back(c);
    while (cmdHistory_.size() > kMaxCmdHistory) cmdHistory_.pop_front();

    predPrev_ = pred_;
    bool alive = last_.selfAlive != 0;
    if (alive && map_) {
        PmoveEvents ev = pmove(pred_, c, map_->collision, moveParams_);
        if (ev.jumped) localEvents_.push_back({LocalEvent::Jump});
        if (ev.landed) localEvents_.push_back({LocalEvent::Land, ev.landSpeed});
        if (ev.padLaunched) localEvents_.push_back({LocalEvent::Pad});
        if (ev.stepped) localEvents_.push_back({LocalEvent::Step});
    }
    // predicted weapon feedback (server remains authoritative for hits and ammo)
    uint8_t wpn = (last_.weaponMask & (1 << c.weapon)) ? c.weapon : last_.weapon;
    if (throwMs_ > kThrowRaiseMs) wpn = lastWeapon_;  // the arm is swinging
    if (wpn != lastWeapon_) {
        throwMs_ = reloadMs_ = 0;
        reloadSeq_ = c.seq;
        shotSeqs_.clear();
        weaponReadyMs_ = std::max(weaponReadyMs_, 200.0f);
        lastWeapon_ = wpn;
    }
    weaponReadyMs_ = std::max(-kTickMs, weaponReadyMs_ - kTickMs);
    throwPrevMs_ = throwMs_;
    if (!alive || last_.matchState == MatchState::Intermission) throwMs_ = 0;
    else if (wpn == WP_GRENADE && stepThrow(throwMs_, c.buttons & BTN_ATTACK, last_.ammo[WP_GRENADE] > 0 && weaponReadyMs_ <= 0, kTickMs)) localEvents_.push_back({LocalEvent::Throw});
    if (throwPrevMs_ <= 0 && throwMs_ > 0) localEvents_.push_back({LocalEvent::ThrowStart});
    const bool live = alive && last_.matchState != MatchState::Intermission;
    const int mag = localMag();
    reloadPrevMs_ = reloadMs_;
    if (!live) {
        reloadMs_ = 0;
    } else if (reloadMs_ > 0) {
        reloadMs_ += kTickMs;
        if (reloadMs_ >= (float)weaponDef(wpn).reloadMs) { reloadMs_ = 0; reloadSeq_ = c.seq; }
    } else if (last_.ackCmdSeq >= reloadSeq_ && canReload(wpn, mag, last_.ammo[wpn]) &&
               ((c.buttons & BTN_RELOAD) || (mag <= 0 && weaponReadyMs_ <= 0))) {
        reloadMs_ = kTickMs;
        reloadSeq_ = c.seq;
    }
    if (live && (c.buttons & BTN_ATTACK) && weaponReadyMs_ <= 0 && reloadMs_ <= 0 && mag > 0) {
        shotSeqs_.push_back(c.seq);
        LocalEvent e{LocalEvent::Fire};
        e.weapon = wpn;
        e.yaw = c.yaw;
        e.pitch = c.pitch;
        e.eye = pred_.origin + Vec3{0, playerEyeHeight(pred_), 0};
        localEvents_.push_back(e);
        weaponReadyMs_ += (float)weaponDef(wpn).refireMs;
    }
    sendInput();
}

void ClientSession::sendInput() {
    if (!peer_ || state_ != ConnState::Connected) return;
    std::vector<UserCmd> cmds;
    size_t n = std::min<size_t>(cmdHistory_.size(), kSendRedundancy);
    cmds.assign(cmdHistory_.end() - (long)n, cmdHistory_.end());
    if (cmds.empty()) return;
    ByteWriter w;
    writeInput(w, cmds);
    sendPacket(peer_, kChannelUnreliable, w, false);
}

PlayerMove ClientSession::localMoveInterpolated() const {
    PlayerMove m = pred_;
    float alpha = (float)std::clamp(tickAccum_ / kTickDt, 0.0, 1.0);
    m.origin = lerp(predPrev_.origin, pred_.origin, alpha) + errorOffset_;
    return m;
}

float ClientSession::localThrowMs() const {
    if (throwMs_ <= throwPrevMs_) return throwMs_;
    return lerpf(throwPrevMs_, throwMs_, (float)std::clamp(tickAccum_ / kTickDt, 0.0, 1.0));
}

int ClientSession::localMag() const { return std::max(0, (int)last_.mag[lastWeapon_] - (int)shotSeqs_.size()); }

float ClientSession::localReload() const {
    if (reloadMs_ <= 0) return 0;
    float ms = lerpf(std::min(reloadPrevMs_, reloadMs_), reloadMs_, (float)std::clamp(tickAccum_ / kTickDt, 0.0, 1.0));
    return ms / (float)std::max(1, weaponDef(lastWeapon_).reloadMs);
}

bool ClientSession::spawnedSinceLastQuery() {
    bool f = spawnFlag_;
    spawnFlag_ = false;
    return f;
}

uint32_t ClientSession::renderServerTimeMs() const {
    double t = serverTimeEst_ - interpMs;
    return t < 0 ? 0u : (uint32_t)t;
}

int ClientSession::timeLeftMs() const {
    double elapsed = serverTimeEst_ - (double)last_.serverTimeMs;
    return std::max(0, (int)(last_.timeLeftMs - std::max(0.0, elapsed)));
}

std::vector<RemotePlayerView> ClientSession::remotePlayers() const {
    std::vector<RemotePlayerView> out;
    if (snaps_.empty()) return out;
    double rt = serverTimeEst_ - interpMs;
    // locate bracketing snapshots
    const SnapshotMsg* a = nullptr;
    const SnapshotMsg* b = nullptr;
    for (size_t i = 0; i + 1 < snaps_.size(); ++i) {
        if (snaps_[i].second.serverTimeMs <= rt && rt <= snaps_[i + 1].second.serverTimeMs) {
            a = &snaps_[i].second;
            b = &snaps_[i + 1].second;
            break;
        }
    }
    auto emitFrom = [&](const SnapshotMsg& s, float extrapolateSec) {
        for (const NetPlayer& p : s.players) {
            if (p.id == clientId_) continue;
            RemotePlayerView v{p.id, p.flags, p.weapon, p.origin, p.velocity, p.yaw, p.pitch, p.throwMs, p.reload};
            if ((p.flags & NPF_ALIVE) && extrapolateSec > 0) v.origin += p.velocity * extrapolateSec;
            out.push_back(v);
        }
    };
    if (!a) {
        const SnapshotMsg& newest = snaps_.back().second;
        if (rt > newest.serverTimeMs) emitFrom(newest, (float)std::min(0.1, (rt - newest.serverTimeMs) / 1000.0));
        else emitFrom(snaps_.front().second, 0);
        return out;
    }
    float t = b->serverTimeMs == a->serverTimeMs ? 1.0f
                                                 : (float)((rt - a->serverTimeMs) / (double)(b->serverTimeMs - a->serverTimeMs));
    for (const NetPlayer& pb : b->players) {
        if (pb.id == clientId_) continue;
        RemotePlayerView v{pb.id, pb.flags, pb.weapon, pb.origin, pb.velocity, pb.yaw, pb.pitch, pb.throwMs, pb.reload};
        for (const NetPlayer& pa : a->players) {
            if (pa.id != pb.id) continue;
            if (pa.spawnCount == pb.spawnCount && ((pa.flags ^ pb.flags) & NPF_ALIVE) == 0) {
                v.origin = lerp(pa.origin, pb.origin, t);
                v.velocity = lerp(pa.velocity, pb.velocity, t);
                v.yaw = lerpAngle(pa.yaw, pb.yaw, t);
                v.pitch = lerpf(pa.pitch, pb.pitch, t);
                // the throw only runs forward; across its start or end there is nothing to blend
                if (pa.throwMs > 0 && pb.throwMs >= pa.throwMs) v.throwMs = lerpf(pa.throwMs, pb.throwMs, t);
                else v.throwMs = t < 0.5f ? pa.throwMs : pb.throwMs;
                if (pa.reload > 0 && pb.reload >= pa.reload) v.reload = lerpf(pa.reload, pb.reload, t);
                else v.reload = t < 0.5f ? pa.reload : pb.reload;
                v.flags = t < 0.5f ? pa.flags : pb.flags;
            }
            break;
        }
        out.push_back(v);
    }
    return out;
}

ShotPrediction predictShot(const CollisionWorld& world, const Vec3& eye, const Vec3& dir, float range,
                           const std::vector<RemotePlayerView>& others) {
    ShotPrediction out;
    const Vec3 delta = dir * range;
    float best = world.traceRay(eye, eye + delta, MASK_SHOT).fraction;
    for (const RemotePlayerView& o : others) {
        if (!(o.flags & NPF_ALIVE)) continue;
        float t = 1.0f;
        HitZone z = tracePlayerHit(eye, delta, o.origin, (o.flags & NPF_CROUCH) != 0, t);
        if (z != HitZone::None && t < best) {
            best = t;
            out.victim = o.id;
            out.head = z == HitZone::Head;
        }
    }
    out.end = eye + delta * best;
    out.what = out.victim >= 0 ? SHOT_PLAYER : (best < 1.0f ? SHOT_WORLD : SHOT_MISS);
    return out;
}

PredictedRocket launchRocket(const CollisionWorld& world, const Vec3& eye, float yaw, float pitch) {
    PredictedRocket r;
    r.pos = rocketLaunchPoint(world, eye, yaw, pitch);
    r.vel = anglesToForward(yaw, pitch) * kRocketSpeed;
    return r;
}

bool stepRocket(const CollisionWorld& world, PredictedRocket& r, float dt, const std::vector<RemotePlayerView>& others, Vec3& at) {
    r.lifeMs -= dt * 1000.0f;
    const Vec3 next = r.pos + r.vel * dt, delta = next - r.pos;
    TraceResult tr = world.traceRay(r.pos, next, MASK_SHOT);
    float best = tr.fraction;
    bool player = false;
    for (const RemotePlayerView& o : others) {  // the same padded boxes the server uses
        if (!(o.flags & NPF_ALIVE)) continue;
        const Vec3 maxs = (o.flags & NPF_CROUCH) ? kPlayerCrouchMaxs : kPlayerMaxs;
        float t = segmentBox(r.pos, delta, o.origin + kPlayerMins - Vec3{4, 4, 4}, o.origin + maxs + Vec3{4, 4, 4});
        if (t >= 0 && t < best) {
            best = t;
            player = true;
        }
    }
    if (best < 1.0f || r.lifeMs <= 0) {
        at = r.pos + delta * best;
        if (tr.hit() && !player) at = at + tr.normal * 2.0f;
        return true;
    }
    r.pos = next;
    return false;
}

std::vector<ProjectileView> ClientSession::projectiles() const {
    std::vector<ProjectileView> out;
    if (snaps_.empty()) return out;
    // Rockets move linearly, so extrapolating from the newest snapshot at render time is exact
    // until impact; this keeps rockets visually in sync with the interpolated world.
    const SnapshotMsg& s = snaps_.back().second;
    double rt = serverTimeEst_ - interpMs;
    float dt = (float)((rt - s.serverTimeMs) / 1000.0);
    // Grenades curve and bounce: they are drawn between the two snapshots around the render time.
    const SnapshotMsg *a = nullptr, *b = nullptr;
    for (size_t i = 0; i + 1 < snaps_.size() && !b; ++i)
        if (snaps_[i].second.serverTimeMs <= rt && rt <= snaps_[i + 1].second.serverTimeMs) {
            a = &snaps_[i].second;
            b = &snaps_[i + 1].second;
        }
    auto at = [](const SnapshotMsg& m, uint16_t id) -> const NetProjectile* {
        for (const NetProjectile& q : m.projectiles) if (q.id == id) return &q;
        return nullptr;
    };
    for (const NetProjectile& p : s.projectiles) {
        if (p.grenade) {
            if (!b) { out.push_back({p.id, p.owner, p.pos, p.vel, true}); continue; }
            const NetProjectile *pa = at(*a, p.id), *pb = at(*b, p.id);
            if (!pb) continue;  // not thrown yet at the render time
            float t = (float)((rt - a->serverTimeMs) / std::max(1.0, (double)(b->serverTimeMs - a->serverTimeMs)));
            out.push_back({p.id, p.owner, pa ? lerp(pa->pos, pb->pos, t) : pb->pos, pb->vel, true});
            continue;
        }
        float d = std::max(dt, -0.3f);
        out.push_back({p.id, p.owner, p.pos + p.vel * d, p.vel, false});
    }
    return out;
}

std::string ClientSession::playerName(int id) const {
    for (const ScoreEntry& e : scores_.entries)
        if (e.id == id) return e.name;
    return id == 255 ? "THE FACILITY" : "UNKNOWN";
}

int ClientSession::teamOf(int id) const {
    for (const NetPlayer& p : last_.players)
        if (p.id == id) return (p.flags & NPF_TEAM_BLUE) ? TEAM_BLUE : TEAM_RED;
    for (const ScoreEntry& e : scores_.entries)
        if (e.id == id) return e.team;
    return -1;
}

std::vector<GameEvent> ClientSession::takeEvents() {
    std::vector<GameEvent> e;
    e.swap(events_);
    return e;
}
std::vector<LocalEvent> ClientSession::takeLocalEvents() {
    std::vector<LocalEvent> e;
    e.swap(localEvents_);
    return e;
}
std::vector<ChatLine> ClientSession::takeChat() {
    std::vector<ChatLine> c;
    c.swap(chat_);
    return c;
}

void ClientSession::simulateConnectionLoss() {
    if (state_ != ConnState::Connected) return;
    enterSignalLost("SIMULATED CABLE PULL");
}

int ClientSession::pingMs() const { return peer_ ? (int)peer_->roundTripTime : 0; }
float ClientSession::packetLoss() const {
    return peer_ ? (float)peer_->packetLoss / (float)ENET_PEER_PACKET_LOSS_SCALE : 0.0f;
}

void ClientSession::sendChat(const std::string& text) {
    if (!peer_ || state_ != ConnState::Connected) return;
    ByteWriter w;
    writeChat(w, 0, sanitizeChat(text), false);
    sendPacket(peer_, kChannelReliable, w, true);
}

void ClientSession::sendCommand(ClientCommand c) {
    if (!peer_ || state_ != ConnState::Connected) return;
    ByteWriter w;
    writeCommand(w, c);
    sendPacket(peer_, kChannelReliable, w, true);
}

}  // namespace da
