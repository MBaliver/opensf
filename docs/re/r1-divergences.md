# RE round 1: where OpenSF differs from the original (0x430000..0x44ffff)

> Already fixed on master after this list was written: **1. Consumables** (`fe37d2e`, `sf_drug_apply`) and **9. Base regeneration** (`6227b68`: the invented +1/+1 every 1.5 s is gone; only the original's 0x44f2f0 percent regeneration remains).

Sorted by impact on play. "Checked" means both sides were read; "open" means
the original is understood but OpenSF's side or the original's remaining
callee was not fully traced. Most of the player's combat states, the cast
states, the stat derivation, the regeneration accumulators, the affinity
compass, the save container and the script operand rules were compared and
match (see the end), so this list is short.

## 1. Consumables (0x44a240) - HIGH, checked

Original: a consumable has eight effect fields (tail: HP, MP, HP %, MP %,
companion HP, companion HP %, alignment pole, distance). Using it:
`HP += HP * (100 + hb) / 100 + (HP% * maxHP / 100) * (100 + hb) / 100`,
the same for MP with `mb`, the companion's HP and HP %, then the alignment
move. `hb` / `mb` are the sums of options 22 / 23 of the worn items.
Nothing is used when HP, MP, companion HP and the alignment point all stay
the same (the item is kept); otherwise sound 0x10 plays.

OpenSF: `src/platform/sdl3/play_ui.c:1224` (`use_consumable`) reads only
`effect_type == 1` as "HP by `effect_value`, default 25 when 0", capped at
max HP, sound 0x38; any other consumable only does the alignment move
(sound 0x10). No MP restore, no percent heals, no companion heal, no
potion-boost options, no "full already" refusal (a potion is drunk at full
HP), wrong sound.

Impact: mana potions do nothing, every percentage potion and any potion with
a companion part is wrong, and a potion used at full health is wasted. This
is the most visible difference in the range.

## 2. Picking items up (0x449ef0) - MEDIUM-HIGH, checked - DONE (`game_pickup`; `--crop-ops v/x/h`; docs/formats.md "Picking up a ground drop")

Original: the drop is taken by kind. Gold merges into the backpack's piles
(up to 10000 each). A landmine (4/1) is consumed and raises the carried
mines (`+0x328`) while below the max (`+0x2c0`). A consumable whose tail has the
"belt" flag goes to the belt (4 x 2) first. Everything else goes to the first
free backpack spot with sound 0x30. A special-list item goes to its fixed
cell in its list (a second one of a kind is refused). With the item window
open, the clicked item goes to the hand and nothing is auto-placed. When
nothing fits, the drop stays on the ground.

OpenSF: `src/platform/sdl3/play_game.c:1534` (`game_pickup`) merges gold,
otherwise calls `inv_add` (play_game.c:205): the first free backpack spot,
a special-list item to its cell and a duplicate "taken and not kept".
The pickup sound is 0x37 (sfplay.c:2402). No mine counter (a dropped mine
becomes a backpack item), no belt-first placement, a duplicate special item is
silently consumed, the item window being open is not considered.

Impact: potions never reach the belt on pickup; mines fill the backpack; wrong
sound.

## 3. HEALLIFE and a knocked-out companion (0x430f80 op 7) - MEDIUM, checked - DONE (the original's only revival is the respawn countdown, 900 / 600 ticks, `+0x15c`; `--crop-ops l0/l1/l2`)

Original: sets the player's HP to max, and sets the companion's HP to max
only when it is above 0. A knocked-out companion is not revived by it.
OpenSF: `src/platform/sdl3/play_game.c:1363` brings a downed companion back
(`partner_setup`, HP = max).
Impact: a healer in a town revives a companion the original would leave
down. Either this is wrong or the original has another revival path in
0x45xxxx; check against the companion's KO code before changing.

## 4. MESSAGEBOX / MESSAGEBOXVALUE (0x430f80 ops 26, 27) - MEDIUM, checked - DONE (`game_label`, `draw` of `labels` in play_ui.c; `--crop-cmd MESSAGEBOX...`). Correction found on re-reading: MESSAGEBOXVALUE is centred (x minus `6 * digits / 2`), not left aligned; the shadow is (+1, +1) of the coloured text

Original (MESSAGEBOX): the text is used as stored (no SETMSGDEFINE format),
each line 6 px per single-byte character (12 per double-byte), 12 px high;
the label is anchored with its bottom at the character's screen position +
(x, y) and grows upward by lines; centred on the widest line; a black box
with 3 px padding at opacity `opacity * 500 / 1000` is drawn behind;
the text is drawn black at (+1, +1) and in colour at (0, 0), both with the
opacity. MESSAGEBOXVALUE: the number only, centred at (x, y - 12) [the entry said left aligned: wrong],
black shadow at (x + 1, y - 11), always opacity 1000. Both only for the local
scenario; for a character index below 4 the position is that player's.
OpenSF: `src/platform/sdl3/play_game.c:1059` (`game_label`) and
`src/platform/sdl3/play_ui.c:3286` apply `sf_scr_format` (play_game.c:1292),
centre every text, put its top at (x, y), have no backing box and "dim"
colours instead of using opacity.
Impact: floating labels sit lower, have no box and may show `%d` values that
the original shows literally. Visible wherever a script prints a label.

## 5. CREATEITEM of gold (0x430f80 op 10) - LOW-MEDIUM, checked - DONE (`game_command`; `--crop-cmd CREATEITEM,4,0,x,y,lo,hi` lists the piles). Detail added: the angle step is the double 0.3141592, not pi / 10

Original: amount `lo + rand() % (hi - lo + 1)` is split into piles of
at most 10000; pile k is placed at angle `k * pi / 10` and radius 200 from
the point (the first at angle 0). OpenSF: `src/platform/sdl3/play_game.c:1410`
drops one pile with the whole amount at the exact point (and uses its own
LCG instead of the C `rand`).
Impact: only with amounts above 10000 (the original shows several piles,
OpenSF one oversized pile, which also breaks the 10000 per pile rule).

## 6. CHECKITEMEXIST and DELETEITEM sets (ops 58, 59) - LOW, checked - DONE (`game_script_find_item`; `--crop-ops c/f`)

Original: both look at the four special lists, the backpack and the nine
worn slots (not the alternate weapon and shield, not the belt, warehouse or
storage tabs); DELETEITEM may delete a worn item, taking the first match in
that order. OpenSF: `play_game.c:842` (CHECKITEMEXIST) looks at every worn slot
including the alternate set and at every bag entry of lists below
`STORE_LIST0` (the belt included); DELETEITEM (play_game.c:1441) removes the
first bag entry only, never a worn item.
Impact: quest items in the belt or alternate slots count in OpenSF only.

## 7. GETPARTNERLIFE when the companion is down (op 63) - LOW, checked - DONE (`SF_SCR_NO_VALUE`; `--crop-ops n63`)

Original: reports `(-1, -1)` when the companion's HP is below 1.
OpenSF: `play_game.c:840` returns 0 for an inactive companion and the HP
(possibly 0) otherwise. Scripts that test `= -1` behave differently.

## 8. Loading recomputes the base stats (0x44cac0) - LOW, checked - DONE (`sf_pstat_rebuild_base`; `--crop-ops i0`; confirmed on the real save: all twelve match; the list's stat 18 detail is right)

Original: after reading a save, twelve base stats (attack speed, walking
speed, HP max, MP max, strength, attack, defense, hit, evasion, magic
attack, magic defense, magic hit) are rebuilt from the class history and
the growth tables; the saved values of those are discarded; row 12 of the
growth table is added to stat 14 (evasion) and stat 18 is not touched.
OpenSF: `src/core/ssv.c` / `pstat.c` trust the saved header.
Impact: none with unmodified saves and the shipped tables (rows 10 and 12 are
equal in tables 900..907). Edited saves and mods that change the tables
behave differently.

## 9. Base HP and MP regeneration - DONE (settled 2026-12-11: the original has none besides 0x44f2f0)

OpenSF adds 1 HP and 1 MP every 1.5 s (`src/platform/sdl3/sfplay.c:3023`).
The percent regeneration in 0x44f2f0 is reproduced exactly. Checked: 0x451eb0
only sends the player's position to the network (0x452160 / 0x452060 and the
0x452f30 / 0x452e00 senders) and 0x4506b0 only places the chat line's balloon
above the player's screen object; neither touches HP or MP. The writers of
`+0x1a4` / `+0x1ac` in the whole exe are damage, potions (0x44a240), the
percent regeneration 0x44f2f0, the heal spell 0x43ca60, full restore on level
change / revive (0x440c20, 0x450080) and script ops. So there is no fixed base
regeneration in the original and the 1.5 s rule is an invention (already removed,
see the note at the top).

## 10. Equip restrictions in the item window - DONE (`slot_locked`; `--crop-ops L`). Finding: nothing in the executable writes the flags except the load; they are the saved weapon / shield set locks (c0, c4 weapon I, II; c8, cc shield I, II; 0x48d7bc the set in use). They block placing into and taking out of the set's weapon / shield slot. OpenSF's I / II button clicks, which set them, are now behind a switch, off by default

0x446320 refuses placing a weapon or a shield when a flag in the tables
0x48d7c0 / 0x48d7c8 (indexed by 0x48d7bc, cleared on load by 0x44cac0) is set.
Settled: they are the saved weapon / shield set locks (see the finding in the
heading); the only writers in the exe are the load 0x44cac0 and the new-game
reset, and the set swap 0x451930 reads them. They do not encode "the other hand
is busy".

## 11. Script commands with decoded shape only - DONE for the operand mapping (formats.md "Scenario effects and traps"; `--crop-ops T<attack>`). Correction found on re-reading: op 4 of CREATEOPTIONANGLE is not a count and op 8 alone is negative-to-8; the attack record fields are fully mapped (power 5, fixed-damage flag 9, stagger 10..12, spark 13). The two items left open were settled on 2026-12-11 (see the text)

CREATEOPTIONANGLE (op 30, 14 operands) and CREATEEFFECT (op 36) build an
attack or effect record through 0x42fdc0. The operand to field mapping is
decoded in formats.md ("Scenario effects and traps"). The two remaining items
are settled: the consumers of CREATEEFFECT's height and rectangle are only the
effect 20009 handler (formats.md); and the fixed-damage flag (record word 0x25,
byte `+0x94`) is read only by 0x412a40 (compare at 0x412a4b, which returns the
record's attack value unchanged), called from three places: the player's hit
routine 0x443cb0 (0x443d8b), the enemy hit routine 0x459690 (0x459742) and the
companion's hit routine 0x45f9f0 (0x45fa6a). So a fixed-damage record is
applied to the companion exactly as to the player and enemies: no roll, no
defense, no element multiplier.

## What matched (no entry needed)

Script operand rules and sorted flag tables, `IF`, arithmetic, `TALK` result
storage, the three window opcodes, `SETQUESTFLAG` once-only rule, `GETEXPERIENCE`
(gives experience, a level at most), `ENABLECLASSCHANGE`, `GETCLASS` mapping,
IDENTIFY and REPAIR slot sets, SETITEMDIRECT; the player stat derivation
(0x44ea60: clamps, Berserker rows, the four +10 % pairs); percent regeneration
with remainder accumulators every third tick (including the +5 items); MP cost
cut; the affinity compass (0x44fba0..0x44fe30); the Warrior chain and bare
hand states' frame rules; the cast states' objects and hit effects
(`sf_spell_hit_effect`); weapon wear 3 in 10 per blow; belt refill from the
backpack (`belt_use`); the gold box; the storage windows' rectangles; the item
window regions.
