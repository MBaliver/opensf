# RE round 5: where OpenSF differs from `RKC_RPGSCRN.dll` and `RK_FUNCTION.dll`

Sorted by impact on what the player sees or does, highest first. Each entry: the original (function, address;
details in `dll-rpgscrn-function.md`), what OpenSF does (file:line, worktree of 2026-12-10, master 6375da3), the
impact. "Not checked" means OpenSF's behaviour was not traced. The darkness, the virtual screens (`SetParam`'s
packets are rendered by `RKC_UPDIB`) and the camera are not in these two DLLs: the camera and the darkness are the
exe's (`r4-effects-tick.md` 17, `formats.md` "The darkness"). Items already shown to agree are at the end.

## 1. The camera clamps to the map, lags and rounds (the exe's scroll; `RPGSCRN` only subtracts it) -- DONE

**DONE (2026-12-10).** The default is now the engine's scroll (`sf_cam_orig_aim`, `src/core/cam.c`): the player's
pixel (`CalcRealPos`, truncating integers, `sf_obl_world_to_pixel`) minus the screen point he stands on; no clamp, no
smoothing; a negative scroll shows the cleared background past the map edge. OpenSF's eased and clamped camera is the
new "Smooth Camera" switch on the OpenSF Options page (OFF by default; `g_opt.smooth_cam`, `opensf-video.cfg` number 20),
and `camera_smooth` in the cfg keeps its meaning when it is on. **Wide views:** the player stands at half the view
width and 240 (320, 240 on 640). **Half windows (checked in the exe, the tail of `0x41e4f0`):** the view mode
of `0x416fb0` picks the screen point: mode 1 (an ITEM / SPECIAL window, on the right half) view rect (0,0)-(319,411),
origin = player - (160, 240); mode 0x10 (status, magic, storage, shop, map, ..., on the left half) view rect
(320,0)-(639,411), origin = player - (160, 240) and the picture offset +320 (the player at 480); mode 0 (0,0)-(639,411),
origin - (320, 240); 0x11 (both halves, or Mission List, Help, trade, blackjack) leaves the scroll as it was. All four
values are confirmed. OpenSF follows them with `cam_view_mode` (sfplay.c): the centre of the free half, i.e.
`(view_w - 320) / 2` or `320 + (view_w - 320) / 2` on a wide view (an extension; the same on 640). The windows still
overlay the world instead of the world being clipped to the free half (opaque windows hide the same pixels).
Test: `sfplay --test-camera` (hand-worked pixels, truncation, wide and half-window centres); renders
`--crop OUT --crop-at X,Y` with and without `--crop-smooth`. The player is drawn at the interpolated position between
ticks (a display-rate extension), and the scroll follows that same rounded position, so on a tick boundary it is the
engine's integer scroll exactly. The shake is added after the scroll (`0x412720`), kept as is.

* Original: the scroll handed to every `SetPacket` is the player's pixel minus (320, 240) (minus (160, 240) with a
  half-screen window open, plus the shake), integers from `CalcRealPos`; **no clamp to the map, no smoothing**
  (`r4-effects-tick.md` 17; `formats.md` says "the engine's scroll always keeps the player at 320,240").
  `GroundBlock::SetPacket` and `SetDisplayObject` accept any scroll (negative columns count as 0).
* OpenSF before: `sf_cam_follow` clamped the camera into `[0, map - view]` and eased toward the target (12.0), from a
  float position rounded to nearest.

## 2. Mouse picking uses hand-made boxes, the original tests sprite pixels -- DONE

**DONE (2026-12-10).** `find_hover` (`play_ui.c`) now tests the sprites it draws: `sf_actor_pick` (`blit.c`) is the
pick form of `SetDisplayObject` (`0x10006350`): any non-transparent bitmap pixel (index 0 is transparent; the
palette, opacity and scale are not looked at; shadows are not tested; a pattern with an empty build rect is
skipped) of any body layer inside the Click Range box (`h` = 0, 12, 16, 24, 48, edges included, from the exe's table
at `0x4165d0`). The ranking is the exe's: priority slot of the kind first, then the world-space distance between
the object and the point under the cursor, nearest wins (`0x4165d0` sorts each priority round farthest first and
the consumers walk from the end). The companion (`partner_under`) and the CCHECK pointer (`game_set_pointer`) use
the same test; hover tags and Check Targets read the same answer. Test and renders: `--test-pick`, `--crop-at
enemy`, `--crop-range` (formats.md "The mouse pick"). **Open:** equal truncated distances (OpenSF: first found wins);
CCHECK's own rule among scenery (lowest on screen) is kept; the status-bit-31 mask for enemies (see formats.md).

* Original: `OBJECTBLOCK::SetDisplayObject` pick form (`0x10006350`, called by the click handler `0x4165d0`) puts
  into a list every object (map objects and the frame's dynamic objects, one entry per id unless asked otherwise)
  that has a **non-transparent pattern pixel** inside the Click Range box around the cursor (1, 4 and 8 bpp part
  bitmaps, `CheckDisplayObject` `0x100050f0` for one point); the list is then ordered by the kind priorities and
  the distance (`0x4165d0`).
* OpenSF before: fixed rectangles around each actor's feet (items +-18 x -24..+14, enemies +-26 x -58..+10, NPCs
  +-24, scenery +-32 ...) widened by `PICK[range] - 16`, ranked by a screen distance to a guessed body centre.

## 3. Ground-item palettes of `Character/ITEM/*/Animation.Caf` -- DONE

**DONE (2026-12-10).** `sf_draw_caf_frame_fx` (`blit.c`) uses `trailer2 * animation + priority` when trailer 1 is non-zero (out of range: nothing drawn). Confirmed on the exe side: the world-item states `0x45d620`, `0x45d710`, `0x45d850` and the enemy states call `CHARANIMBLOCK::SetObject` (the DLL's only creation path for animated objects). Measured on all 8 files: the palette is in range for every cell, and differs from the pattern's default in 264 of 271 ITEM sprite cells (OPTION 11000031: palette 0 = default). Render: eight dropped items (`CREATEITEM`) before/after, brightened 3x because the scene is dark. **Open:** the exe's world-item states pass animation 0 and a facing field, which is the scenario-object class; which class draws a *dropped* item and with what animation was not found, so OpenSF keeps `ground_pat` as the animation.

* Original: `CHARANIMBLOCK::SetObject` (`0x10001e50`) gives each layer object the palette
  `trailer2 * animation + bucket` when the `.Caf`'s first trailer int is non-zero, else -1. Eight shipped files have
  the trailer `(1, 2)` or `(1, 1)`: `Character/ITEM/00000000..00000006` and `Character/OPTION/11000031`.
* OpenSF: `sf_caf_parse` keeps the trailer (`src/core/caf.c:48-49`) but nothing reads `extra[]`; ground drops and the
  option draw with palette -1 (`blit.c:162-176`, `play_world.c:240-262`).
* Impact: possibly the wrong colours for dropped items (palette per animation = item look), if the exe's item
  drawing goes through `SetObject`; the exe's drop object was read later (formats.md "The dropped item"): the ground look goes through `SetObject` with the item tint.

## 4. Which actors are drawn: anchor +-200 px versus the sprite's build rect -- DONE

**DONE (2026-12-10).** `actor_in_view` (`blit.c`) tests each layer's cell pattern rect (lifted by the height, the shadow's not) against the view
with the strict right and bottom edges, like the map-object test. Synthetic check: an actor whose anchor is 250 px past the
view's right edge but whose build rect reaches into it: before nothing was drawn, now its 64 pixels are; five sample scenarios render
identically. *Not reproduced:* the queue membership of a layer whose `vis[i] != 1` is OpenSF's `layer_mask`; the clip of the **player's own**
box that `0x4032c0` meets is unchanged.

* Original: each layer is queued only if `CheckClip` passes: the pattern's build rect (and the shadow pattern's)
  placed at the object's pixel position, lifted by its height, must overlap the view (`0x100055e0`); the same test
  with the strict right and bottom edges selects map objects (`0x10005a00`).
* OpenSF: actors are dropped when their **anchor** is more than 200 px outside the view (`blit.c:405-408`); map
  objects use their build rect (`blit.c:371-380`).
* Impact: an actor whose sprite is wider or taller than 200 px from its anchor (large spell effects, big
  bosses) pops in or out at the view edge in OpenSF while the original still shows part of it; because the sort is
  topological, the set of queued objects also changes the order of its neighbours slightly at the edge.

## 5. Sort tie-break between actors and map objects -- DONE

**DONE (2026-12-10).** `obj_cmp_initial` (`blit.c`) now puts a map object before an actor on an exact key tie (map objects keep map
order, actors keep the higher-slot-first order). Checked with a synthetic scene (one map object and one actor on the same
key): before, the object was drawn over the actor; now the actor is on top. The five sample scenarios render identically (ties
are rare). The order among actors on a tie is still OpenSF's (the engine's creation order was not traced).

* Original: the pre-order is built by `InsertSort` (`0x10006a40`): a new cell goes **after** every cell with the
  same class and the same key, and the frame queues the map objects first, then the dynamic list. So on an exact key
  tie a map object is earlier (drawn behind) and an actor later (in front), and `SortDisplayObject` keeps that order
  when neither blocks the other.
* OpenSF: `obj_cmp_initial` breaks the tie by id (`blit.c:247`); actor ids are negative, so on a tie the **actor
  comes first** (behind the object).
* Impact: rare (the key `((x + l) + (y + t)) * 10 / 100` has 10-unit bins, so ties are not uncommon, but they only
  matter when the two rects neither overlap nor block): an actor drawn behind an object it should cover. The order
  among actors on a tie also differs (original: block order, newest first because `SetObject` inserts at the head;
  OpenSF: higher slot first); the exe's creation order was not traced.

## 6. Map loading is lenient where the original aborts, and counts `.Lst` lines differently

* Original: `ReadUpdList` (`0x10002c90`) numbers a pattern by the **index of its token**, counts entries by LF
  (so a last line without LF is never loaded, blank lines do not take a slot), and a pattern file that fails to load
  shows a message box and **fails the whole map**; `ReadMapFile` fails the whole map when any announced layer
  (`.Obl`, `.Gnd`) fails (`0x10002790`); `.Gnd` needs both blocks, and its LZ output size is not checked.
* OpenSF: `load_lst` numbers by line and counts an unterminated last line (`src/core/map.c:11-47`); a missing
  pattern file only logs and leaves the slot empty (`map.c:36-40`); a missing `.Obl`/`.Gnd` just leaves the layer
  off (`map.c:74`, `:79`); `sf_gnd_parse` refuses `w`/`h` of 0 or above 4096 and wants an exact LZ size
  (`gnd.c:81`, `:84`), tolerates a missing judge block (`gnd.c:96-104`).
* Impact: none on the shipped data (all 165 `.Lst` end in LF, have no blank line; all maps parse). Only modified or
  damaged data behaves differently: the original refuses to enter the map, OpenSF enters it with holes.

## 7. `.Obl` pattern index is signed in OpenSF, unsigned in the original

* Original: the record's pattern is read as 16 bits into a zero-initialised 32-bit field (`0x100060d0`), so
  0xFFFF is pattern 65535 (a missing pattern, nothing drawn).
* OpenSF reads an `int16_t` (`src/core/obl.c:74`) and tests `pattern >= 0` (`blit.c:371`, `:386`).
* Impact: none on the shipped data (no `.Obl` object has a negative pattern; 381 have slot -1, which both treat as
  invisible). Mentioned because a pattern of 32768..65535 would differ.

## 8. Frame wrap of looping animations -- DONE

**DONE (2026-12-10).** `sf_caf_wrap_frame` (`blit.c`, tested on all 170 shipped `.Caf`: 1137 looping facings wrap, 1182 one-shot ones do not) is applied in `sf_draw_caf_frame_fx`, `actor_in_view` and `actor_frame_rect`. **Callers audited:** the world actors (`play_ui.c` 3394-3580) pass frames already wrapped (`% len`, `status & 1 ? raw % len`) or clamped at the last frame for one-shot animations (a hold the engine does not do; it belongs to the AI/walker rounds); `sfanim`, the title smoke, the compass, `play_ui.c:3630, 4072-4159` pass counters bounded by the chart. No shipped flow passes a frame past the count of a looping animation, so the renders are unchanged.

* Original: `SetObject`/`SetPacket` take `frame % frame_count` when the animation's status bit 0 is set and the
  facing's frame count is non-zero (`0x10001e50`, `0x10002260`); otherwise a frame past a layer's cells draws that
  layer as nothing (no clamp).
* OpenSF's `sf_draw_caf_frame_fx` does no wrap (`blit.c:146-151` skips layers with `frame >= ncells`); the wrap is
  whatever each caller does. The shipped files have frame count = longest layer in all 3149 non-empty facings, so a
  caller that wraps by the longest layer is equivalent; the callers were not audited.

## 9. Priority-bucket corner cases are not reproduced (no effect on shipped data)

* Original: two layers with the same priority in one frame draw as one (the later layer wins); a priority at or
  above the layer count draws nothing; drawing order is bucket `L-1` down to 0 (`0x10001e50`, `0x10002260`).
* OpenSF sorts by priority descending with ties kept in layer order (`blit.c:160-171`), so both layers would draw
  and an out-of-range priority would draw. In all 170 shipped `.Caf`, in all 76,841 frames, priorities are unique
  and in `0..L-1`, so the two agree on shipped data.

## 10. Smaller differences (no visible effect found)

* The original culls ground chips by the pattern's build rect against the screen clip and by chip columns/rows
  derived from the visible map rect (`0x100035c0`); OpenSF draws a one-chip margin around the view and clips at
  the surface (`blit.c:182-199`). Same pixels.
* Edge inclusivity of map-object culling (original: `build.left + px < clip.right` strict, `clip.left <=` last
  column) versus `blit.c:371-380`: at most an object that touches the view by one pixel.
* `RK_CheckSJIS` treats 0x80 and 0xfd..0xff as lead bytes; OpenSF has no Shift-JIS lead-byte walk of its own
  (names are copied as bytes). This cannot show: Shift-JIS trail bytes start at 0x40, so a trail byte is never
  mistaken for a newline or a control byte.

## Checked and equal (so nobody repeats the work)

* World <-> pixel: `CalcRealPos` truncation and `CalcWorldPos`'s "truncate then -1" (not a floor) are exactly
  `sf_obl_world_to_pixel` / `sf_obl_pixel_to_world` (`obl.c:12-23`); the sprite lift `trunc(height * 10 / 100)`
  equals `sf_obl_height_offset` (`obl.c:45-47`).
* Judge grid: `CalcGroundPos` is an exact floor; `sf_gnd_pixel_to_judge` (`gnd.c:44-50`) is too, and the size and
  origin formulas (`gnd.c:52-61`) are the original's (verified against the block size of all 165 shipped `.Gnd`).
  `15 * mag / 100` is the original's `GetBaseParam` with the screen's constructor defaults.
* `.Map` / `.Gnd` / `.Obl` layouts, the slot-base arithmetic (irrelevant to OpenSF because it keeps slots as
  `.Lst` indexes), `.Caf` layout and the trailer; the RCLIB-L decoder (`lz.c:26-55`) matches `0x10004960`
  (ring 0xFEE, token layout, length `(b1 & 15) + 3`); the 17-byte minimum and the unused packed-size field are the
  only extras.
* Sorting: pre-order key, class order 3, 2, 1, 0, the blocking rule and the "first unblocked candidate" pick
  (`blit.c:237-345`) are the original's `InsertSort` + `SortDisplayObject`; the four passes (underlay shadows,
  underlay objects, shadows, objects) are the exe's `SetPacket` masks `0xe, 0xe, 1, 1`.
* Shadow strength: original 500 when the shadow flag is 1, else 1000, tint ignored, no lift; OpenSF's 1 bpp
  halving or black (`blit.c:56-57`) is the same look. Actor shadows ignore the actor's own fade in the original
  and OpenSF's shadow pass uses alpha 1000 (`blit.c:157-159` via `sf_draw_caf_frame_masked`): equal, because every
  shadow cell in the shipped `.Caf` has opacity 1000.
* Tint: layer tint times actor tint over 1000, per channel, truncating (`blit.c:172-176`).

## Audit 2026-12-10 (DLL pass)

DONE: 6 (a failing layer or pattern file fails the map, .Lst tokens indexed as the engine), 7 (unsigned .Obl pattern), 9 (priority buckets).
