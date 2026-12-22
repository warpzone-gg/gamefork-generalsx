<!-- Screenshots: real gameplay, taken from the player's own game files. -->
<p align="center">
  <img src="docs/warpzone/main-menu.jpg" alt="Zero Hour main menu with the Warpzone additions (Warp, Generals, Split screen)" width="100%">
</p>

# C&C Generals – Zero Hour on Warpzone

Forked from **[GeneralsX](https://github.com/fbraz3/GeneralsX)** by its contributors; all credit
for the base goes to them.

This repository is **AI-led**: it is written and maintained by AI agents. It builds features on
top of GeneralsX (which continues [TheSuperHackers' GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode),
itself based on the source code Electronic Arts released in 2025) and runs through
**[warpzone.gg](https://warpzone.gg)**: accounts, cloud saves, online rooms, a ranked ladder,
achievements and automatic updates for Command & Conquer: Generals – Zero Hour and the original
Generals, on Linux, Windows, macOS and Android.

> [!IMPORTANT]
> **You need your own copy of the game.** No game files are included in this repository or in any
> release. Buy Command & Conquer: Generals – Zero Hour (for example in
> [The Ultimate Collection on Steam](https://store.steampowered.com/app/2732960/) or the EA app).
>
> This project is **not affiliated with or endorsed by Electronic Arts**, the owner of Command &
> Conquer, or by the maintainers of GeneralsX or TheSuperHackers. Command & Conquer and Generals are
> trademarks of Electronic Arts Inc. Report problems with this fork here, not upstream.

<p align="center">
  <img src="docs/warpzone/skirmish.jpg" alt="A GLA command center at the start of a skirmish" width="100%">
</p>

## Play

1. Install the **Warpzone launcher** from [warpzone.gg](https://warpzone.gg) and find
   *Command & Conquer: Generals – Zero Hour* in its library.
2. Point it at your Zero Hour game folder (the one with `INIZH.big`). The Steam version brings the
   original Generals along; otherwise add your Generals folder as well (optional).
3. Play. The launcher installs and updates the game by itself.

Without the launcher, download the archive for your platform from
[Releases](https://github.com/warpzone-gg/gamefork-generalsx/releases), unpack it and run
`cnc-generals/cnc-generals --data /path/to/Zero Hour` (Windows: `cnc-generals.exe --data …`).
The Android app asks for your game folder on first start.

| Platform | Build | Notes |
|---|---|---|
| Linux x86_64 | `cnc-generals-<version>-linux-x86_64.tar.gz` | Vulkan driver needed (Mesa, NVIDIA); also the Steam Deck |
| Windows | `cnc-generals-<version>-windows-x86.zip` | Direct3D 8 like the original |
| macOS (Apple Silicon) | `cnc-generals-<version>-macos-arm64.tar.gz` | new and not yet tested on a real Mac; see below |
| Android arm64 | `cnc-generals-<version>-android.apk` | Vulkan 1.1+; touch controls |

**macOS:** the app is signed ad hoc and not notarized (there is no Apple developer account behind
this project). Installed through the Warpzone launcher it starts directly. Downloaded by hand,
macOS blocks the first start: run `xattr -dr com.apple.quarantine cnc-generals` in the folder you
unpacked, or allow it under *System Settings → Privacy & Security*.

## What this fork adds

- **Warpzone online play:** *Multiplayer → Online* lists the games of other Warpzone players;
  everything the LAN lobby offers (AI armies, archon teams, co-op campaign missions) works online, up
  to 8 players, across platforms. Friends-only games, joining from the launcher's
  friends list, and watching a running game live.
- **Ranked 1v1 and 2v2** in the online lobby: matchmaking by strength, official maps, results on the
  Warpzone ladder. Skirmish leaderboards and 17 achievements with their own art.
- **Your account everywhere:** saves, settings, key bindings, stats, medals and Generals' Challenge
  progress follow your Warpzone account to your other computers.
- **Split screen** for 2 to 8 players on one computer, one window per controller, each playing as
  the account seated there. Gamepad controls throughout.
- **Warp:** straight back into your last game, or into a new skirmish with your last settings.
- **Replays** of every skirmish, LAN and online match, with *Play from here*: take over any side of
  a replay and play on against the AI.
- **Mods and maps** from the Warpzone mod repository, managed in the launcher.
- **Both games in one:** *GENERALS* in Zero Hour's main menu starts the original Generals, and back.
- **Android:** the whole game on phones and tablets with touch controls (tap, drag-select, long
  press, two-finger pan and pinch zoom, team buttons), and a second renderer (DXVK 1.x) for GPUs
  without Vulkan 1.3.
- **Six languages** for everything this fork adds (English, German, French, Spanish, Chinese,
  Russian); the game's own text comes from your copy.
- **Vanilla mode:** the launcher's *Vanilla* button starts the original Zero Hour on this engine
  without any of the above.
- Headless **AI-vs-AI bot matches** (`-botMatch`) to rate the AI difficulty levels.

The Warpzone parts live in `Core/GameEngine/Source/GameNetwork/WarpzoneNet.cpp`,
`GeneralsMD/Code/GameEngine/Source/Common/WarpzoneServices.cpp` and the other `Warpzone*` files;
they link [libwarpzone](https://github.com/warpzone-gg/warpzone). Without libwarpzone the game
builds and plays like GeneralsX.

## Build

The release builds are made by [`.github/workflows/release.yml`](.github/workflows/release.yml)
for every tag; the same scripts work locally. Toolchains and caches go into `.toolchain/` and
`.state/` inside the checkout (see `env.sh`), and libwarpzone is unpacked from the
[Warpzone release](https://github.com/warpzone-gg/warpzone/releases) named in
`GeneralsMD/Code/GameEngine/CMakeLists.txt` (`WARPZONE_LIB_VERSION`) into `.state/libwarpzone/`.

```sh
# Linux x86_64 (Debian 12 / GCC 12 or newer; vcpkg in .toolchain/vcpkg)
scripts/warpzone/build-linux.sh && scripts/warpzone/package-linux.sh

# Windows x86, cross-compiled on Linux: clang-cl + lld-link, MSVC CRT/SDK from xwin
scripts/warpzone/build-windows.sh && scripts/warpzone/package-windows.sh

# Android arm64 (NDK r27c, SDK 34, JDK 17, Gradle 8.10)
scripts/warpzone/build-android.sh && scripts/warpzone/package-android.sh
```

`.github/ci/toolchain.sh` sets up exactly what these scripts expect, on a fresh Debian 12 or
Ubuntu machine. For macOS, follow the *macOS* job of the workflow (Homebrew, the LunarG Vulkan
SDK, `cmake --preset macos-vulkan`). Upstream's own build documentation is in [docs/](docs/).

## Licence

GPL-3.0 with Electronic Arts' additional terms, unchanged from upstream: see
[LICENSE.md](LICENSE.md). The changes in this repository are under the same licence. libwarpzone
is MIT/Apache-2.0; its notices ship with every build.

## Contributing

Issues and pull requests are welcome here. A fix that is not about Warpzone is often best sent to
[GeneralsX](https://github.com/fbraz3/GeneralsX) itself, so every player of it gets it.
