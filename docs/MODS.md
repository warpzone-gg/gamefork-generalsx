# Mods for Zero Hour on Warpzone

Players add mods in the Warpzone launcher (Mods tab of Command & Conquer:
Generals - Zero Hour). The launcher downloads and unpacks them into
`<warpzone home>/mods/command-conquer-generals/<name>/<version>/files/` and
writes the active set to `active.lock.json` next to them (Linux
`~/.local/share/warpzone`, Windows `%APPDATA%\warpzone`, `WARPZONE_HOME`
overrides). The game reads that file at start (Core/GameEngine/Source/Common/
WarpzoneMods.cpp):

- every `*.big` in a mod (any depth) is mounted over the game's own archives,
  mods in the lockfile's load order (dependencies first, later mods win), like
  `-mod` and the `!name.big` convention;
- a mod's loose `Maps/<map>/<map>.map` folders appear in the skirmish and
  multiplayer map lists (data in a `.big` that replaces `Maps\MapCache.ini`
  works too, as in classic modding);
- the main menu names the active mods next to the version watermark;
- an online room carries the active set's lockfile hash (the launcher syncs it
  for players who join from it). Everyone in a multiplayer game needs the same
  mods (the engine's INI checksum refuses a mismatch).

`CNC_MODS=0` starts without mods. Split-screen players 2+ read the same file,
so all windows run the same set. Changing the set needs a restart of the game.

## Making a mod

```
mymod/warpzone-mod.json      # wz mod-new mymod/  (category "mod" or "map")
mymod/content/Data/INI/...   # packed into mymod.big by mod-pack.py
mymod/content/Maps/MyMap/MyMap.map  # stays loose
scripts/warpzone/mod-pack.py mymod out.zip
wz mod-upload command-conquer-generals mymod/warpzone-mod.json out.zip
```

INI directories (`Data\INI\Object\`, `Data\INI\Multiplayer\` ...) load every
file in them, so a mod can add to the game without replacing EA's files.
Sample: packaging/warpzone/mods/more-starting-cash (two more starting-cash
choices). Only own or properly licensed content: archives with the original
game's files are rejected by the moderators. Limit 50 MB per archive.
