# Handoff: area scenarios, round 9 (2026-12-14)

Branch `worktree-agent-a648acbd4fa5ef7ac` (off master, `merge-world2` merged in first).

## Goal
Raise the area scenarios (`tools/difftest/scenarios/area_<id>.in`) that diverged early against the original. Scores are
non-spark draws of the original's run at the same index (`sites.py --score`), all measured against the same stored
original runs in `$HOME/.cache/opensf-work/areas9/results`.

## Findings
- **No game bug behind the mid-run "+-1 spark glitch".** It came from the trace copier. The patched `rand()` (cave at
  0x472600) claims its record slot with `lock xadd` before it writes the record, and `tickrun.py` copied up to the claimed
  count, so a half-written record came out all zero and dropped off the logic thread. Every later original index was then
  one short. There was exactly one zero record at each glitch: 01000004 f148, 00010003 f387, 00010001 f488. A rebuild of
  the HP bar's 60 spark slots from the original's own trace (values from the LCG index, sites 0x40419e / 0x4041c7 /
  0x4041d4 / 0x404251 and 0x4043af.. for MP) fits frames 1..425 only with one draw put back where the zero record is.
  - Fixes: `tickrun.py` copies only records whose `_tiddata` word (written last) is set. `trace.load` keeps a zero record
    of older runs as its neighbour's draw.
- **0x4039f0 (bar sparks) confirmed** (catalog row now `verified`; formats.md "Round 5b re-measured"):
  - Each bar has 2 x GetFramePerSecond slots.
  - A free slot draws the start roll, then speed and offset on a 1.
  - A live slot draws its y roll while `n*n*speed/200 < width - 3`.
  - The width is the HP *target* (+0x1a4 * 206 / +0x1a0), not the eased width.
- **The original runs ~3 s past `end`** (`run_original.sh` sleeps 3 s for a Save and Exit, 90..120 frames). Every
  area's "total" counted those frames, which OpenSF never ran. The new `OSF_END_EXTRA=MS` (run_osf.sh, sfplay env
  `OPENSF_REPLAY_END_EXTRA`, harness only) keeps OpenSF running as long. I used 4500 for the areas. Opt-in, so the other
  agents' scenario numbers do not change.
- **sites.py** now also treats `bar_sparks` as a HUD spark. In this build it is a tail call out of `bar_step`, and 64
  sparks a tick were being counted as non-spark draws.
- **00000006 (shop town):** merge-world2's INITTRADE fix closes it completely.

## Scores (same original runs; before = today's baseline, after = this branch with OSF_END_EXTRA=4500)
| area | before | after |
|---|---|---|
| 00000006 | 0/18179 | 18179/18179 |
| 01000002 | 97/1480 | 118/1480 (walker) |
| 01000004 | 4133/12163 | 12163/12163 |
| 00010003 | 208/472 | 472/472 |
| 00010001 | 522/916 | 916/916 |
| 00000001 | 788/898 | 898/898 |
| 00010000 | 478/550 | 550/550 |
| 01000001 | 495/561 | 561/561 |
| 01020000 | 1826/2055 | 2055/2055 |
| 00010002 | 1356/1585 | 1585/1585 |
| 00010004 | 205/234 | 234/234 |
| 00000000 | 26/30 | 30/30 |

The other area runs are also complete: 00000003 1468/1468, 00000004 1444/1444, 00000005 650/650, 00010005 1368/1368,
01000003 718/718, 01020001 908/908.

## Ends on the walker
- **01000002**, frame 6, draw #118. From frame 1, after the same walker goal draws (0x4545d5 / 0x4545eb), enemy 47 (OpenSF
  slot 42, near 86719,24163) wanders +14 x a tick in the original and -14 in OpenSF. OpenSF's approach then starts a
  choose (0x45cc2b) early. Left to the walker agent.

## Still open
- 01000002 (walker, above).
- The area scenarios test standing still only. Chests, breakables, the automap, darkness and walking into traps are not
  exercised.
- The original runs stored before this fix still have their zero records. They are repaired on load, but a lost record
  whose neighbours are both non-spark draws is guessed as the earlier neighbour's caller.

## Resume
`export DIFFTEST_WORK=$HOME/.cache/opensf-work/areas9 DIFFTEST_DISPLAY_BASE=1000`; then
`OSF_END_EXTRA=4500 tools/difftest/compare.sh tools/difftest/scenarios/area_X.in --only osf` and
`python3 -I tools/difftest/sites.py $DIFFTEST_WORK/results/area_X build/sfplay --seq`.
