# Wii Kubb task tracker

Columns: **Implemented** (code written), **Built** (compiled, and where),
**Tested** (what ran, and where), **Confirmed** (Alex's own words, quoted with time).
Priority: performance, then core features, then cosmetic / quality of life.

## Step 1: setup and first Wii test

| ID | Item | Implemented | Built | Tested | Confirmed by Alex |
|----|------|-------------|-------|--------|-------------------|
| T1 | Makefile + `make package` SD card folder (`apps/wiikubb`), GitHub build | Yes, 2026-12-17 | Yes, [GitHub run 50132579748](https://github.com/RealLarsBars/Wii-Kubb/actions/runs/50132579748), commit 86cb2de, no compiler warnings (-Wall) | Build only; `make package` produced boot.dol, meta.xml, icon.png; ran in Dolphin | Alex, 2026-12-17 11:17 PT (Dolphin): "okay that worked on dolphin" |
| T2 | 3D pitch: grass, lines, 10 baseline kubbs, king | Yes, 2026-12-17 | Yes, GitHub run 50132579748 | Dolphin emulator, by Alex. Real Wii: not yet | Alex, 2026-12-17 11:17 PT (Dolphin): "okay that worked on dolphin" |
| T3 | GameCube controller input (ports 1-4): camera, A light, START exits | Yes, 2026-12-17 | Yes, GitHub run 50132579748 | Dolphin emulator, by Alex. Real Wii: not yet | Alex, 2026-12-17 11:17 PT (Dolphin): "okay that worked on dolphin" |
| T4 | Wiimote input (1-4): camera, A light, HOME exits | Yes, 2026-12-17 | Yes, GitHub run 50132579748 | Dolphin emulator, by Alex. Real Wii: not yet | Alex, 2026-12-17 11:17 PT (Dolphin): "okay that worked on dolphin" |
| T5 | Homebrew Channel icon + meta.xml | Yes, 2026-12-17 | n/a | Icon viewed in container | No |

### Notes
- 2026-12-17: devkitPro package host `pkg.devkitpro.org` is blocked by this
  environment's network settings and Docker Hub returned 429 (rate limit), so
  nothing has been compiled yet.
- 2026-12-17 18:59 UTC Alex chose "Build on GitHub for now" on the build-method card (exception to rule 8).

## Step 2: playable 1v1 (Bullet Physics)

| ID | Item | Implemented | Built | Tested | Confirmed by Alex |
|----|------|-------------|-------|--------|-------------------|
| T6 | Bullet Physics 3.25 vendored (`lib/bullet`), kubbs/king/batons as rigid bodies | Yes, 2026-12-17 | Yes, [GitHub run 50137998444](https://github.com/RealLarsBars/Wii-Kubb/actions/runs/50137998444), commit 0063266, no warnings in game code (Bullet's own code has 189) | Host tests `stand_still`, `kubb_chain` (container, g++) | No |
| T7 | Throw controls: aim, arc, walk along baseline, power meter (GC + Wiimote) | Yes, 2026-12-17 | Yes, GitHub run 50137998444 | Host tests `meter`, `aim_right`, `mirrored_sides` (both teams). Controller mapping: not tested | No |
| T8 | Turn flow: 2-4-6 opening, then 6 batons, teams alternate | Yes, 2026-12-17 | Yes, GitHub run 50137998444 | Host test `turns` | No |
| T9 | King rules: toppling the king early loses, after all kubbs wins | Yes, 2026-12-17 | Yes, GitHub run 50137998444 | Host tests `king_early`, `king_win` (both teams) | No |
| T10 | Baton can topple a baseline kubb from the baseline | Yes, 2026-12-17 | Yes, GitHub run 50137998444 | Host test `hit_kubb`: TEAM_A 8/51 powers hit, TEAM_B 9/51 (small solver asymmetry, see notes) | No |
| T11 | HUD: team panels, kubbs left, batons left, arc bar, power meter, frame-time meter | Yes, 2026-12-17 | Yes, GitHub run 50140716230 (with B1 fix) | Dolphin, by Alex: renders without breaking. Real Wii: not yet | Alex, 2026-12-17 11:42 PT (Dolphin): "okay the graphics arent breaking anymore" |

### Step 2 notes
- Tests ran (container, 2026-12-17): `tests/run_host_tests.sh` all 9 tests + `bench`: 182 checks, 0 failures.
- Host bench: avg 56 us, worst ~500 us per 60 Hz frame of physics on a modern x86 core. The Wii CPU is far slower, so the real number must come from the on-screen frame-time meter (P6).
- Mirror check: TEAM_A and TEAM_B hit windows differ by one power step (8 vs 9 of 51). Bullet's solver is not perfectly symmetric; not treated as a bug yet.
- Not yet in Step 2: field kubbs, kubb tossing and raising (Step 3), sound (Step 4).

## Step 3: full rules (see [ACCURACY.md](ACCURACY.md) for every rule)

| ID | Item | Implemented | Built | Tested | Confirmed by Alex |
|----|------|-------------|-------|--------|-------------------|
| T12 | Kubb tossing phase, re-throws, punishment kubbs | Yes, 2026-12-17 | Yes, GitHub run 50143361875, commit f20a5d1 | Host tests `toss_flow`, `rethrow_punish`, `punish_spot` (both teams) | No |
| T13 | Raising on a footprint, defender's choice, obstruction | Yes, 2026-12-17 | Yes, GitHub run 50143361875 | Host tests `footprints`, `raise_choice`, `fifty_percent` (both teams) | No |
| T14 | Advantage line, king from baseline, baseline-before-field reset, own-half penalty | Yes, 2026-12-17 | Yes, GitHub run 50143361875 | Host tests `advantage`, `baseline_first` (both teams). Own-half penalty: not tested yet | No |
| T15 | Accurate pieces: 6 stakes, wood/grass materials, king crown inside 30 cm | Yes, 2026-12-17 | Yes, GitHub run 50143361875 | Host tests `stand_still`, `kubb_chain`, `hit_kubb` | No |

### Step 3 notes
- Tests ran (container, 2026-12-17): all 18 host tests + `bench`: 255 checks, 0 failures.
- `hit_kubb` now 13 of 51 powers for BOTH teams (was 8 vs 9 in Step 2: B3 fixed the asymmetry too).
- Host bench after B2 fix: avg 45 us, worst 152 us per frame (Step 2: avg 56, worst 496).

## Real grass and throw tweaks (Alex, 2026-12-17 12:04-12:06 PT)

| ID | Item | Implemented | Built | Tested | Confirmed by Alex |
|----|------|-------------|-------|--------|-------------------|
| T16 | Grass map: lush and worn patches (worn behind both baselines), mowing stripes, gentle bumps | Yes, 2026-12-17 | Yes, GitHub run 50146698578, commit b0fd521 | Host test `grass` (both baselines) | No |
| T17 | Grip, bounce and baton rolling change with the grass patch under each contact | Yes, 2026-12-17 | Yes, GitHub run 50146698578 | Host tests `grass`, `hit_kubb` (13/51 both teams) | No |
| T18 | Grass texture (64x64 blades) + varied lawn colour; pitch lines follow the drawn bumps | Yes, 2026-12-17 | Yes, GitHub run 50146698578 | Not tested: needs Dolphin | No |
| T19 | Shorter aim guide (4 dots, 1.5 m) | Yes, 2026-12-17 | Yes, GitHub run 50146698578 | Not tested: needs Dolphin | No |
| T20 | Wider aim (+-34 deg, was +-20) and arc range (5-72 deg, was 9-57) | Yes, 2026-12-17 | Yes, GitHub run 50146698578 | Host tests `aim_right`, `turns`, `meter` | No |

## Bugs and lessons

| ID | Bug | Root cause | Fix | Regression test | Same pattern elsewhere? | Confirmed fixed by Alex |
|----|-----|-----------|-----|-----------------|-------------------------|-------------------------|
| B1 | Step 2 graphics "completely breaking" (Alex, 2026-12-17 11:33 PT) | The HUD turns depth (Z) writes off, and the frame copy only clears the depth buffer while Z writes are on. Old depth piled up frame after frame, so 3D pieces vanished or broke apart. Step 1 had no HUD, so it worked. | All frames now end in `end_frame()`, which turns Z writes back on before the copy | `tests/check_gx_frame_end.sh` (also runs on every GitHub build). Fails on the old code, passes on the fix | Checked: projection and model matrices are reloaded every frame; blend mode never changes. No other state leaks | Alex, 2026-12-17 11:42 PT (Dolphin): "okay the graphics arent breaking anymore" |

| B2 | Resting kubbs and the king never went to sleep in the physics engine, so all 11 cost CPU every frame (found by the new `sleep` test; Step 2 claimed P5 worked, it did not) | A resting 7 cm kubb jitters up to ~0.2 rad/s in ground contact, above the 0.1 rad/s sleep limit I set, so its sleep timer kept resetting | Angular sleep limit 0.3 rad/s | `sleep`: all 11 pieces asleep after 4 s | Checked: batons use the same settings and sleep once still | No |
| B3 | Knock-on chains failed and Team B could not hit kubbs as often as Team A | Bullet mixes "rolling friction" into every contact, so grass also resisted a kubb TIPPING over | Rolling friction only for baton-on-grass contacts (custom combiner) | `kubb_chain`, `hit_kubb` (both teams, now 13/51 each) | Checked: spinning friction had the same mixing, fixed with it | No |

| B4 | Closing the game in Dolphin and the Wii power button did nothing; a hard shutdown was needed (Alex, 2026-12-17 12:00 PT) | The game never registered handlers for the console power button, reset button or Wiimote power button. Dolphin's Stop sends a power-button press, which went unheard | Handlers set flags; the main loop powers off on power (console, Wiimote, Dolphin Stop) and returns to the Homebrew Channel on reset | `tests/check_console_buttons.sh` (runs on every GitHub build). Fails on the old code, passes on the fix | Checked: the main loop is the only loop that runs while playing; nothing else waits without checking | No |
 on the Wii's GX, any render state a late draw pass changes (HUD, overlays) must be restored before the end-of-frame copy, because the copy's clear depends on it. Keep one `end_frame()` that resets state.

**Lesson (B2):** never trust a performance setting without a test that measures it; the `sleep` test now guards it.

**Lesson (B4):** every Wii app must handle power and reset from day one; it's in the regression checks now so it can't regress.

**Lesson (B5):** a rigid, flat physics floor is not grass. Anything that real grass makes impossible needs to be checked by a test.

**Lesson (B3):** physics-engine defaults built for balls (rolling friction) can quietly break boxy pieces. Apply them per contact type.

**Test note:** in tests, a body moved while asleep must be woken (`activate`) or the engine keeps colliding against its old spot. Game code moves bodies only through `set_still()`, which wakes them.

## Performance ideas

| ID | Idea | Why it helps | Status |
|----|------|--------------|--------|
| P1 | Record all static scenery (pitch, lines, kubbs, king) into one GX display list, replay it each frame | CPU sends the geometry once instead of every frame; frees CPU for physics later | Implemented in T2, not yet measured on hardware |
| P2 | Baked per-face shading via vertex colours instead of hardware lighting | No normals or light setup; fewer vertex bytes and TEV/lighting work | Implemented in T2 |
| P3 | Procedural wood-grain textures as small (64x64) I4/IA4 or CMPR textures, tinted by vertex colour | Tiny memory and texture-cache footprint vs. full-colour textures | Proposed for Step 4 |

### Main branch
- `main` not created yet: moves only after Alex confirms a build on a real Wii (rule 5).
| P4 | Physics at a fixed 240 Hz with continuous collision (CCD) only on batons | Stops a fast baton passing through a 7 cm kubb; CCD on 1 body is cheap. If the Wii is too slow, try 120 Hz + CCD | Implemented in T6, Wii cost unknown |
| P5 | Sleep thresholds so pieces at rest go to sleep | Sleeping bodies cost almost nothing per step; most kubbs sleep most of the time | Fixed by B2 (did not work in Step 2). Host worst frame 496 to 152 us |
| P6 | On-screen frame-time meter (bottom-left bar, white tick = frame budget) | Measures real Wii CPU cost per frame without a PC or debugger | Implemented in T11, needs a Wii reading |
| P7 | If the Wii runs over budget: fewer solver iterations (10 to 6), -O3 for Bullet only, 180 Hz physics | Cheapest knobs, in that order, before changing shapes | Proposed, waiting on P6 reading |
| P8 | Link with `--gc-sections` so unused Bullet code is dropped | Smaller boot.dol (now 0.5 MB zipped), faster load | Implemented |
| P9 | Rolling friction only on baton-grass contacts | Fewer friction constraints in every kubb contact, besides fixing B3 | Implemented |
| P10 | Physics ground stays flat; grass patches change grip/bounce per contact; bumps are drawn only (scaled to max ~3 mm) | A bumpy heightfield cost 5.7x more physics time on host (278 vs 49 us per frame). Switch back with KUBB_BUMPY_GROUND=1 if the Wii has spare time | Implemented (Alex informed 2026-12-17 12:07 PT) |
| P11 | Draw the lawn with indexed vertex arrays instead of direct vertices | Lawn display list 183 KB down to ~46 KB | Proposed |
