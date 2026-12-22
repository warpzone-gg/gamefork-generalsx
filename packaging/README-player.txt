Command & Conquer: Generals - Zero Hour on GeneralsX
====================================================

GeneralsX is the engine of Command & Conquer: Generals and Zero Hour (EA's
2025 release, GPL-3.0), continued by TheSuperHackers and ported to Linux and macOS by the GeneralsX project
(https://github.com/fbraz3/GeneralsX). This build is made for Warpzone.

You need your own copy of Zero Hour (Steam, EA App, The First Decade or the
CDs). No game data is included. Start the game from the Warpzone launcher and
pick your game folder (the one with INIZH.big), or start it yourself:

  Linux:    cnc-generals/cnc-generals --data "/path/to/Zero Hour"
  Windows:  cnc-generals\cnc-generals.exe --data "C:\path\to\Zero Hour"

On Linux the game needs a Vulkan graphics driver (Mesa for AMD and Intel, the
NVIDIA driver for NVIDIA).

Settings, saves and replays are kept per Warpzone player, and saves sync to
your account:
  Linux:    ~/.local/share/warpzone/saves/<player>/command-conquer-generals
  Windows:  %APPDATA%\warpzone\saves\<player>\command-conquer-generals
The first player takes over the folder of earlier versions
(~/.local/share/GeneralsX/GeneralsZH, Documents\Command and Conquer Generals
Zero Hour Data). CNC_NO_WARPZONE=1 starts the game without Warpzone (old folder).
Logs (Linux): ~/.local/share/cnc-generals/logs

Bot matches (AI against AI, no graphics, as fast as the computer allows):

  cnc-generals/cnc-generals -botMatch "maps\tournament desert\tournament desert.map"
      -botPlayers hard:usa,easy:random [-botSeed 7] [-botMinutes 45]
      [-botOut result.json] [-botReplay match.rep] [-botCash 10000]

A player is easy, medium or hard, then the army: usa, china, gla, a general
(FactionAmericaAirForceGeneral, FactionGLAToxinGeneral, ...) or random; @1 and
@2 put players into teams. The result (winner, game time, each side's score) is
printed as JSON and written to -botOut (on Windows only there, give a full path).
The same seed plays the same match again; an unknown map lists the maps.
Exit code 0 = decided, 2 = time limit reached (a draw), 1 = wrong arguments.

Licence: GPL-3.0 with EA's additional terms, see LICENSE-GeneralsX.md.
Fonts: Liberation (SIL OFL) and Font Awesome, see fonts/LICENSE.*.
Not affiliated with or endorsed by Electronic Arts.
