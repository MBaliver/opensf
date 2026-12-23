# Handoff index

**Current state: [parity-2026-12-22.md](parity-2026-12-22.md).** The rest of this page is history, from the pause of 2026-12-11.

Work on OpenSF was paused with eight parallel agents stopped mid-round. This page says what is in
master, what waits on the agent branches, and how to pick each area up again.

## Master

Master is at the merge of multiplayer milestone 3. Every branch below was merged and checked: zero
warnings, ASan/UBSan clean, smoke scenarios rc 124, `--test-*` hooks pass, ctest passes, and the
reference scenarios in the fixed work dir still score fight 494, cast 319, inventory 220, pickup 363.
After the last merge (multiplayer) only a quick check was run (build, ctest, one scenario,
`--test-script`); run the full list below before relying on it.

Merged this session: bosses/companion round 1, Warrior/Hunter round 6, Magician spells 9..15,
items round 2, world round 5 (first half of the episodes), multiplayer milestone 3.

## Unmerged branches (one per area, each with its own handoff)

Each branch is `worktree-agent-<id>`, worktree `.claude/worktrees/agent-<id>`. Last commits are WIP.
Read the branch's handoff doc (`git show <branch>:docs/handoff/<file>`) before resuming.

| Area | Branch id | Handoff | Sandbox | State |
|---|---|---|---|---|
| Walk, bolts, warp (difftest round 6) | a2adeb19fe78a5624 | walk-bolt-warp.md | ~/.cache/opensf-work/walk6 | held-click re-aim and companion-not-blocking fixes; bolts roll no wear; needs a clean baseline re-run before merge |
| Enemy AI round 2 | af25a40f1607cc6d8 | enemy-ai-round2.md | ~/.cache/opensf-work/enemy7 | archers fixed (en_ranged 579/579), holes think (en_hole 1560/1560 before a logger edit); knockback unchecked; enc.py KeyError to fix |
| World, second half | a114089b00f2d6976 | world-second-half.md | ~/.cache/sfdd_a114 | Enemy Hole think, death drop keeps state, INITTRADE rolls; overlaps the merged world-first-half work, so merge carefully; re-run all 18 areas |
| Picture: title/menus/shop | ae39506640ae43251 | picture-menus.md | ~/.cache/opensf-work/picture6 | title and character select at 0.0 %; tooltip and name box fixes; harness can start from the title |
| Bosses/companion round 2 | ab334d2d93c2f6545 | bosses-companion-round2.md | ~/.cache/opensf-work/bosses2 | no src changes; 36 vs 32 damage was a harness mix-up; mksave `partner=` |
| Magician spells round 2 | ac7e3519e6934acca | spells-round2.md | ~/.cache/opensf-work/spells2 | spells 15..21 roll the ordinary stagger (only 0..14 always stagger); mage_cast4..9 written, not run |
| Warrior melee round 2 | a1015d40ae4a73369 | warrior2.md | ~/.cache/opensf-work/warrior2 | war_melee1 and war_dagger match fully; no code fixes yet |
| Items round 3 | a67592561bcc004d4 | items3.md | ~/.cache/opensf-work/items3 | notes only |

`~/.cache/opensf-work/enemy6` is an older sandbox from enemy AI round 1; it can be deleted.

## Look at first

1. **partner_fight dropped from 366 to 24 draws.** The first mismatch is the first step of a town
   NPC (Ostare) wandering. Suspect the items-round-2 merge (NPCs now tick before the companion).
   This is not confirmed: re-run it on master and on the commit before the items merge.
2. **The live seed moved.** The user's `Save/0000.Ssv` now sits in Remote Town (00000000:0). Field
   scenarios need a seed made with `build/sfsetscen SEED OUT 1 0`, or `DIFFTEST_SEED` pointing at
   one. The fixed reference work dir (scratchpad `dd2`) keeps its own seed and original results.
3. **The original varies from run to run.**
   - Its title loop draws 10 or 11 times; compare.sh tries several counts.
   - The HUD spark count jitters, so draw indices drift after about 150 frames.
   - Compare OpenSF only against the same original run, and judge with `sites.py --cnt`
     (per frame) after that drift.
4. **The most common first mismatch is an enemy sliding along a wall** (`sf_walk_move`
   wall-follow, 0x454930), plus the walker-goal pair 0x4545d5/0x4545eb arriving a few ticks late.

## Verify after a merge

```
cmake --build build && cmake --build /tmp/opensf-asan   # zero warnings
SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy:
  timeout 6 sfplay GAME 00000000|00000001|00010001|01000000       -> rc 124
  sfplay --crop f.png --crop-fight 30 GAME 00000001                -> rc 0
  sfplay --test-script | --test-input | --test-title GAME          -> ALL PASS
  sfplay --test-input-live GAME 00000001 ; --crop n.png --test-npc GAME 00000000
  sfplay --test-drug --save d.Ssv GAME ; --crop l.png --test-loot GAME  -> loot: ok
  sfplay --test-flow title|exit|warp ...                           -> no REWRITE DIFFERS
ctest (in build/)
DIFFTEST_WORK=<dd2> tools/difftest/compare.sh tools/difftest/scenarios/X.in --only osf
python3 tools/difftest/sites.py $DIFFTEST_WORK/results/X build/sfplay --score
```

GAME must be a sandbox copy, never the real install. Grep the logs for sanitizer reports.

## Rules that stay

- Never write to the real game folder; test copies need `Save/` and `SFlare.Cfg` copied, not linked.
- Never open a window on the desktop: offscreen SDL, and the original only in a private Xvfb.
- The network binds 127.0.0.1 or a private namespace only.
- Clean-room: no decompiler output, no game data, no saves, build dirs or `__pycache__` in the repo.
- Commit per milestone; never push.
