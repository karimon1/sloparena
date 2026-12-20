SLOPARENA - Windows build
========================

PLAY
  Double-click sloparena.exe. Keep all files of this folder together.
  Windows may show a SmartScreen warning because the game is not signed:
  click "More info" -> "Run anyway".

PLAY WITH A FRIEND (Linux or Windows - they can play together)
  Everyone needs the same version: 1.5.0 cannot join 1.4.0 or older games.
  Joining:  MULTIPLAYER -> JOIN BY ADDRESS -> type the host IP, e.g. 203.0.113.7:27960
  Hosting:  MULTIPLAYER -> HOST A SERVER -> START BROADCAST
            Allow sloparena_server.exe through Windows Firewall when asked.
            For internet play forward UDP port 27960 on your router to this PC.
  Same home network: MULTIPLAYER -> SERVER BROWSER finds the game automatically.

DEDICATED SERVER
  run_server.bat (edit config\server.cfg first if you like). Type "help" in its window.

CONTROLS
  Mouse look, WASD move, Space jump (hold to bunny-hop), Left Ctrl crouch,
  Mouse1 fire, Mouse2 aim / scope, R reload, 1-6, Q or wheel weapons, Tab scores, T chat, Esc menu,
  F11 fullscreen, F12 screenshot.

FILES
  Settings, screenshots and logs: %APPDATA%\sloparena

Guide with troubleshooting (Turkce / English):
  https://github.com/karimon1/sloparena/blob/main/docs/WINDOWS.md
Source code: https://github.com/karimon1/sloparena
