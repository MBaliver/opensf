# OpenSF

An open reimplementation of the engine of *ShadowFlare* (Denyusha, 1998-2002) for Linux and Windows.

With every OpenSF option off it plays as the original does: the same draws of the random numbers, pictures and sounds,
compared tick by tick with the original program. It also plays online with the original, as host or as guest. On top of
that it brings wide screens, borderless full screen, configurable keys and other options.

OpenSF contains **no game data**. You need your own copy of ShadowFlare (the Steam release works).

## Play

1. Download the archive for your system from the Releases page and unpack it.
2. Start `OpenSF.exe` (Windows 10 or later, 64 bits) or `OpenSF` (Linux, 64 bits, glibc 2.35 or later).
3. The first time, choose the folder that has `ShadowFlare.exe` in it. If you put OpenSF inside that folder, it does not ask.

Your characters stay in the game's own `Save` folder, in the original's format, and open in both. Make a copy of that folder
before you start. If OpenSF says it cannot write there (`C:\Program Files`), copy the whole game folder to a place of your own.

Settings are kept in `%APPDATA%\OpenSF` on Windows and `~/.local/share/OpenSF` on Linux. To choose another copy of the game,
delete `opensf-game.cfg` there. An `opensf.cfg` in that folder is read too (see `opensf.cfg.example`).

Windows may warn that the program is not signed.

## Layout

```
src/core/            portable engine: plain C11 + stdio, no platform headers
src/platform/sdl3/   PC front-end (SDL3)
tools/               command-line inspectors
docs/formats.md      what is known about the data files
```

## Build

```sh
cmake -S . -B build && cmake --build build
```

Needs CMake ≥ 3.20, a C11 compiler (GCC or Clang; on Windows, MinGW-w64) and SDL3 (≥ 3.4) for the game and the viewers.
`.github/workflows/build.yml` has the exact steps of both releases. From Linux, the Windows version:

```sh
cmake -S . -B build-win -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres \
  -DCMAKE_EXE_LINKER_FLAGS=-static -DSDL3_DIR=SDL3-VERSION/x86_64-w64-mingw32/lib/cmake/SDL3   # SDL's "mingw" package
```

`ctest --test-dir build` needs no game data. The comparison with the original is in `tools/difftest`.

## Tools

```sh
# summary of a pattern, animation, map object, audio bank, or scenario .Mct file
build/sfinfo "$SF/Character/ENEMY/00000000/Animation.Njp"
build/sfinfo -v FILE                    # every frame, animation, object, clip, or spawn

# browse frames: arrows, PgUp/PgDn, Up/Down = palette, S = shadow
build/sfview "$SF/Player/Male/Animation00.Njp" "$SF/Player/Male/Animation00.Sdw"

# contact sheet PNG of frames FIRST.. (COUNT of them)
build/sfview --sheet out.png FILE [FIRST [COUNT]]

# play a character: Left/Right animation, Q/E facing, Space pause, +/- speed
P="$SF/Player/Male/Animation00"
build/sfanim "$P.Caf" "$P.Njp" "$P.Sdw"
build/sfanim --strip out.png ANIM "$P.Caf" "$P.Njp" "$P.Sdw"   # all frames x 8 facings

# walk a map: arrows or mouse drag, Shift = fast, O = objects, J = walkability overlay
build/sfmap "$SF" 3rd_1-1
build/sfmap --png out.png "$SF" 3rd_1-1 8 [judge]    # whole map, 1/8 size
build/sfmap --crop out.png "$SF" 3rd_1-1 X Y W H [judge]

# the game (OpenSF in the releases). Without arguments: the title screen, as a player starts it.
# With a game folder: straight into a Scenario/<id>/ (default 00000001) or map name
# The game's own keys (its manual): left-click move/attack, SHIFT+left-click attack in
# place, right-click the selected spell (F1-F8) or attack (F9), R walk/run, CTRL run,
# B mine, S status, I items, N map (arrows scroll, Enter recentres), SPACE companion
# Active/Inactive.
# OpenSF extras: arrows move, F12 save, F10 mute, -/= BGM volume, V/[VOL] volume menu,
# F11 next BGM, PgUp/PgDn previous/next scenario, Home weapon layer, J nav, O objects,
# mouse wheel previous/next spell, Ctrl + wheel camera zoom (switch in ESC > OpenSF Options).
# All of these can be rebound in ESC > Key Bindings.
build/sfplay "$SF" [00000001]
build/sfplay --fps 144 --lang lang/pt_BR.txt --config opensf.cfg.example "$SF" 00000001
build/sfplay --save "$SF/Save/0000.Ssv" "$SF"       # start from an original save
build/sfplay --female "$SF"                          # a new game as the female character
```

## Status

- [x] RCLIB-L decompression
- [x] Sprite/tile pattern files (`.Njp`, `.Sdw`): all 484 shipped files parse
- [x] Animations (`.Caf`): all 170 shipped files parse; `sfanim` plays them
- [x] Map ground (`.Map`, `.Lst`, `.Gnd`) incl. walkability: all 165 maps load; `sfmap` shows them
- [x] Map objects (`.Obl`): all 165 maps load and render with shadows, tinting and depth sort
- [x] Walkability navigation, A* pathfinding, and playable movement/combat mockup (`sfplay`)
- [x] Audio banks (`.Voc`): all 9 shipped BGM/SFX banks parse; `sfplay` plays looping BGM and combat SFX (`.Anm` map layer is unused in shipped data)
- [x] Scenario map control (`Scenario.Mct`): all 36 scenarios parse; `sfplay` loads real spawns, NPCs, scenario objects (`Character/OBJECT/*`), enemies, BGM, portals, hover tooltips, and an interactive volume menu
- [x] Extensible foundations in `src/core/`: sub-pixel high-FPS camera (`cam`), localization string table (`i18n`, e.g. `lang/pt_BR.txt`), anchor-based UI layout (`ui_layout`), and external config (`cfg`, `opensf.cfg.example`)
- [x] Scenario scripts (`Scenario.Scs`): all 36 parse and `sfinfo -v` prints them as source (all 76 commands named); a script interpreter (`src/core/scr.c`) runs them in `sfplay`: NPC conversations follow quest state, menus work, quest/save flags change, scripted item and gold drops appear, zones and scenario changes are script-driven
- [x] Scripted objects: chests open and drop their loot, `SETACTIVE` shows and hides objects, `[EXECFUNCTION]`, `[ONJUDGE]` and `[ENEMYDEAD]` blocks run, floating `MESSAGEBOX` labels
- [x] Shops with the real stock tables, engine buy/sell/repair prices, item instances (rolled attributes, durability, identified flag)
- [x] Chest and enemy loot from the real drop tables; gold drops
- [x] Combat with the enemies' own stat blocks: hit rolls, damage, experience, level-ups with class growth
- [x] Warp gate list, script sounds, floor-layer objects
- [x] Inventory as the game keeps it: 11 equipment slots, 9x4 backpack, 4x2 belt, gold piles; click gear to take it off, wheel or PageUp/PageDown to scroll
- [x] Saving (`F12`), for loaded and new characters: back to the `opensf*.Ssv` the game was started from, else to a new one, or to `--save-out FILE`; never over the original game's saves. Resume with `--save`
- [x] Enemy behaviour from `System/Game/Parameter/Control.aid`: waiting, wandering, chasing, retreating, melee attacks and stagger rolls
- [x] The game's own bottom bar: HP and MP tubes, level, a clickable potion belt with item icons, and ITEM opens the inventory
- [x] The game's item window (9x4 backpack, item icons, equipment over the silhouette) and speech balloons over the speaker, as in the original, that grow with the text
- [x] Original-style HUD touches: area name, enemy name tag, and the compass from `Player/Common/compasses.Njp`
- [x] ESC menu in the original's style (also opened by the bar's MENU): window or fullscreen, 4:3 / 16:10 / 16:9 / 21:9, window size, volumes, save and exit; remembered in `opensf-video.cfg`
- [x] Key Bindings page in the ESC menu: every hotkey, two inputs each (keys, wheel, horizontal wheel, mouse buttons 3-5, with Ctrl/Shift/Alt), clash warning, defaults; kept in `opensf-keys.cfg`
- [x] The game's STATUS window (`C` or the bar's STATUS) with the character's values
- [x] The game's trade window: a paged 9x9 grid of icons (wheel or PageUp/PageDown), name and price on hover
- [x] The warp gate's own window (paged list), the EXP gauge above the bar and the game's arrow cursor
- [x] Bowgun bolts and enemy missiles; spells for enemies and the player (right click, F1–F9 quick slots, MP)
- [x] The ten storage tabs; the companion (follows, fights, levels with the player's gear bonuses)
- [x] Scenario effects and traps (steam/flame jets, shooters)
- [x] Item database and tables (`Item.Ibn`, `Table.Tbd`): 2,860 items and 138 tables parse; `sfplay` has ground drops, an inventory panel and equipment that changes the player's sprite layers
- [x] Saved games (`Save/NNNN.Ssv`): the container, checksum and structure are decoded (validated on one real save); `sfplay --save FILE` starts in the save's scenario with its equipment and max HP
- [x] Elemental levels (the affinities), armor wear, the female character (`--female`)
- [x] Rain and full-screen pictures (the epilogue)
- [x] The automap (N): explored masks read and written in the game's format
- [x] The blackjack table behind `STARTCARDGAME` (unused by the shipped scripts; `--crop-card TICKS HITS` plays it)
- [x] OpenSF's own options (ESC > OpenSF Options), each marked by what it does in a network game: *soft* ones work, also with players of the original; *hard* ones only with "Hard Mods in Network Games" on (off by default) and the same hard ones on for every player; *solo* ones are off there
- [x] Network play with the original, both ways: a host and up to three guests (`docs/net-design.md`)
- [ ] Chapters 2 to 4: all 209 maps load and play; the comparison with the original is not finished
- [ ] Nobody has played the whole campaign from end to end yet
- [ ] 3DS front-end: stage 1 done, `sf3ds` (a map viewer on the real core); the game itself is next

## Ground rules

OpenSF is written from an understanding of the file formats and of the
original engine's behaviour. Decompiler output is studied, never pasted.

## Licence

GPL-3.0, see `LICENSE`. The releases carry SDL3, under its own zlib licence. *ShadowFlare* and its data belong to their
owners; this project is not affiliated with them.

## 3DS (first stage)

With devkitPro installed (devkitARM + libctru):

```
cmake -B build3ds -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build3ds        # build3ds/sf3ds.3dsx
```

Copy the game folder to `sdmc:/3ds/opensf/ShadowFlare` (only `Map/` is
read so far) and start `sf3ds.3dsx` from the Homebrew Launcher. It shows the
maps on the top screen. Circle pad or D-pad pans (hold B to go faster), L/R
changes the map, Y toggles objects and START quits.

