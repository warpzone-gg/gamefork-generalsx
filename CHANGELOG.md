# Changelog

What changed for players, newest first. The section of each version is its
release note in the launcher.

## 0.20.0

- macOS: a first build for Macs with Apple Silicon (M1 and newer), installed and updated by the Warpzone launcher like the other platforms. It is new and has not been tried on a real Mac yet; split screen is not available there.
- The game's code, with everything Warpzone adds, is now on GitHub: https://github.com/warpzone-gg/gamefork-generalsx. Every release is built there automatically for Linux, Windows, macOS and Android.
- Crash reports (sent automatically when the game stops unexpectedly, without anything personal) now go to Warpzone's own feedback service.
- Android: phones with an older Snapdragon graphics chip (Adreno 500 series, for example the OnePlus 5T) start the game again. They keep their own graphics driver and use the game's second renderer.

## 0.19.9

- Every intro video can be skipped with any control, every time: a tap on Android, any key, any mouse button or any gamepad button on PC (before only Esc). This covers the logo and trailer at start, the mission briefing videos and the full-screen videos in missions.
- The control bar at the bottom keeps its original shape instead of being stretched across wide screens: it sits in the middle, and the battlefield stays visible to its left and right. Options.ini `NativeAspectHUD = no` stretches it again.
- Android: the button descriptions of the control bar (cost, what a unit does) now show in front of the team buttons on the left instead of behind them.

## 0.19.8

- Android: fights on phones with 4 GB of memory stay at 60 fps far more often. The game now needs about a third less memory (on a Galaxy A51: 1.25 GB instead of 1.9 GB), so the phone no longer has to squeeze other memory while you play; those squeezes were the long stutters of up to half a second. In a test fight the stutters went from about 50 to 2-12 every two minutes, and almost every five-second stretch now holds 59-60 fps (before often 37-55).
- Android: maps load faster (about 10 instead of 16 seconds on a Galaxy A51): only the units and buildings of the armies in the match are loaded ahead, not those of all twelve armies.
- Android: the ground uses the game's own tile pictures at their original size again (the same look, a quarter of the memory per side).
- Android (Mali phones): the game clock and other on-screen text no longer make the game wait for the graphics chip when they change.

## 0.19.7

- Android: fewer slowdowns in fights. Phones and tablets now play on the Medium detail level (also when an older version had set High): unit shadows are flat instead of 3D shadow volumes, which cost a lot on phone graphics chips and caused the long stutters when many units fought. Options can raise it again.
- Android (phones with a Mali graphics chip): the graphics setups the game needs are now stored on the phone and prepared at start, so a new kind of explosion or unit no longer stops the game for a moment to set them up. The app ships with a set from a Galaxy A51.
- Android: the minimap moves the view instead of sending units. Tap it to look there, slide a finger over it and the view follows your finger. Superweapons waiting for a target can still be aimed on it.
- Android: team buttons on the left edge, like the superweapon buttons on the right. Tap the empty button to make the selected units a team, tap a team button to select that team again (tap twice to jump to it), hold it to put the selected units into it instead. Each team adds a new empty button, up to five. They are the same teams as the keys 1-5.
- Zoomed far out (two fingers on Android, or a raised MaxCameraHeight on PC), the ground is now drawn across the whole view instead of ending in black.

## 0.19.5

- Android: the map no longer scrolls off into the top-left corner by itself when a match starts. Scrolling by holding the pointer at the screen edge is switched off on touch screens (the pointer stays wherever the last finger was, so it kept scrolling).
- Android: two-finger camera in a match works like a map app: the ground follows your fingers (dragging right moves the map right), pinching zooms, and both work together in one gesture. The two points of the ground under your fingers stay under them the whole time.
- Android: pinching out zooms out further than before (1.6 times the old limit). A match still starts at the usual height, and the mouse wheel keeps its old limit.

## 0.19.4

- Android: phones with an older Mali graphics chip (tested on a Galaxy A51) now run at about 60 fps instead of 10-20. The game no longer rebuilds its connection to the screen every frame, draws the picture already turned for the landscape screen so the phone does not have to rotate it, uploads unit and tree data much faster and plays sounds without stopping the game to unpack them.
- Android: the black strip above the bottom control bar is gone: the battlefield now shows under the control bar as on PC.
- Android: building foundations, craters and scorch marks no longer show up as black squares, the white patches on the buttons above the right-hand side of the control bar and the white spikes around supply depots are gone. Textures now load in their full quality (the game wrongly thought the phone could not show them), and unit shadows are drawn again.
- Android: maps load faster on phones and tablets with Adreno graphics.
- Android and Linux: no more short pauses when a sound is played for the first time or a new music track starts.

## 0.19.3

- Android: much smoother. On a Galaxy Tab S5e a whole skirmish between two Hard AIs now holds about 60 fps (before 45-55 with stutters). The picture is drawn once at game size and scaled straight to the screen, tank tracks no longer make the game wait for the graphics chip every frame, the bloom/HDR effect starts switched off on phones and tablets (GENERALSX menu can turn it on again, also on an existing install), and unit models load with the map instead of the first time a unit appears.
- Android: the black strip above the bottom control bar on wide phones should be gone (the game now draws at game size directly, the path that cut off the battlefield there is no longer used).
- The minimap is back to the original layout (the map keeps its shape, with dark bars beside it on wide screens).
- Rare short pauses remain when the AI computes long paths; they come from the original pathfinding and have to stay as they are, or games against other platforms and replays would go out of sync.

## 0.19.2

- Android: the launcher's Vanilla button now works on Android too. Switching between Vanilla and Play while the game is running restarts it in the chosen mode.

## 0.19.1

- Android: fixed a crash while a map loads (seen on Mali phones such as the Galaxy A51).
- Android: faster. The game now draws at most 720 lines and scales the picture up to the screen instead of drawing every frame at the phone's full resolution, and a phone starts on Low detail (Options can raise the detail again).
- Android: the game always stays in landscape, also when the phone was held upright at start.
- Android: the FPS, clock and game-time readouts sit together at the top centre in a bigger font instead of tiny in the rounded corners.
- The minimap fills its box on wide screens (phones, 16:9 and wider monitors) instead of leaving black bars beside the map.

## 0.19.0

- Android: phones whose graphics chip has only Vulkan 1.1 or 1.2 (for example Samsung Galaxy A51 and other phones with an older Mali chip) now run the game instead of showing "this device's graphics chip can't run the game". They get a second renderer made for such chips; it may run slower than on newer phones.
- Linux: computers with an older graphics card (Vulkan 1.1 or 1.2) now fall back to the same renderer instead of failing to start.
- Vanilla mode: started with the launcher's Vanilla button (or the Steam tool "Warpzone (vanilla)"), the game looks and plays like the original Zero Hour: no Warp, no Warpzone account, cloud saves, rooms, ladder, leaderboards or achievements, no launcher mods, and none of our menu additions (WARP, GENERALS, SPLIT SCREEN, RANKED, PLAY FROM HERE, AI Elo ratings, Archon teams and co-op missions). Settings and saves are the game's own. Controller and touch input stay.

## 0.18.0

- Achievements: 17 Warpzone achievements with their own names and icons, for example a win with each faction, a blitz win under 10 minutes, beating Hard AIs, winning outnumbered, ranked and split-screen wins, co-op missions, the three campaigns and the Generals' Challenge. They unlock for the account playing that window (each split-screen player their own), also offline, and the score screen names what you just unlocked. Replays, spectating and games played on from a replay do not count.
- Play on from a replay: open the menu (Esc) while watching a replay and choose PLAY FROM HERE. The player you are watching becomes yours (a human's or a bot's seat) and the AI takes over everyone else; watching nobody, the AI plays every side and you watch on. Such a game is not recorded and does not count for stats or achievements.

## 0.17.1

- Ranked 2 vs 2: every player's result now reaches the Warpzone ladder (in 0.17.0 only the host's did, so 2 vs 2 matches were rated late).

## 0.17.0

- Ranked play: RANKED 1V1 and RANKED 2V2 in the Online lobby put you in the Warpzone matchmaker. When it finds players of your strength, the match sets itself up on an official map (teams, start) and the result counts on the Warpzone ladder. Click the button again to stop searching.
- Split screen: every window now plays as the Warpzone account seated at that controller in the launcher's Who plays?, with its own saves, settings, stats and player name. A seat without an account plays as a guest, as before.
- Your settings follow your Warpzone account to your other computers: scrolling, mouse, camera and replay options (not the graphics and resolution, which belong to each machine), your own key bindings (CommandMap.ini in your user folder) and your stats, battle honors, Generals' Challenge medals and completed generals. Progress from two computers is merged, nothing is lost.
- LAN and online wins and losses now count in your stats.

## 0.16.0

- Warpzone's own parts of the game now speak your language: English, German, French, Spanish, Simplified Chinese and Russian. That covers the Warp and Split screen buttons in the main menu, the warp menu, the controller button legend, the Online lobby messages, spectating, rejoining and co-op notes, and the Android setup screen. The language is the one chosen in the Warpzone launcher (otherwise your system's).
- The game's own text (menus, units, missions) still comes from your copy of the game, in whatever language it is.
- Chinese text now shows on Linux and Android without any extra fonts installed.

## 0.15.0

- Play with your friends: host from the Warpzone launcher and choose Friends only, and only your Warpzone friends see your game in their Online lobby. They can also join it straight from the launcher with Join their game in the Friends tab. Private (by code) and Who may watch from the launcher apply too.
- Joining a game from the launcher now opens the Online lobby and joins it as soon as the main menu is there (before, the battle running behind the main menu could keep it from opening).

## 0.14.0

- The launcher's settings now apply in the game: display mode (borderless, fullscreen or window), resolution (the desktop's or the one you pick) and music and effects volume, set once for all Warpzone games. Whenever you change them in the launcher, Zero Hour takes them over at its next start; changes you make in the game's own Options menu stay until then. Effects volume covers sound effects, 3D sounds and voices.
- Borderless and fullscreen both start Zero Hour full screen; Window starts it in a window of the chosen size.

## 0.13.0

- Watch online games: in the Warpzone launcher, Watch on a running Zero Hour game opens it as a spectator. You see the match as it happens, every side at once like in a replay (money, units, the players' views), also when you come in late: the game first runs through what you missed at high speed. Spectators take no seat and the players don't wait for them. When the match ends you get the score screen. Watching a game that has not started yet waits for it (OK stops watching).
- Every online game you host can be watched by other Warpzone players. Observer seats in the lobby still work as before for anyone who wants to be in the game from the start.

## 0.12.0

- Every match is kept as a replay: when a skirmish, LAN or online game ends, it is saved in your Replays folder under its date and time (for example 20261110_213012), next to LastReplay, which is still overwritten each time. Load Replay in the main menu lists them all with date and map. Replays belong to your Warpzone account, like your saves. To turn it off, set ArchiveReplays = no in Options.ini. Campaign missions have no replays (as in the original).

## 0.11.1

- Android: on a phone or tablet whose graphics chip can't run the game (it needs Vulkan 1.3, or a Snapdragon/Adreno chip), the app now says so right away instead of copying your files and then closing at start. Older Mali chips (for example in the Galaxy A51) are among them.
- Android: crash reports now carry what went wrong, so faults on phones can be fixed.

## 0.11.0

- The original Command & Conquer: Generals (without Zero Hour) is now in here too: GENERALS in Zero Hour's main menu starts it, and ZERO HOUR in its main menu takes you back. Campaigns, Skirmish against the AI, LAN games and replays of the original play as they did in 2003.
- It needs your Generals game folder as well (the one with INI.big; Steam installs it along with Zero Hour). The launcher finds it like the Zero Hour folder; without it the button does not show. Windows and Linux; the Warpzone extras (cloud saves, warp, online rooms, split screen, controller, mods) stay Zero Hour's for now.

## 0.10.0

- Android (first test build, not yet tried on a real phone or tablet): Zero Hour on Android phones and tablets (arm64 with Vulkan), installed and updated by the Warpzone launcher. On first start the app asks for the folder of your own Zero Hour (the one with INIZH.big; the Steam version brings the base game along) and copies about 3 GB into the app. Your PC's Warpzone launcher can send the folder to the phone (Send to my other devices); it then lands in Download/Warpzone/command-conquer-generals, where the picker opens.
- Touch controls: tap selects and gives orders, drag draws a selection box, a long press is a right click, two fingers move the camera, pinch zooms. A controller works as on the PC.
- Built on the community Android port of the same engine (fadi-labib/Generals-Android). Adreno GPUs (Snapdragon) get a bundled Mesa Turnip driver; other GPUs use their own Vulkan driver. Split screen is PC only.

## 0.9.0

- Mods: add mods and maps for Zero Hour in the Warpzone launcher's Mods tab, and the game loads them when it starts. The main menu names the active mods at the bottom left. Changing your mods needs a restart of the game.
- Online games carry the host's mods; everyone in a multiplayer game needs the same mods.
- Mod makers: a mod is a zip with .big archives and/or a Maps folder, uploaded to the Warpzone mod repository (every version is checked by a moderator first).

## 0.8.0

- Split screen: SPLIT SCREEN in the main menu (below Exit Game) splits your screen into one window per connected controller, at least 2 and up to 8 players. Every player has their own view, command bar and cursor, and plays with their own controller; mouse and keyboard work in whichever window you use them.
- Player 1 hosts the game and the others join by themselves: player 1 picks map, armies and AI opponents, the others press Accept, and the match starts. A map with enough start positions is picked when the last one was too small. After a match everybody is back in the same game setup.
- ONE SCREEN in player 1's main menu (or closing player 1's window) ends split screen.

## 0.7.1

- Online play: JOIN GAME in the Online lobby now really joins the selected game (in 0.7.0 it did nothing). Tested with three players, Linux and Windows, in one online game.

## 0.7.0

- Online play through Warpzone: Multiplayer > Online opens the online lobby. Create Game puts your game online, and every Warpzone player sees it in their Online lobby and joins it like a LAN game. Everything the LAN offers works online: up to 8 players, AI armies, observers, archon teams and the co-op campaign missions.
- Join buttons in the Warpzone launcher (and invite links) start the game straight into that online game.
- Players next to you can join the same online game from their own computer (Online too), so friends on your LAN and friends far away play in one match. Linux and Windows players play together.
- Online play needs a Warpzone player name (chosen in the launcher). Rejoining a dropped online game is not there yet (it works in LAN games).

## 0.6.0

- Controller support: plug in an Xbox (or any SDL / XInput) controller and play menus and skirmishes without mouse or keyboard. A strip of Xbox button glyphs (at the top in menus, above the command bar in a game) shows what each button does; View hides it.
- Left stick moves the cursor, A selects / orders / clicks (hold for a box selection), B cancels (right click; in menus: back), X selects your whole army.
- Y jumps to the command bar's first button and back; on the bar the D-pad hops between buttons. After choosing a building or a targeted ability, the cursor returns to where it was on the map, so A places it there.
- Right stick scrolls the map, LT / RT zoom, LB / RB act as Ctrl (force fire) and Shift (add to selection, queue orders). D-pad selects control groups 1-4 (LB + D-pad assigns them), L3 picks the next idle worker, R3 jumps to the last event, Start opens the game menu and skips videos.

## 0.5.1

- LAN games between Linux and Windows: a Linux player and a Windows player now see each other in the LAN lobby and play together without the game going out of sync.
- In-game chat in LAN games now arrives between Linux and Windows players (before, each side saw only its own messages).

## 0.5.0

- Archon mode for LAN games: in the game options, set two or more players to the same "Archon" team (Team list, below 1-4). They play one army together: one base, one bank account, everyone gives orders and builds, and each player keeps their own selection and control groups. An archon team needs only one start position on the map.
- Co-op campaign: the USA, GLA and China campaign missions are in the LAN map list (official maps, at the end, "Co-op: USA 1" and so on). Up to four players on the LAN play the mission together, all commanding the mission's army; the mission's own scripts decide victory and defeat. One player leaving does not end the mission for the others.
- If an archon player leaves a LAN game, the shared army stays with the other players.

## 0.4.0

- The AI armies are rated: the skirmish menu shows each difficulty's Elo next to its name (Easy 1000, Medium 1733, Hard 2374), measured in 300 AI-vs-AI matches.
- You get your own skirmish Elo: it starts at 1000 and moves after every finished skirmish against the AI, by how strong your opponents (and AI allies) were. It is shown in the title of the skirmish menu.
- For bot training and testing: `cnc-generals -botMatch <map> -botPlayers hard:usa,easy:random` plays an AI-vs-AI match without graphics, a 20-minute game in a few seconds, and prints the result (also `-botSeed`, `-botMinutes`, `-botOut <file>`, `-botReplay <file>`; teams with `@1`, `@2`). On Windows use `-botOut`.

## 0.3.0

- Your saves follow your Warpzone account: save on one computer and the game is in the Load list on your others, Linux and Windows alike. Settings, saves and replays are kept per Warpzone player; your existing ones are taken over the first time.
- Warp: the launcher's Warp button, or WARP in the main menu, puts you straight back into the game you left, or into a new skirmish with your last settings. Closing the game in warp mode keeps your match for next time.
- In warp mode, Esc opens the warp menu: who plays which army, Resume, Map and settings (M), Switch game (G) to another Warpzone game, Quit to menu (Q).
- Leaderboards: skirmish victories against the AI, and the fastest victory against a Hard army.
- Saves made on Linux now load on Windows and the other way round.

## 0.2.0

- LAN games survive a dropped player: the game pauses with the disconnect screen, then the AI takes over the missing player's side, so the match goes on for everyone else.
- A dropped player can come back: open the LAN lobby again and accept "Rejoin game". The game catches up to the running match and hands your side back from the AI.
- Not yet: rejoining after the host dropped, or joining a running game as a new player.

## 0.1.0

- First preview: Command & Conquer: Generals - Zero Hour on GeneralsX, the open-source engine, for Linux and Windows.
- Uses your own Zero Hour folder (the Steam version is found by itself). Nothing of the game is included, and your game folder is never changed.
- Campaigns, Generals Challenge, Skirmish against the AI, replays and custom maps work as in the original.
- Not yet: online play through Warpzone. On Linux the game needs a Vulkan graphics driver.
