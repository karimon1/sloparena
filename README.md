# SLOPARENA

![SLOPARENA: six suited characters in the LONGWAVE yard](docs/images/banner.jpg)

*A continuous broadcast from Sublevel 9.*

SLOPARENA is a fast multiplayer arena shooter for Windows and Linux. It's native C++20 with OpenGL 3.3
core, SDL3, OpenAL Soft and ENet, and has no engine or web runtime. It's set in a surreal
low-budget future that looks like a late-90s institutional broadcast: brutalist office
interiors, harsh fluorescent light, sickly green-yellow and cold blue, crushed shadows, analog
video artifacts, and hostile teletext typography. All art, sound, text, models and maps are
original and procedurally generated in this repository.

## Screenshots

![SLOPARENA title screen](docs/images/title-screen.jpg)

| | |
|---|---|
| ![SIGNOFF sniper scope](docs/images/signoff-scope.jpg) SIGNOFF, 4.5x scope | ![DROPOUT red-dot sight](docs/images/dropout-red-dot.jpg) DROPOUT, red dot |
| ![HARDLINE in the LONGWAVE yard](docs/images/longwave-yard.jpg) HARDLINE on LONGWAVE | ![BLACKOUT mortar on SUBLEVEL 9](docs/images/blackout-mortar.jpg) BLACKOUT on SUBLEVEL 9 |

All frames were rendered by the game, with characters posed for the camera. The name was added to
the banner and the four weapon shots afterwards.

## Quick start

Version 1.7.0 adds team deathmatch and capture the flag, two new bright arenas (TWIN STUDIOS and
RELAY FARM), aiming down the sights on every weapon, a sharper and steadier picture, and better lit
LONGWAVE. It uses network protocol 8: 1.6.x or older cannot play with it, so everyone has to update.

```sh
./run_game.sh        # builds on first run, then launches the client
./run_server.sh      # dedicated server using config/server.cfg (type 'help' for the console)
```

To install the `sloparena` command and a menu entry for your user (no root needed), run
`packaging/install_desktop_entry.sh`.

### Windows

**Step-by-step guide: [docs/WINDOWS.md](docs/WINDOWS.md) (Türkçe / English)**, with installing, updating,
playing with a friend and troubleshooting. In short: download `SLOPARENA-windows-x64.zip` from the
[latest release](https://github.com/karimon1/sloparena/releases/latest), extract it and run
`sloparena.exe`. Windows and Linux players can join each other's servers: the network protocol is
identical. The Windows build is produced by GitHub Actions (MSYS2 / MinGW-w64, see
`.github/workflows/build.yml`). Published releases can be older than this branch; check that both
sides run the same version. Every build of `main` also has a Windows artifact under Actions.

Requirements and installation steps for other distributions are in
[DEVELOPMENT_ENVIRONMENT.md](DEVELOPMENT_ENVIRONMENT.md).

## Playing

| Input | Action |
|---|---|
| Mouse | look |
| Xbox controller | left stick move, right stick look, A jump, B crouch, RT fire, LT aim, X reload, bumpers change weapon, Start menu |
| W A S D | move |
| Space | jump. Hold to bunny-hop: speed is kept on landing |
| Left Ctrl | crouch |
| Mouse1 / Mouse2 | fire / aim down the sight (every weapon) |
| R | reload (an empty magazine reloads by itself) |
| 1 2 3 4 5 6 | select a weapon; 6 is the grenade |
| Wheel up / down | previous / next carried weapon, wrapping around; missing weapons are skipped |
| Q | next carried weapon |
| Tab | roster (scoreboard) |
| T | chat (multiplayer) |
| Esc | menu. Single player pauses |
| F9 / F11 / F12 | reload shaders, fullscreen, screenshot (`~/.config/sloparena/screenshots/`) |

**Movement.** Movement is Quake-style. You can gain speed beyond the run speed by strafe-jumping
(turn the mouse smoothly while holding a strafe key in the air) and by bunny-hopping. Air control
lets you curve mid-flight. Stairs and ledges up to 18 units step automatically. Jump pads launch
you to the upper levels, and the mortar's splash knocks you back, so you can mortar-jump (at
half self-damage).

**Weapons.** Damage is for body hits. Player health is 100.

| Weapon | Role | Damage | Headshot | Rate | Magazine | Reload |
|---|---|---|---|---|---|---|
| **DROPOUT** | red-dot carbine, your starting weapon | 24 | x2.5 | 600 RPM | 25 | 1.6 s |
| **BLACKOUT** | splash mortar with knockback, 2.5x scope | 120 direct, 100 splash | - | 75 RPM | 4 | 2.2 s |
| **SIGNOFF** | scoped bolt-action sniper rifle | 95 | x2.5 | 50 RPM | 5 | 2.5 s |
| **HARDLINE** | heavy automatic rifle, iron sights; one headshot kills | 32 | x3.2 | 600 RPM | 30 | 2.0 s |
| **CROSSTALK** | compact automatic for close range | 20 | x2 | 800 RPM | 32 | 1.7 s |

The automatics drop a full-health player in 4-5 body hits.

**Recoil.** Every shot throws the view up and a little sideways, more the longer you hold the trigger;
pull the mouse down against it. The aim settles back when you let go. Crouching on the ground cuts the
recoil to about half and the spread to 65%; aiming down the sight cuts the recoil by a quarter. Changing weapons cancels a reload; rounds
left in the magazine are never lost.

Hold Mouse2 (or Xbox LT) to aim down the sight of any weapon: DROPOUT's red dot (about 2.2x),
SIGNOFF's 4.5x scope, BLACKOUT's 2.5x launcher scope with range rings, and the iron sights (rear
notch, front post) of HARDLINE (1.5x) and CROSSTALK (1.35x). Aimed shots are much tighter than hip
fire and go where the sight points once it is up (under 0.2 s). Look sensitivity scales with the
magnification.

**Grenades.** The grenade is a weapon: select it with 6, the wheel or Q, then click to throw, or hold
Mouse1 to keep the arm raised and let go to throw. Selecting another weapon first cancels it. You spawn with two and can carry four; grenade pickups give two. They bounce, roll and
explode 1.9 s after leaving the hand: up to 130 damage, fading to nothing at 220 units, and walls
block it. Everyone sees the thrower raise an arm and swing it.

**Headshots.** The server tests a separate head volume. Armor does not cover the head, so a SIGNOFF or
HARDLINE headshot kills a full-health player even with armor. Headshots have their own gold hit
marker, sound and kill-feed tag. Armor takes 35% of body damage until it runs out.

**Game modes.** Choose one in SINGLE PLAYER or HOST, or with `sv_mode` on a dedicated server:
- **DEATHMATCH**: everyone for themselves; the frag limit is per player.
- **TEAM DEATHMATCH**: RED against BLUE, teams balanced automatically (bots change sides when
  needed). No friendly fire. Team frags count toward the frag limit. Works on every arena.
- **CAPTURE THE FLAG**: touch the enemy flag to take it and bring it to your own flag, which has to
  be at home: while the enemy holds yours, nobody on your team can score (the HUD warns about this
  standoff), so kill their carrier first. A carrier who dies drops the flag; touching your own dropped flag sends it home, and it
  goes home by itself after 30 s. Needs an arena with flag bases (LONGWAVE, TWIN STUDIOS, RELAY
  FARM); elsewhere it is played as team deathmatch.

Team mates wear glowing armbands in their team color and have a marker and name over their heads.
The HUD shows both team scores and, in capture the flag, where each flag is; flags carry a marker
with their distance. Tab shows the roster by team.

Open **Settings → Controls** and click or select a binding to capture a key, mouse button or
wheel direction. A wheel direction bound there does only that and stops cycling weapons. The new assignment is saved as soon as it is captured; Escape cancels, and
Backspace/Delete clears it.

**Items.** VITAL FLUID (+25), MEGA DOSE (+100, up to 200), CORPORATE ARMOR (+50), PLATE (+5)
and ammo.

### Single player
In MENU → SINGLE PLAYER you choose:
- game mode (deathmatch, team deathmatch, capture the flag)
- 1–7 bots
- difficulty, from INTERN to THE NETWORK
- time limit, frag limit, capture limit and arena

The match runs on an in-process authoritative server over the loopback interface, so it uses the
same code paths as online play. Esc pauses and the pause menu can restart the match.

**Test room.** MENU → SINGLE PLAYER → TEST ROOM opens a range where you carry every weapon with endless
ammunition (magazines still have to be changed). F5 places a target where you look, F6 adds a bot that
fights back, F7 removes them all. The damage, hits and time to kill are shown on screen.

### Multiplayer
- **Server browser.** Finds LAN servers by UDP broadcast and queries your favorites directly
  (internet servers), showing ping, map and player counts.
- **Join by address.** Accepts `host`, `host:port` or `ip:port`. The default port is 27960/UDP.
  Typing (or pasting with Ctrl+V) replaces the old address; Backspace clears it.
- **Host a server.** Starts `sloparena_server` as a separate process with the settings you choose,
  then joins it. Other players connect to your IP and port. For internet play, forward the UDP
  port on your router.
- **Dedicated server.** Run `./run_server.sh` or `sloparena_server --sv_port=27960 ...`. Bots
  leave one at a time as humans arrive.
- **Connection loss.** When the link drops, the HUD shows SIGNAL LOST and the client
  reconnects automatically (up to 15 attempts). Your score is restored if you return within
  `sv_reconnect_grace` seconds.

## Building manually

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release        # -DSLOPARENA_BUILD_CLIENT=OFF for a server-only build
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure            # unit, integration, shader and multi-process tests
cmake --install build --prefix ~/.local               # optional install (bin/ incl. `sloparena`, share/sloparena, .desktop, icon)
```

Built executables:

| Binary | Purpose |
|---|---|
| `sloparena` | graphical client |
| `sloparena_server` | dedicated server (no GPU, audio or SDL needed) |
| `sloparena_headless` | scriptable bot-less network client, used by the multi-process test |
| `sloparena_assetgen` | regenerates `assets/models/*.obj` and `packaging/sloparena.png` |
| `sloparena_tests` | test suite |

## Configuration

- **Client.** Shipped defaults are in `config/client.cfg`. Your settings are saved to
  `~/.config/sloparena/client.cfg`. Any key can be overridden for a single run, e.g.
  `./run_game.sh --r_scale=0.75 --connect=10.0.0.5`. These overrides are not saved.
- **Server.** Settings are in `config/server.cfg` (all keys are documented there) and accept the
  same `--key=value` / `+key value` overrides.
- **Graphics.** The picture is rendered at full resolution with smooth, anisotropically filtered
  textures and no dithering, vertex wobble or screen effects. The old analog effects can still be
  switched on by hand with the `fx_*` keys in the config file.
- **Older GPUs.** Lower `r_scale` (internal resolution, e.g. 0.75), set `r_quality = 0` or
  `r_msaa = 2`, or set `fps_max = 60`.

Measured on an Intel HD Graphics 6000 (Broadwell iGPU, Mesa 26) at 1280×720 with vsync off, full
resolution and 7 bots: about 190 FPS on LONGWAVE and 240 on SUBLEVEL 9 on average. Bandwidth is about 5–7 KB/s
downstream and about 5 KB/s upstream per client. The HUD telemetry shows live FPS, latency,
bandwidth, packet loss, snapshot rate and prediction error.

## Project layout

| Path | Contents |
|---|---|
| `src/core` | math, logging, config (cvars), filesystem / data-root discovery, RNG |
| `src/physics` | brush collision (swept AABB traces, grid broadphase), player movement (`pmove`) |
| `src/gameplay` | map format and loader, authoritative game simulation, weapons, items, match flow |
| `src/networking` | wire protocol, bounds-checked serialization, ENet helpers, LAN discovery |
| `src/server` | dedicated / embedded server: connections, validation, lag compensation, snapshots |
| `src/client` | network session (prediction, reconciliation, interpolation), app, game view, browser |
| `src/bots` | navigation graph (validated by simulating movement), A*, bot brains |
| `src/renderer` | GL loader, shader manager with hot reload, textures, world/model/particle rendering, post chain |
| `src/ui` | font baking, 2D batch, Windows-era server browser style menu framework, HUD |
| `src/audio` | procedural sound synthesis, OpenAL spatial playback and ambience |
| `src/assets` | procedural meshes (props, characters), OBJ I/O |
| `src/utilities` | small standalone helpers (PNG encoder) |
| `include/sloparena` | public headers (version) |
| `shaders/` | modular GLSL: `common/` includes, `world/`, `fx/`, `ui/`, `post/` |
| `maps/` | arenas (`.dam` text format): `sublevel9`, `longwave`, `twinstudios`, `relayfarm` |
| `tools/maps/` | the generators of the generated arenas, and `tools/maplight.cpp`, a light report per map |
| `assets/` | generated models and the bundled font (DejaVu Sans Mono, see its LICENSE) |
| `config/` | example client/server configuration |
| `tests/` | test suite, shader validation, multi-process multiplayer test |
| `docs/` | [WINDOWS.md](docs/WINDOWS.md), [NETWORKING.md](docs/NETWORKING.md), [SHADER_GUIDE.md](docs/SHADER_GUIDE.md), [MAP_FORMAT.md](docs/MAP_FORMAT.md) |
| `third_party/` | ENet 1.3.18 (MIT), stb_truetype (public domain), Khronos GL headers (MIT), vendored |

## Credits and licenses

All game code, shaders, maps, models, textures, sounds and text are original to this project.
Vendored third-party code:
- ENet: MIT license, `third_party/enet/LICENSE`.
- stb_truetype: public domain / MIT.
- DejaVu Sans Mono Bold: Bitstream Vera / DejaVu license, `assets/fonts/DejaVu-LICENSE.txt`.

The visual direction is inspired by the general aesthetic of late-90s surreal broadcast media.
No footage, logos, characters or assets from any existing work are used.
