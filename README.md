# OpenSF

An open reimplementation of the engine of *ShadowFlare* (Denyusha, 1998–2002),
aiming at a faithful game on modern PCs first and the Nintendo 3DS later.

OpenSF contains **no game data**. You need your own copy of ShadowFlare
(the Steam release works) and point OpenSF at its install folder.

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

Needs CMake ≥ 3.20, a C11 compiler, and SDL3 (≥ 3.4) for the viewer.

## Tools

```sh
# summary of a sprite file (or many)
build/sfinfo "$SF/Character/ENEMY/00000000/Animation.Njp"
build/sfinfo -v FILE                    # every frame and its parts

# browse frames: arrows, PgUp/PgDn, Up/Down = palette, S = shadow
build/sfview "$SF/Player/Male/Animation00.Njp" "$SF/Player/Male/Animation00.Sdw"

# contact sheet PNG of frames FIRST.. (COUNT of them)
build/sfview --sheet out.png FILE [FIRST [COUNT]]

# play a character: Left/Right animation, Q/E facing, Space pause, +/- speed
P="$SF/Player/Male/Animation00"
build/sfanim "$P.Caf" "$P.Njp" "$P.Sdw"
build/sfanim --strip out.png ANIM "$P.Caf" "$P.Njp" "$P.Sdw"   # all frames x 8 facings
```

## Status

- [x] RCLIB-L decompression
- [x] Sprite/tile pattern files (`.Njp`, `.Sdw`): all 484 shipped files parse
- [x] Animations (`.Caf`): all 170 shipped files parse; `sfanim` plays them
- [ ] Maps (`.Map`, `.Gnd`, `.Obl`, `.Lst`)
- [ ] Scenario scripts, NPCs, dialogue
- [ ] Combat, AI, items, saves
- [ ] 3DS front-end

## Ground rules

OpenSF is written from an understanding of the file formats and of the
original engine's behaviour. Decompiler output is studied, never pasted.
