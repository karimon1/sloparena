# Networking

SLOPARENA uses a dedicated, server-authoritative client/server model over UDP via ENet. Single
player uses the same model: the client starts an in-process `Server` bound to `127.0.0.1` and
connects to it like any other.

```
 client (sloparena)                                    server (sloparena_server / embedded)
 ┌──────────────────────────┐   C_Input (unreliable, 60 Hz,   ┌──────────────────────────────┐
 │ input → UserCmd (60 Hz)  │   last 4 cmds redundantly)      │ validate + queue cmds        │
 │ predict own pmove        │ ──────────────────────────────▶ │ run 1–3 queued cmds / tick   │
 │ replay unacked cmds      │                                 │ GameWorld::tick (60 Hz)      │
 │ interpolate others       │ ◀────────────────────────────── │ lag-compensated hitscan      │
 │ (100 ms behind)          │   S_Snapshot (unreliable, 30 Hz)│ snapshots (30 Hz)            │
 └──────────────────────────┘   S_Events/S_Scores (reliable)  └──────────────────────────────┘
```

The client and server modules are separate. `src/server` and `src/client/client_session.*`
share only `src/networking` (protocol), `src/physics` (movement) and `src/gameplay` (rules and
map). The dedicated server has no SDL, OpenGL or audio dependency.

## Transport

* ENet peer with 2 channels: **0 = reliable/ordered** for handshake, events, scores, chat and
  commands; **1 = unreliable** for input and snapshots.
* Default port is **27960/UDP**, configured by `sv_port`. Server-browser queries use the same
  port (see "Discovery").
* Simulation tick is 60 Hz. Snapshot rate is set by `sv_snaprate` (default 30 Hz).

## Messages

Every packet starts with a `MsgType` byte. All fields are little-endian and written through
`ByteWriter`/`ByteReader` (`src/networking/net_buffer.h`).

| Type | Dir | Channel | Contents |
|---|---|---|---|
| `C_Hello` (1) | C→S | reliable | magic `DAIR`, protocol version, name, reconnect token |
| `C_Input` (2) | C→S | unreliable | 1–8 `UserCmd`s (seq, yaw, pitch, move, buttons incl. `BTN_AIM` and `BTN_RELOAD`, weapon, view time) |
| `C_Chat` (3) | C→S | reliable | text (sanitized to printable ASCII, max 120) |
| `C_Command` (4) | C→S | reliable | restart / suicide / pause / unpause (permission-checked) |
| `S_Welcome` (64) | S→C | reliable | client id, reconnect token, server name, map, limits, game mode, capture limit, rules, server time |
| `S_Reject` (65) | S→C | reliable | reason (full, version mismatch, ...) |
| `S_Snapshot` (66) | S→C | unreliable | tick, server time, ack seq, match state, full own state, all players (quantized, with team and flag-carrier bits), projectiles, item mask, team scores, both flags (state, carrier, position) |
| `S_Events` (67) | S→C | reliable | shots, explosions, kills, pickups, hits, respawns, pads, countdown... (see "Events") |
| `S_Scores` (68) | S→C | reliable | roster (frags, deaths, ping, bot flag, team, captures) |
| `S_Chat` (69) | S→C | reliable | sender id + text |

Positions are sent as full 32-bit floats, so remote and predicted positions match the server
exactly. Velocities are quantized to 1/8 unit/s, yaw to 16 bits and pitch to 0.01°.

## Client-side prediction and reconciliation

1. Every 60 Hz tick, the client turns local input into a `UserCmd` with an increasing sequence
   number and stores it in a history ring of 256.
2. The command is simulated immediately with the shared `pmove()` code against the same
   collision world the server uses. Jump pads are part of the collision world, so launches are
   predicted too.
3. Each input packet carries the last 4 commands, so a single lost packet loses no input.
4. Each snapshot holds the server's authoritative state for the receiving player, plus
   `ackCmdSeq`, the last command it executed. The client resets to that state, drops
   acknowledged commands and **replays** the rest.
5. Any remaining difference between the old and new predicted position becomes an *error
   offset*. It decays exponentially (about 100 ms), so corrections are smooth instead of snapping.
   The HUD shows this as `PRED.ERR`. It reads 0.00 in the automated tests and on LAN.
6. Feedback for your own actions (jump, land, pad and fire sounds, recoil) comes from predicted
   events. Your shots are drawn when fired: the tracer, the impact or blood, and your rockets, traced
   against the map and the other players where you see them, which is where lag compensation tests
   them. With a steady aim (spread under 0.004 rad, e.g. a scoped SIGNOFF) the hit marker and sound
   come at once too. The server still decides every hit: damage, kills and ammo come from it only.
   When its report of an own shot arrives, the client adds only what its guess missed (blood, or an
   explosion somewhere else), and its own rockets in snapshots are not drawn twice.

## Entity interpolation

Other players and projectiles are drawn `cl_interp` ms (default 100) behind an estimate of
server time. The client interpolates between the two snapshots that bracket that time. Server
time is estimated from snapshot timestamps. Each snapshot corrects the estimate by 10 % of the
error, so a jitter spike doesn't cause a jump. Errors over 300 ms are corrected immediately. When
the buffer runs dry, entities are extrapolated along their velocity for at most 100 ms, then
held.

## Lag compensation

Each player's position is recorded every tick for 1 s. When a hitscan shot is processed, the
server rewinds the other players to the time the shooter saw. That time comes from the
command's `viewTimeMs`, which already includes the client's interpolation delay. Rewind is
capped at **300 ms**, so players on very slow connections can't shoot far into the past.
Projectiles are not rewound: they spawn at the current server time.

## Hit zones, damage and accuracy

All of this runs in `GameWorld` on the server; clients only display the result.

* **Zones.** `src/gameplay/hitbox.*` gives each player a body volume (30 units wide, up to the neck)
  and a head volume (13 units wide, 13.5 high). Both are lower when crouched. The ray is tested
  against the rewound position and stance. Passing beside the head is a miss.
* **Damage.** Body hits deal `WeaponDef::damage`, head hits multiply it by `headMul`. Armor then
  absorbs 35%, rounded down, while it lasts. Splash damage has no zones.
* **Crouching.** Crouched on the ground, the hitscan spread is 65% (`kCrouchSpread`) and a burst
  widens it more slowly. Recoil itself is client-side: it moves the view, and so the aim in the commands.
* **Aiming.** `BTN_AIM` raises the optic of a weapon that has one. The server times the raise
  itself (180 ms) and narrows the spread from `spread` to `adsSpread`. A modified client cannot skip
  it. Shots start at the eye and follow the yaw/pitch of the command; while aiming, the client
  removes view bob, roll and shake so the screen center is that same line.
* **View time.** `viewTimeMs` ahead of the server clock is treated as "now".

## Grenades

* **Throw.** `stepThrow()` in `game_types.h` is the one timeline used by the server and by the
  client's prediction: raise (260 ms), wait there while `BTN_ATTACK` is held with the grenade selected, release at 340 ms,
  done at 700 ms. The snapshot carries each player's position on it (`throwMs`, one byte in 3 ms
  steps), so every client poses the arm from the server's state, also after joining mid-throw.
* **Flight.** The server moves, bounces and detonates the grenade. Snapshots mark it with a kind
  byte. Because it curves, clients draw it between two snapshots and never extrapolate it.
* **Damage.** Splash only: 130 at the center, 0 at 220 units, with a line-of-sight check.

## Magazines

The snapshot carries the receiver's total rounds and loaded rounds per weapon and the time into its
reload. The server decides when a reload starts (`BTN_RELOAD`, or an empty magazine) and ends; changing
weapons cancels it. The client predicts the same steps, subtracts its unconfirmed shots from the
magazine so it never shows a shot the server will not fire, and follows the server's clock once the
command that started the reload is acknowledged. Every player entry has the reload progress (one byte),
which drives the animation others see.

## Test room

Commands 5-7 (`AddTarget`, `AddFighter`, `ClearBots`) are ignored unless the server runs in sandbox
mode, which only the single-player test room turns on.

## Events

Each event is `type, a, b, c, flags, p0`, and `Shot` and `Pain` also carry `p1`. `flags` bit 0 is
`EVF_HEADSHOT`; any other bit makes the message malformed.

| Event | a | b | c | flags |
|---|---|---|---|---|
| `Shot` | shooter | 0 miss, 1 player, 2 world | weapon | headshot |
| `Hit` | attacker | victim | damage before armor | headshot |
| `Kill` | killer (255 = world) | victim | weapon, 5 = grenade | headshot |
| `Pain` | victim | attacker (255 = world) | damage before armor | - |
| `GrenadeThrow` | thrower | - | - | - |
| `GrenadeBounce` | owner | - | impact speed | - |
| `Explosion` | owner | 0 mortar, 1 grenade | - | - |
| `MatchEnd` | best player | 0 free for all, 1 red won, 2 blue won, 3 draw | - | - |
| `FlagTaken` / `FlagDropped` | player | flag team | - | - |
| `FlagReturned` | player (255 = by itself) | flag team | - | - |
| `FlagCaptured` | player | team of the flag brought home | - | - |

`Pain.p1` is a point toward the source of the damage; the client reddens that edge of the screen.

Events are broadcast reliably, so every client gets the same zone, damage and kill.

## Protocol history

| Version | Game | Change |
|---|---|---|
| 8 | 1.7.0 | game modes: mode and capture limit in `S_Welcome`, team and flag-carrier player bits, team scores and flags in snapshots, team and captures in the roster, four flag events |
| 7 | 1.5.0 | magazines and reload progress, `BTN_RELOAD` in place of `BTN_GRENADE`, grenade is weapon slot 5, `Pain` carries attacker, damage and direction, test room commands |
| 6 | 1.4.0 | grenades: `BTN_GRENADE`, grenade count, `throwMs` per player, projectile kind, two new events |
| 5 | 1.3.0 | event `flags` byte (headshots), one `Shot` event for all hitscan weapons, `BTN_AIM`, weapon slot 2 is now a sniper rifle |
| 4 | 1.2.0 | ammo for five weapons in snapshots |

## Validation and abuse protection

* **Bounded reads.** Every read is bounds-checked. A short or overlong message, a NaN or
  infinite float, an out-of-range enum or an oversized string fails the read.
* **Strikes.** Each malformed packet is a strike. After `maxBadPackets` (20) the client is
  dropped.
* **Size cap.** Client packets over 2048 bytes are rejected before parsing.
* **Flood limits.** The server accepts at most 150 commands/s per client, which protects
  against speed hacks and floods. At most 1–3 queued commands run per tick, and a client can't
  run more simulation time than real time.
* **Server-side clamps.** Pitch is clamped, movement values are limited to the `int8` range,
  the weapon must be owned, and the refire timer is server-side.
* **Hello rules.** Messages before `C_Hello`, or a duplicate hello, are strikes. A protocol
  version mismatch is rejected with a reason.
  The current version is **8** (game 1.7.0). It is incompatible with version 7 (1.5.x, 1.6.x) and older in
  both directions; see "Protocol history".
* **Text sanitizing.** Names and chat are stripped to printable ASCII and length-limited.
  Duplicate names get a suffix.

The integration test `net_malformed_packets_get_client_dropped` sends random garbage and checks
the drop. The protocol tests fuzz every reader with truncated and mutated buffers.

## Connection loss and reconnection

* **Detecting loss.** If no packet arrives for `timeoutSec` (3 s online, 10 s for the local
  loop) or ENet reports a disconnect, the client enters **SIGNAL LOST**. Prediction stops, the
  screen fills with static, and reconnect attempts start after 1 s and then every 1–2 s, up to
  15 times.
* **Reconnect token.** The `Welcome` carried a random 64-bit token. A reconnecting `Hello`
  presents it. If the token is known and younger than `sv_reconnect_grace` (default 120 s), the
  player's frags and deaths are restored. A stale connection that still holds the token is
  retired first.
* **Server shutdown.** A server shutdown sends a disconnect. If retries are exhausted, the
  client returns to the menu with the reason.

## Bandwidth

The HUD reports RX/TX per second and packet loss. The server console `status` command shows the
server's total in/out rate and each player's ping. Measured with 4 players, 2 bots and 30 Hz snapshots:
- about 5–7 KB/s server→client per client
- about 5 KB/s client→server (60 Hz input with redundancy)

Lowering `sv_snaprate` reduces downstream bandwidth proportionally.

## Discovery (server browser)

* **Query packet.** Browsers send a 12-byte raw UDP query (`DAQ1` + nonce) to the game port.
* **Reply.** The server answers through ENet's intercept hook with `DAR1` + nonce + protocol,
  port, name, map, players, max, bots and match state. Packets that are neither ENet nor queries
  are ignored.
* **Where queries go.** LAN discovery broadcasts to `255.255.255.255` on ports 27960–27963 and
  also queries `127.0.0.1`. Favorites (`cl_favorites`, comma-separated `host:port`) are queried
  directly, which is how internet servers appear.
* **Ping.** Ping is the measured query round trip.

## Internet play checklist

1. The host runs `./run_server.sh` (or uses HOST A SERVER in the client).
2. Forward UDP `sv_port` on the router to the host machine.
3. If the host firewall filters UDP, open the port there too (e.g. `sudo ufw allow 27960/udp`;
   on firewalld, `sudo firewall-cmd --add-port=27960/udp`).
4. Players use **JOIN BY ADDRESS** with `public-ip:port`, and can add it to favorites.

## Automated multiplayer tests

* `tests/test_network.cpp` runs, in one process over real UDP sockets:
  - two-client sync with combat, checked against the server's ground truth
  - a sniper headshot: both clients must receive the same shot, hit and kill events
  - a grenade throw: the other client sees the arm raised, the swing, the flight and one explosion
  - rejection of the previous protocol version
  - reconnect with score restore
  - server shutdown detection
  - malformed-client drop
  - browser query
* `tests/multiplayer_test.sh` runs a real `sloparena_server` process plus 3 `sloparena_headless`
  processes:
  - each client moves in its own pattern
  - one client pulls its cable mid-match and must reconnect
  - every client reports what it saw of the others, and the script checks position agreement
    and score consistency
