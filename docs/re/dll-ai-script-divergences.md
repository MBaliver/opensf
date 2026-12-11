# Where OpenSF differs from the original: Control.aid and Scenario.Scs (AICONTROL and SCRIPT DLLs plus their exe callers)

Sorted by impact on play, highest first. Each entry: the function (DLL or exe address), what the
original does, what OpenSF does (file:line of this worktree, master 6375da3), and the impact. The
original's details are in `dll-ai-script.md` (section numbers in brackets). "Not checked" means
OpenSF's behaviour was not traced; "unverified" means the original's behaviour was not fully read.

## 1. DONE (see below) Only the first matching block runs; OpenSF ran every match (`STATUSBLOCK::Get(type, char)` 0x10006940; exe 0x4308c0, 0x430940, 0x4309a0, 0x430a40, 0x4309f0) [2.3]

* Original: `[CHECK]`/`[CHECKNET]`, `[TALKEND]`, `[RECVNETFLAG]`, `[ENEMYDEAD]` and `[ROUTIN n]` are
  found with `Get(type, character)`, which returns the first status node in file order; its
  sentence runs once. A later block with the same header is dead code.
* OpenSF: `sf_scr_run` (src/core/scr.c:375-387) loops over **all** status entries with that type
  and target and runs each; `run_routin` (scr.c:99-105) is correct (first match only);
  `[ENEMYDEAD]` (play_game.c:2435), `[TALKEND]` (scr.c:389-398, `sf_scr_talk_end` through `sf_scr_run`), `[CHECK]`
  (play_game.c:1687, 1702) all inherit the loop.
* DONE: `sf_scr_run` stops after the first match for types 0, 1, 2, 4, 6 (`first_only`, scr.c); `--test-script` checks `01020001`.
* Impact (before the fix): **visible in a shipped map**. `Scenario/01020001` has `[CHECKNET 10040001]` twice
  (sentences 73 and 98). The original opens the chest object `10040000` (sets its SHOW and MEAN
  to 1, the closed chest 10040001's to 0, plays the sound clip held in `TEMP1000064`, calls `ROUTIN 11018`). OpenSF runs
  both, so it also opens the second chest `10040010`, plays the sound twice and runs routine
  11018 twice. Fix: in `sf_scr_run` stop after the first match for types 0, 1, 2, 4, 6 (types
  3, 5, 7, 8 iterate all blocks in file order).

## 2. DONE: CCHECKc always read 0 (operand type 9; exe 0x4346b0 case 9) [3.4]

* Original: 1 when the runner is the local player's scenario, the character exists, the local
  player's `+0x3f8` sub-state `+8` is 1, the topmost hovered object of the screen's display list
  is that character and its box is within the player's reach (`+0x3f4`); else 0.
* OpenSF: `eval` queries `SF_SCR_Q_CHAR_CHECK` (src/core/scr.c:46) but `game_query`
  (src/platform/sdl3/play_game.c:863-948) has no case for it, so the `default` returns 0
  (play_game.c:944). `docs/formats.md:529` still says "(not studied)".
* DONE: `game_query` answers `SF_SCR_Q_CHAR_CHECK` from `game_set_pointer` (play_game.c; called each frame next to
  `find_hover` in sfplay.c): left button held, topmost mean object under the cursor is `c`, gap to the player's 160 x 160
  box at most 159. All 27 operands traced with `--crop-ops H<id>`: each is one hold-to-use lever (formats.md "Hold-to-use
  levers"). **Entry corrected**: the `+0x3f8` `+8` field is the held left button, not "the item window is up"
  (r1-player-items.md and dll-ai-script.md fixed). The pick list is the game object's `+0xa758`, rebuilt each tick by `0x4165d0` (confirmed; formats.md "Hold-to-use levers").
* Impact (before the fix): high where used. 27 operands in 11 scenarios (`00000004`, `00010000`, `00010001`,
  `00010003`, `01020000`, `01020001`, `01030000`, `01030001`, `01040000`, `01040001`,
  `01050000`), all on `10041000..10041003`, all read by an `[EXECFUNCTION]` every tick; every
  branch that needs the value 1 is unreachable. What exactly each branch does was not traced
  (the `00010001` one sits behind `PLAYMODE` and TEMP gates); it is some click-driven
  interaction with those four objects.

## 3. DONE: `[ONJUDGE]` used the player's centre, with an arrival latch; the original uses box overlap every tick (`0x4305d0`, `0x414350`) [2.3]

* Original: for the local player's scenario, every `[ONJUDGE c]` block whose character exists runs
  on **every** tick in which the character's box (position + rect) overlaps the player's box
  (closed intervals on both axes). The player's box is the 160 x 160 box (-80, -80, 79, 79) used
  for distances (unverified that it is the same field, `+0x2e8`, but the AI code uses it for
  both).
* OpenSF: `game_script_tick` (play_game.c:5261-5276, loop 5268-5274) tests a single point, the player's centre
  (`zone_contains`, play_game.c:1691-1694: `x >= o->x + rect[0] && x <= o->x + rect[2]`, same for
  y), and keeps `zone_muted` (play_world.c:935, play_game.c:5272-5273): a zone that contains the
  arrival point is muted until the player leaves it once; zones entered later fire every tick like
  the original. Only Mct objects can be judged (all 118 shipped `[ONJUDGE]` are on objects).
* DONE: `sf_scr_run_onjudge` (scr.c) walks the status list in file order and runs each `[ONJUDGE c]` whose character
  `judge_hit` (play_game.c) finds as an Mct object that `zone_contains` (the player's `PLAYER_RECT` box overlapping the
  rect, closed intervals) touches, every tick; `zone_muted` and the `warp_pending` break are gone (a CHANGESCENARIO
  leaves the later blocks of the tick running, as in the original). `--test-script` checks the boundaries (921 / 920) and
  the no-latch repeat. Not changed: `game_update_scripts` still stops its catch-up loop on `warp_pending` (the clock).
* Impact (before the fix): medium. Every warp, event and door zone triggers when the player's box touches the
  rect, i.e. up to 80 units earlier (79 on the max side) than in OpenSF, where the centre must be
  inside; gates and one-step triggers feel late and a thin zone (narrower than 160) can be
  skipped over. The arrival latch has no counterpart in the original (it never skips a tick). Also
  `warp_pending` breaks the loop (5270); the original keeps running later `[ONJUDGE]` blocks of the
  same tick after a `CHANGESCENARIO` (it only sets the pending-warp fields).

## 4. DONE: AI chooser: candidates are walked in reverse file order (exe 0x45c9f0) [1.5]

* Original: each passing entry is `Insert`ed at index 0 of a scratch event, so the candidate list
  is the **reverse** of the file order; `rand() % sum` is then walked cumulatively over it.
* OpenSF: `choose` (src/core/aid.c:152-185) keeps file order (`pick[n++]`) and walks forward from
  the first.
* DONE (aid.c `choose`): walks the candidates from the last listed to the first, sums the raw weights; `--test-script`
  checks rolls 10/49/50/149 of 150. Entry 7 is done by the same change.
* Impact (before): low for the odds (identical distribution), but a given roll selects a different entry:
  with weights 100/50 listed A then B, roll 10 picks A in OpenSF and B in the original. No
  frame-for-frame replay of the original's fights can match.

## 5. DONE: AI distance conditions ignored the companion and other player slots (exe 0x459500) [1.5]

* Original: "use distance" asks for the nearest living player of the four slots inside
  `[min, max]` (edge-to-edge box distance) and, only if none qualifies, the companion
  (`16000000 + n`, visible, alive, not "out"). The entry passes if either is found.
* OpenSF: `enemy_ai` passes one number, the gap to the local player
  (play_game.c:2185, `sf_ai_gap(... px, py, PLAYER_RECT)`; the other `sf_ai_gap` at 2164 is the blow target), to `sf_ai_think`
  (play_game.c:2289); `applies` (aid.c:142-150) fails the condition when that gap is outside the
  range. The companion is not considered.
* DONE: `sf_ai_think` takes `cgap`, the gap to a targetable companion (`partner_targetable`: out, HP > 0, not INACTIVE;
  `SF_PT_RECT`); `applies` passes the distance condition when either gap is in range. Other player slots: single
  player has only slot 0. `--test-script` checks it.
* Impact (before): medium in fights with a companion out: an enemy whose entry needs "a target between 300
  and 900 away" (archers, spell casters) keeps to the wait/approach entries while the companion is
  in the window and the player is not, where the original attacks the companion at once. No
  effect with no companion.

## 6. DONE: AI actions were filtered by what the stat block offers (exe 0x459340) [1.5]

* Original: no filter. The action starter for action 2..4 / 5..7 sets the state `slot + 1` /
  `slot + 4` whether or not the enemy has that attack or spell (the state code reads the animation
  chart and range of the slot).
* OpenSF: `allowed` (play_game.c:2278-2285) removes melee entries whose attack power is not above
  0 and spell entries whose spell id is -1 or whose look has no shape or is self, so those
  entries are skipped as if absent.
* DONE: `allowed` is gone from `sf_ai_think` and `enemy_ai`. `--test-script` surveyed every enemy of the 36 scenarios
  (1794) against Control.aid: none has an entry on a melee slot without attack power, a spell slot without a spell or
  a spell without a shape; the file's actions are 0..7, 9 and 10 only. Forcing the cases anyway (temporary hack, slot 4
  with attack 0 and spell -1, 383 starts, ASan/UBSan) ran clean: the blow rolls as usual, a spell with no shape makes
  no object (`game_cast` returns), a missing animation falls back to the default. Action 8 or an unknown number is
  now chosen like the original does and freezes the AI until a flinch (the original's `0x45c5e0` raises no event).
* Impact (before): unverified. The shipped stat blocks and lists were not cross-checked for a list that
  names a slot the enemy lacks; where one exists the original would play that attack and OpenSF
  would pick another entry.

## 7. DONE (with 4): Weight sum 0 chooses the last candidate in the original, nothing in OpenSF (exe 0x45c9f0) [1.5]

* Original: roll = -1 and the cumulative test is true on the first (reverse order) candidate.
* OpenSF: `choose` returns NULL when `total <= 0` (aid.c:173).
* Impact: none on the shipped file (no entry has weight 0); matters for modded lists only.

## 8. DONE: Control.aid loader: strict where the original is lax, and a different failure mode (`ReadFile` 0x10001600) [1.3]

* Original: reads only the first 12 bytes of the magic ("RKC_AIDATA v"), atoi of the next three;
  does not check `nevents` (an event number >= 18 is read as nothing and desynchronises); no
  limit on counts; name into a 1024-byte buffer; ignores trailing bytes; on a short read keeps the
  partial chain. The exe ignores the result.
* OpenSF: `sf_aid_parse` (aid.c:19-70) demands three digits (rejects `RKC_AIDATA vXYZ`), exactly
  18 events (aid.c:35), at most 4096 lists and 256 entries per event, truncates names to
  `SF_AID_NAME_LEN`, and rejects the whole file on trailing bytes (aid.c:69) or any short read;
  play_world.c:123-124 then runs "the fallback behaviour" for every enemy.
* DONE: `sf_aid_parse` compares 12 bytes, takes the version as an atoi, reads events 0..17 only (events past 17 read
  nothing, as the original), no caps (it grows with the file), ignores trailing bytes, keeps the lists of a short
  read (`truncated`); only a name of 1024+ bytes (stack overrun in the original) ends the read. The fallback
  behaviour is now only for a missing file or a wrong header. `--test-script` runs every prefix of the shipped file
  and wild counts under ASan/UBSan. Not changed: an enemy whose list name is absent still gets the fallback where
  the original's would never think (no shipped enemy lacks its list).
* Impact (before): none on the shipped file. A damaged or extended file behaved differently (OpenSF
  fell back to a fixed behaviour; the original keeps a partial list, or none, and enemies
  with a missing list never think).

## 9. DONE: Script variables and `GETRANDAM` used their own generator (exe 0x430f80 case 0x27; scr.c:74-79)

* Original: `lo + rand() % (hi - lo + 1)` with the C runtime `rand` (no `srand` anywhere in the
  exe, so the stream of the logic thread starts from seed 1). `hi < lo` divides by zero or takes
  a negative modulus.
* OpenSF: `rand_between` (scr.c:74-79) advances a private LCG (`1664525`, `1013904223`) seeded
  from the game rng (play_world.c:924-925), uses `(rng >> 8) % span`, and returns `lo` when the
  span is not positive.
* DONE: `sf_scr_host.rand` (scr.h) is set to `game_script_rand` (`sf_loot_rand` on the game's `loot_rng`);
  `rand_between` computes `lo + draw % span` in 32-bit ints and keeps the same CRT generator as its own stream when
  the host has none. A zero span (a crash in the original) gives `lo`. `--test-script` checks the draw count.
  The original has one global stream shared with the AI and combat; OpenSF's stay separate (`crng`, `loot_rng`).
* Impact (before): low. Same range and uniform spread; not the same sequence. Scripted random outcomes
  (random chest tables through `GETRANDAM`, random spawns) differ run to run in both.

## 10. DONE (kept as safety nets): Script step and depth limits (exe 0x430ab0) [2.3]

* Original: none. A sentence runs to the end; recursion through `ROUTIN` or `IF` has no cap
  (a self-calling routine would overflow the stack).
* OpenSF: `MAX_DEPTH 64` and `MAX_STEPS 200000` per run abort the run (scr.c:8-9, checks at 112 and 324).
* DONE: proved by `--test-script`: over all 36 scripts the call graph (IF bodies, ROUTIN with a variable operand taken
  as any routine) has no cycle; the worst case is 243 commands in one run (`00000000`) against the 200000 cap and 7 nested
  sentences against 64. The caps stay, documented in scr.c as safety nets that no shipped script can reach.

## 11. Script clock catch-up (exe 0x41e4f0; `RKC_DBFCONTROL`) (see r4-divergences 3)

* Original: one logic tick per 33 ms, no catch-up; every `[EXECFUNCTION]` runs once per tick.
* OpenSF: `game_update_scripts` (play_game.c:5279-5290) runs up to 4 script ticks per frame from a
  `0.033f` accumulator and drops anything above 1 s.
* Impact: low at 60 Hz; on a slow machine OpenSF's scripts run faster than the game would have
  (up to 4 ticks per frame) where the original would slow down.

## 12. DONE: Scs loader limits (`ReadBinary` 0x10005590) [2.2]

* Original: checks 12 magic bytes, no validation of counts or indices.
* OpenSF: `sf_scs_parse` (src/core/scs.c:23-109) requires `ScenaScriptV000` (15 bytes), at most
  100000 flags and statuses, 200000 sentences, 10000 commands per sentence, 1000 operands per
  command, strings up to 65536 bytes, and rejects any short read.
* DONE: `sf_scs_parse` compares 12 bytes, has no count caps (each count is bounded by the bytes left), keeps what a
  short file held (`truncated`); sfinfo reports TRUNCATED. `--test-script` runs every prefix and wild counts under
  ASan/UBSan; sfinfo output over the 36 shipped files is byte-identical to before.
* Impact (before): none for shipped files. Other `ScenaScriptVnnn` versions are rejected by OpenSF and
  accepted by the original.

## 14. DONE (found while reading 0x4346b0): operand reads that find nothing give -1, OpenSF gave 0

* Original: the operand reader (`0x4346b0`, `r1-player-items.md` section 2 said 0, wrongly) returns -1 for a TEMP or NET id
  not in the script's lists, an `ELIV` of an enemy the map lacks, a `CPOSX`/`CPOSY` of a missing character and an
  unknown operand type (`0x4348d2`: `or eax, -1`).
* DONE: `eval` (scr.c) returns -1 in those cases; the host answers `SF_SCR_NO_VALUE` for a missing character position.
  `--test-script` surveys the shipped scripts: 0 undeclared TEMP, 10 undeclared NET (`NET110053000` in `01030001` and
  `01050001`, `NET110010016` / `19` in `01030000`: the SHOW flag of an object the map lacks), 0 ELIV without an enemy, 124
  CPOS of missing characters (`CPOSX10058000..4` in `01050000`, others in `00000001`, `01030000`,
  `00010000`...: the scripts spell 58000 where the map has 5800, so the traps and sounds they place sit at (-1, -1),
  off the map, in the original; OpenSF put them at (0, 0), also off the map).
* Impact: low (positions of effects that were never on screen); the reads are now the original's.

## 13. Smaller points

* **`ROUTINNET`**: original does nothing offline and sends a packet to the host in network mode
  2 (`0x419050`); OpenSF runs the routine locally when PLAYMODE is 2 (scr.c:189-195). No effect in
  single player.
* **Missing `TALK` message**: OpenSF drops the whole `TALK` when the message id is absent
  (scr.c:149); original behaviour on a missing message was not traced.
* **`MAX_` caps on `CHECKENEMYLIVE` ranges**: OpenSF scans at most 4096 ids (scr.c:238-250); the
  original has no cap (the table is searched per id).
* **Docs**: `docs/formats.md` still lists the three trailing `Control.aid` params, action 8 and
  the cell bits 0x400/0x800/0x1000 as unknown or unreproduced (lines 1065-1067); all four are
  settled (`dll-ai-script.md` 1.5) and already implemented. `r2-enemies-objects.md` says a zero
  weight sum chooses nothing (see 7) and does not mention the reversed candidate order (see 4).
  `docs/formats.md:1403` says AICONTROL "evaluates" lists: it only stores and serves them.

## Agreements worth recording

* `IF` operators 0..3, body result propagation, division and remainder by zero as no-ops,
  writes to unknown TEMP/NET ids as no-ops, reads of missing TEMP/NET ids as 0 (scr.c:34-69).
* The event/action state machine (`sf_ai_think`, aid.c:183-232) raises the same events 0..17,
  with the same fallback to event 0 for events 1..10, 16 and 17.
* Condition tests: HP percent with integer division, inclusive bounds, -1 = open; priority
  filter "higher clears, lower after still joins".
* Cell bits 0x400/0x800/0x1000 (sound slots) and params 6, 7, 8 are implemented.
