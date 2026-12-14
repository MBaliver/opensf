# Pictures round 11 (2026-12-14)

Branch `worktree-agent-afdd7db7907b10178`. It starts from the merge of `worktree-agent-a2f27ecceefcf990f` (pictures round 10, `0b6f92a`). Commits:

- `75ddda1` Scenery over the player: actors sort by their own box (SetObject +0x20), the miss text by the target box's corner, the fade starts at the player's last cell (0x4032c0); Mct name colours are B, G, R
- `8de65da` Single player: RETURN opens the chat box (0x443418 -> 0x441970); an empty ENTER keeps it open; the text box's look (opacity 800, caret cell)
- `2385b86` A map change leaves the player idle: the chase and a blow's lunge stop at the warp (warrior_road)
- `bac08c0` difftest: under OSF_LAG a shot keeps its tick (the first-frame compass 1 % was the lagged shot)
- docs: formats.md (round 11 section, draw order, occluder fade, Mct colour, camera), catalog.csv rows, this file

Renders (not in the repo): `~/Projects/opensf-renders/2026-12-14-pictures11/`. Each image shows original | before | after; see LEIAME.md there. Sandbox: `~/.cache/opensf-work/pictures11`.

## Findings

1. **Scenery over the player: the sort rect is the object's own box (fixed).**
   - The exe's `CHARANIMBLOCK::SetObject` (import `0x4733bc`) takes a `RECT*` as its 9th argument. It becomes the screen object's `+0x28`, which `SetDisplayObject` (`0x10005a00`) hands to `InsertSort` (`0x10006a40`).
   - Who passes what: the enemy `+0x20` (`0x45abcc`), the person `+0x20` (`0x45d6b8`), the companion `+0x20` (`0x4603a5`), the option object `+0x20` (`0x45e02b`), the player `+0x2e8` (`0x4354cd`).
   - OpenSF used made-up squares (enemies and people ±80, the companion ±60). Overlapping squares made sort cycles, so scenery slipped in front of the player.
   - The miss text (option `11000011`, effect `0x4e2c`) gets the box `(r+1, b+1, r+1, b+1)` of its target's box (`0x42c80a`). `0x417a60` queues the target box: the player's `+0x2e8` or the object's `+0x20`. OpenSF had a 1-unit box at the target's centre. That box blocked the player in `SortDisplayObject` (`0x10006d00`), so the arch of area 4 (map object 43, slot 2, pat 13) came in front.
   - `sort_obj_list` already matched `InsertSort` / `SortDisplayObject` literally; only its input was wrong.
2. **The occluder fade starts at the player's last cell (fixed; `0x4032c0`).** The walk keeps the last cell in the whole list with the local player's number, of any class. A fallen player's last frame is all underlay (class 3, sorted first), so every standing object after it that meets the box `(x-25, y-60)..(x+25, y)` fades. OpenSF stopped at the first player entry. It also queued a class-0 entry for an actor with no standing cell; it no longer does.
3. **Mct name colours are B, G, R (fixed).** The loaders copy the 4 bytes as one dword to `+0xbc` (`0x428296`, `0x42870d`, `0x428c7d`). The tag (`0x40f652`, `0x40f7ef`) pushes `+0xbe`, `+0xbd`, `+0xbc` as R, G, B. Shipped `80c0e0` (Warehouse) is (224, 192, 128). The pixel % does not move, because the tag is small.
4. **The talk box is the chat box (fixed).** RETURN (`0x443418`) calls `0x441970` in single player too. That opens the engine text box `0x456550` (flags `0x80000041`, at most `0x320` bytes) at (120, 372), 400 x 20:
   - black fill at opacity 800, no frame;
   - text (0xe0, 0xe0, 0xe0);
   - a 6 x 12 caret cell (0x80, 0x80, 0x80) at opacity 500, no blink;
   - the SHIFT channel uses box (0x60, 0x20, 0x20) and caret (0x40, 0x40, 0x90).

   The flag is player `+0x404`. The original's pdump keeps it at 1 through later empty RETURNs, because the text box does not answer an empty Enter. OpenSF (`play_net.c`) now opens the box without a session and drops the line on Enter (`shortcut:` comment).
5. **Camera offset, warrior_road (fixed; it was not the camera).** The camera rule (CalcRealPos − (320, 240), no easing) was already right. At the map change (tick ~249) the original's player goes to state 1 (idle) for 21 ticks. OpenSF kept the Warrior blow's lunge for 4 more ticks, plus the chase. `sfplay.c` now stops the chase and the blow at the warp. Every later position matches; only tick 249 differs, because OpenSF warps one tick earlier.
6. **Compass first-shot 1 % (harness).** `compare.sh`'s `OSF_LAG=1` delayed every event, the shots too. `osf_events.py` now keeps a shot's tick: 0 px at shift 0.

## Before / after

Both columns are OpenSF-only reruns against the same stored original runs (baseline-1214). "Before" is a build of `0b6f92a`; "after" is this branch. Draws are from `sites.py --score` with the matching binary; pictures are world % from report.md.

| scenario | draws before | draws after | pictures changed (world %) |
|---|---|---|---|
| area_00000004 | 1444 | 1444 | s4000 6.3 -> 0.3, s7000 6.5 -> 0.2 |
| area_01000004 | 12163 | 12163 | s13000 9.9 -> 0.2 |
| area_01000003 | 718 | 718 | s10000 5.3 -> 0.4, s13000 5.2 -> 0.2, s16000 0.1 -> 0.0 |
| area_01000002 | 118 | 118 | s7000 3.9 -> 1.5 (s4000 1.2 -> 1.3) |
| area_00010005 | 1368 | 1368 | s22000 1.8 -> 0.5 |
| area_00010002 | 1585 | 1585 | none |
| warehouse | 142 | 142 | none (w00 4.6, w01 7.7) |
| talk | 114 | 114 | t04 3.1 -> 0.2, t05 3.1 -> 0.2, t06 2.9 -> 0.0, t07 2.9 -> 0.0 |
| warrior_road | 663 | 663 | w01 27.1 -> 0.2, w02 22.9 -> 0.2 |
| pickup | 156 | 156 | none (p05 16.3) |
| walk | 406 | 406 | none |
| warp | 479 | 479 | none |

Draws did not drop on any scenario in the regression list.

## Still open

- **warehouse w00/w01 (4.6/7.7).** The original draws the hovered Warehouse building strongly whitened. Not found: `0x45ddd0` pushes constant `0x3e8` tints, `0x40ee70` makes no tint call, and no script colour command was found.
- **pickup p05 (16.3; scroll (-6, 4)).** This is not the camera. OpenSF starts the walk to the dropped item two ticks earlier (aligned `pos.log`: it moves at 161, the original at 163). The steps are the same, but OpenSF stops at (90448, 6421) and the original at (90451, 6378). Either the walk goal or the drop spot differs; not traced.
- area_00000004 s10000/s13000 0.7/0.8; area_00010002 1..2 % (no change from the sort fix; not inspected); area_00010005 s13000/s19000 1.2/1.3; area_01000002 s1000..s7000 1.0..1.5.
- The compass shots were not rerun for every scenario after the harness fix; walk w00 and warp m00 are 0.0.

## Checks

Both builds below have an empty CMAKE_BUILD_TYPE: the normal one (`$S/build`), and ASan/UBSan (`-fsanitize=address,undefined`, `$S/asan`).

- Zero warnings on both builds.
- ctest: 2/2 on both.
- `timeout 6` on 00000000, 00000001, 00010001 and 01000000: rc 124 on both.
- `--test-script`, `--test-input` and `--test-title` ALL PASS on both.
- `--test-foes --crop x.png GAME 00000001` rc 0 and `--crop f.png --crop-fight 30 GAME 00000001` rc 0, on both builds.
- No sanitizer reports.
- GAME is a sandbox copy with pristine Mct files.
