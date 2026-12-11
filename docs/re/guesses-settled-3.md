# Guesses settled, round 3 (2026-12-11)

Format: entry | address | old claim | confirmed fact | code changed. The detail is in the files named; the facts were rewritten in place there.

## docs/formats.md and the entries the last round flagged
| entry | address | old claim | confirmed | code |
|---|---|---|---|---|
| CCHECK pick list | 0x4165d0, game +0xa758 | fill/order not traced | the list is the game object's +0xa758, rebuilt every tick | n |
| mine blast defense | 0x42bd40, 0x412a40 | defense kind unconfirmed | record word 1 is 0, so physical defense | n |
| gold box lifetime | player +0x404; 0x441970, 0x441ab0, 0x440d00, 0x4530c0 | closing paths not traced | closes on Enter/answer, scenario reset/destroy, and when 0x4530c0 makes a balloon while the global text box is active | n |
| storage icons | strips 0x49, 0x4a, 0x4b+t, 0x55+t | not matched against the draw | confirmed, no CLOSE hover | n |
| trap jets | 0x42a300 | strike once or every tick open | every tick 5..30, strike-all | y (earlier round) |
| CREATEEFFECT | 0x430f80 op 36, handler 20009 | height/rect consumers unknown | only 20009 uses them; shipped scripts use only 20009 | n |
| spell hit default 0x13 | | OpenSF default sound | removed; the option record's sound only | y (earlier round) |
| common[3] | 0x4653a0, 0x465500 | "guess: group mask" | item mask +0x88 (already used) | n |
| F1-F4/F6-F9 | manual shortcut.html | guessed | F1-F8 spells, F9 plain attack | n |
| TALK speaker +0xe8 | 0x430f80 op 2, 0x4299e0 | open guess | the original adds +0xe8 of the speaker's body unchanged (enemy defense, player experience); all 211 shipped TALKs resolve to NPCs, so the stand-ins never run | n |
| world under the ESC window | 0x4274f0, 0x41e4f0, flag 0x48ce5c | OpenSF stops the world (wtick = 0) | the original does not: no gate; the flag only gates input and the hover tag | **y**: sfplay.c holds the world only under OpenSF's own Options / Key Bindings pages |
| dll-ai-script-divergences:38 | 0x4165d0 | pick list a guess | confirmed as above | n |

## docs/re files (three audit passes, about 85 entries)
Settled in place with addresses, no code change: r1-structs (+8, +0x2d4, +0x418, +0x15c respawn countdown, +0x1b4/+0x1b8, +0x454 owner key, +0x155c/60 level-up popup, +0x158c.., +0x15a4/a8, +0x15ec, +0x15fc, +0x1620, +0x1624, +0x1628/+0x1630 relabelled), r1-player-items (op 30, T(33) columns 5-6, 0x475200 = 20.0, lock tables, 0x44f7a0/0x44f990/0x44f8b0), data-unknowns (palette, underlay bits, revive_entry, label_y, NPC tail t1..t10, unread map slots), r2 (walker mode 6 unused, probe order 0x454930, +0x298 net phase, actions 4/8 absent, +0x338 hit shake, mine window 45, mine arming, resistances, kills gate), r3a (class/caption, init sizes, cfg mapping, window flag names, key slots, colours, weight, balloon placer 0x417300), r3b/r4 (portal alpha, warp boxes, item +0x1c identified flag, 0x423ca0 top menu, +0x1588 hit shake, 0x465f80 sizes, 0x448690, 0x4507a0 info box, 0x413e00, meteor 9000, 0x44f7a0), dll-* (_strnicmp, WM_SETCURSOR, TransferToDIBEx mode 0x14, unused RK_ functions).

## Code changes still owed (found, not done)
1. Transport refusal: the original refuses when Mct tail[1] (map slot +0x70, read by 0x466460) is 0; OpenSF tests scenario == parent_id. Needs tail[1] exposed from mct.c. formats.md ~443 ("never read back") is wrong for tail[1].
2. Companion hit by a fixed-damage trap: 0x412a40 returns the attack unchanged for the companion too (game_shot_on_partner).
3. NPC wander/face (tail t1..t3, t5..t10) not implemented; the mct.h comment on t5..t8 is wrong.
4. Enemy hit shake (+0x338) and player shake (+0x1588): check the draw.
5. Player reflect counter-hit (0x443cb0); companion info box 0x4507a0; Warrior power-mode meteor 9000 (0x438a90).
6. Check: walk step 26 under Increased-Power, T(33) columns 5/6, walker slide probe order (sf_walk_move), underlay bits in one pass, bow latch +0x1620, spawn key +0x454.

## Unsettled
Run-time or platform facts: Wine focus mute and DirectSound mixing details; Mct map slots +0x68/+0x70 meaning (unread); shipped option data (companion triples); producers of target flag bit 3 (script data); r3a-structs +0xa050/+0xa074 names conflict with r3a-core-ui-combat. Not re-read this round: formats.md "Guesses and open points" (~2399), effect first tick (~3972), walker flag callers (~4021), pick tie order (~4135).
