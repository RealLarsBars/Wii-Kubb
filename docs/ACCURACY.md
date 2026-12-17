# Accuracy check: pieces and rules

Source: US National Kubb Championship Rules v4.0 (project files). Section numbers refer to it.
Status: **Exact** = matches the rules, **Simplified** = works but with a stated shortcut,
**Not yet** = planned, **n/a** = does not apply to a video game (no hands on pieces, no referee).

## Pieces and pitch

| Item | Rules (section) | Game | Status |
|------|-----------------|------|--------|
| Pitch | 5 m x 8 m, centre line (I.C) | 5 m x 8 m, centre line, baselines | Exact |
| Kubb | 7 x 7 x 15 cm, 0.3-0.5 kg (I.B) | 7 x 7 x 15 cm, 0.4 kg | Exact |
| King | 8x8x25 to 9x9x30 cm, 0.8-1.3 kg (I.B) | 9 x 9 x 30 cm, 1.0 kg; crown drawn inside the 30 cm | Exact |
| Baton | 30 cm x 4.4 cm round, 0.2-0.3 kg (I.B) | 30 cm x 4.4 cm cylinder, 0.25 kg | Exact |
| Marking stakes | 6 stakes: 4 corners + 2 centre-line ends (I.B, I.C) | 6 solid stakes, batons and kubbs can hit them | Exact count; size assumed (2.5 cm round, 20 cm tall) because the rules give none |
| Baseline kubb spacing | 5 per baseline, at least one baton length from corner stakes (I.C) | 1 m apart, outer ones 0.5 m from the corners | Exact |
| Wood and grass behaviour | not in rules | Wood-on-wood bounce 0.42, wood-on-grass bounce 0.07, grass friction 0.5, rolling resistance only for batons on grass | Tuned estimate: needs Alex's feel test |

## Rules

| Rule | Section | Status | Notes |
|------|---------|--------|-------|
| 2-4-6 opening, then 6 batons | I.D / II.A.4 | Exact | |
| First turn skips kubb tossing | Fig 2 | Exact | |
| Beginning toss (closest to king picks side/order) | II.A | Not yet | Team A (red) opens game 1; loser opens the next game |
| Best of 3 games, switch sides | I.D, II.A.4d | Not yet | Single games for now |
| Underarm, end-over-end, within 30 deg of the vertical plane | II.B.1 | Simplified | Button throws are always legal end-over-end; motion throwing (next step) will check the swing |
| Advantage line through field kubb nearest the centre | II.B.2 | Exact | Toggle with X (GameCube) or 1 (Wiimote) |
| Throw from behind the line, between sidelines | II.B.3 | Exact | |
| Several kubbs per throw | II.B.4 | Exact | Real physics |
| Baseline kubb toppled while a field kubb stands is raised again | II.B.4a | Exact | |
| Two batons per player per round | II.B.5 | n/a | 1v1: one player throws all batons. Applies when 2v2 / 3v3 arrive |
| Kubb pushed out without toppling goes back | II.B.7 | Exact | |
| Kubbs falling on their own (not struck) go back | II.B.8 | Not yet | Rare with physics |
| Leaning kubbs | II.B.9 | Simplified | Leaning more than 45 deg when everything stops = toppled |
| Toppled kubb that ends on its end is still toppled | II.B.10 | Exact | |
| Hitting a field kubb in your own half: reset, baton forfeited | II.B.11 | Exact | Includes a king knocked on that throw |
| Toss toppled kubbs from the baseline into the far half | II.C.1 | Exact | |
| Kubb thrown underarm, any rotation | II.C.2 | Simplified | Fixed end-over-end spin for now; motion throwing will add spin control |
| Tossed kubb knocks other field kubbs: raised where they stop | II.C.4 | Exact | |
| Tossed kubb hits a field kubb in the thrower's half | II.C.4b | Not yet | Rare |
| Knocked-out established field kubb is thrown again | II.C.5a | Exact | |
| Out after one throw: re-throw. Out after two: punishment kubb | II.C.5b/c, II.C.6 | Exact | |
| 50% in bounds = centre inside the line | II.C.6a | Exact | |
| Raise on one end, defender picks which | II.D.1 | Exact | Stick / D-pad picks the end, A raises, B raises the rest |
| Landed on its end and 50% in = already raised | II.D.2 | Exact | |
| Must raise in bounds if possible | II.D.3 | Exact | |
| Don't force other kubbs out when raising | II.D.4 | Not yet | |
| Obstructed end: use the open end; both blocked: raise touching | II.D.5 | Simplified | Obstruction = king, stake or a standing kubb on the footprint |
| Kubb lying on top of other kubbs | II.D.6 | Simplified | Raised like any lying kubb |
| Hand rules (no twisting, self-supported, debris) | II.D.7-9 | n/a | |
| Kubb on its long edge is flattened first | II.D.10 | Simplified | Footprints use its long axis, which gives the same two ends |
| Punishment kubb: anywhere in defender's half, 30 cm from king and stakes | II.D.11 | Exact | Marker turns green on a legal spot |
| King early = loss, with a baton or a tossed kubb | I.D | Exact | |
| King shots only from the baseline | Glossary | Exact | |
| Referee penalties | III | n/a | |
