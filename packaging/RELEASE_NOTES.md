**SLOPARENA**: a fast multiplayer arena shooter set inside a late-90s broadcast that went wrong.

### New in 1.7.0
- **Not compatible with 1.6.x or older.** The network protocol is now version 8; players and servers
  must all update.
- Game modes: TEAM DEATHMATCH and CAPTURE THE FLAG next to deathmatch (SINGLE PLAYER, HOST, or
  `sv_mode`). Red and blue teams balance themselves, there is no friendly fire, team mates have
  glowing armbands and a marker over their heads, and the HUD shows team scores and the flags.
  A flag only scores while your own flag is at home; the HUD says so when that blocks a capture.
- Two new bright arenas made for teams: TWIN STUDIOS and RELAY FARM. LONGWAVE has flags too.
- LONGWAVE is much better lit: its yard floodlights had been shining from inside their masts, and the
  switching hall under the catwalks, the lobby and the tunnels got more light.
- A cleaner picture: full resolution, smooth textures, no pixel dithering and no texture swimming
  when you turn. The SIGNAL EFFECTS settings are gone; your settings are switched to the new look once.
- Every weapon can aim down the sights with the right mouse button: iron sights on HARDLINE and
  CROSSTALK, a new 2.5x scope on BLACKOUT.
- HARDLINE kills with one headshot, and armor no longer protects the head.
- A real hand throws the grenade: fingers, thumb and nails, the grenade held in the palm.
- The menu background is black instead of a moving picture.
- Typing or pasting (Ctrl+V) into JOIN BY ADDRESS replaces the old address.

### New in 1.6.0
- Plays together with 1.5.x.
- Shots no longer lag behind on a slow connection: your tracer, sparks, blood and rockets appear the
  moment you fire. With a scoped SIGNOFF or an aimed DROPOUT the hit marker comes at once too. The
  server still decides every hit.
- Recoil: every weapon throws the view up and a little sideways, more the longer the burst, and settles
  back when you let go. Crouching cuts the recoil to about half and the spread to 65%.

### New in 1.5.1
- Fixed on Windows: "font missing" at startup when the folder or user name contains letters such as
  ö, ş, ı or ğ (for example "Yeni klasör").
- Clearer message when the zip was not fully extracted.
- Plays together with 1.5.0.

### New in 1.5.0
- **Not compatible with 1.4.0 or older.** The network protocol is now version 7; players and servers
  must all update.
- Magazines and reloading (R, or X on an Xbox controller), with animations in both views. An empty
  magazine reloads by itself.
- Weapons hit harder: the automatics need 4-5 body hits instead of 5-7, and armor absorbs 35% instead
  of half. Hits have a heavier sound, a clearer marker, blood and a flinch.
- Taking damage reddens the screen edge on the side it came from, with an arc toward the attacker.
- The grenade is now weapon 6: select it and throw with the mouse. G no longer throws.
- New TEST ROOM in the single player menu: every weapon, endless ammunition, bots on demand.
- Bots: the two easiest levels are far more forgiving, fire in bursts and do not gang up on one person.
  All levels settle their aim over time, avoid walls and ledges, reload, retreat when wounded, chase
  and react to being shot.
- Rounder characters and weapons, visible hands, smoothed edges (Settings > Video > EDGE SMOOTHING).
- The cameras are gone from LONGWAVE.

### New in 1.4.0
- **Not compatible with 1.3.0 or older.** The network protocol is now version 6; players and servers
  must all update.
- Hand grenades on G (X on an Xbox controller): tap to throw, or hold to keep the arm raised. You spawn
  with two and can carry four. Both maps have grenade pickups, and bots throw them too.
- Other players see the arm go up, the swing and the grenade leaving the hand.
- Grenade explosions have a flash, a fireball, flying earth and fragments, dust along the ground,
  drifting smoke and a scorch mark.

- The programs, the data folder and the settings folder are now all named `sloparena`. To keep your old
  settings, copy `client.cfg` from the previous settings folder to `~/.config/sloparena`
  (Windows: `%APPDATA%\sloparena`) before the first start.

### New in 1.3.0
- **Not compatible with 1.2.0 or older.** The network protocol is now version 5; players and servers
  must all update.
- Headshots: the server tests separate head and body volumes. Headshots deal double damage (2.5x for
  the sniper rifle) and get their own hit marker, sound and kill-feed tag.
- New weapon SIGNOFF, a bolt-action sniper rifle with a 4.5x scope. It replaces the beam-firing
  Broadcast Rifle, which is gone together with its pickups and ammo.
- New weapon names: DROPOUT (was Noise Carbine), BLACKOUT (Signal Mortar), HARDLINE (Static Rifle) and
  CROSSTALK (Shortwave Carbine).
- Rebuilt DROPOUT red dot: a large open sight with clear glass. The dot sits exactly on the line of
  fire, and aimed shots barely spread.
- More damage per hit: a full-health player falls to 5-7 body hits from the automatics. Armor
  absorbs half instead of two thirds.
- Fixed: shots at the top of a visible head passed through it; an empty weapon kept being re-selected
  while firing; a client clock running fast was rewound by 300 ms.
- Players are now suited characters with sunglasses, stubble, jointed legs and arms, and a subtle idle
  sway. Their tie and mic pack show the player color.
- The wheel cycles only carried weapons, exactly one per notch, and a wheel direction bound to
  another control no longer changes weapon as well.
- The weapon list is gone from the HUD. It shows the rounds left, and the weapon's name briefly
  after switching.
- New firing, impact, hit and headshot sounds, with stronger recoil, flashes and surface impacts.
- Fixed: "Mouse 2" meant the middle button, so right-click did not aim. Mouse 2 is now the right button
  and Mouse 3 the middle one. If you had captured either of them in Controls, capture it again.
- Saved settings from 1.1 that had both jump and aim on Mouse 2 are repaired: jump moves to Left Alt.
- The installer script adds a `sloparena` command and menu entry.

### New in 1.2.0
- Renamed the game identity to SLOPARENA, with a black menu backdrop and a compact Windows-era server-browser interface.
- Added Xbox-compatible SDL gamepad support with analog movement/look, triggers, menu navigation and weapon cycling. Right-click / LT aims the Noise Carbine through its open red-dot sight.
- The armament panel now lists only weapons currently carried.
- Refined the Noise Carbine optic: an open hood, blended clear lens, centered red aiming point and roughly 2× ADS zoom.
- Added two original AK-inspired automatic weapons: STATIC RIFLE and SHORTWAVE CARBINE, with
  procedural models, pickups, ammunition, bot preferences and appearances on both arenas.
- Added layered firearm synthesis, one-shot muzzle effects, casings, impact sparks, weapon kick and
  recovering aim climb. Automatic-fire spread grows during a burst and recovers after release.
- Replaced typed control names with key, mouse-button and wheel capture in Controls. Duplicate keys
  are cleared, Backspace/Delete clears a binding, and RESET TO DEFAULTS restores shipped controls.
- Removed the full-screen CRT emulation pass and its scanline, curvature, interlace and vignette
  settings. Remaining analog signal effects stay independently configurable.
- Network protocol version 4 carries ammo for all five weapons. Version 3 clients and servers cannot
  join version 4 games; every player must update.

### New in 1.1.0
- New map **LONGWAVE // TRANSMISSION LINE** (`longwave`): a long, wide level running from a tall
  lobby through the zigzag archive stacks and an open-sky antenna yard with a sludge canal to the
  pillared switching hall. A service tunnel loops back to the start. Pick it under *Arena* in the
  single-player or host menu.
- Fix: large floors no longer vanish when a pillar or crate stands at their centre.


### Windows
Download `SLOPARENA-windows-x64.zip`, extract it anywhere and run `sloparena.exe`. Read
`README-WINDOWS.txt` for hosting and joining. Step-by-step guide (Türkçe / English):
https://github.com/karimon1/sloparena/blob/main/docs/WINDOWS.md

### Linux
Build from source: `./run_game.sh` (see README.md and DEVELOPMENT_ENVIRONMENT.md).

Windows and Linux players can play together: the network protocol is identical.
