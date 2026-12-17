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

## Performance ideas

| ID | Idea | Why it helps | Status |
|----|------|--------------|--------|
| P1 | Record all static scenery (pitch, lines, kubbs, king) into one GX display list, replay it each frame | CPU sends the geometry once instead of every frame; frees CPU for physics later | Implemented in T2, not yet measured on hardware |
| P2 | Baked per-face shading via vertex colours instead of hardware lighting | No normals or light setup; fewer vertex bytes and TEV/lighting work | Implemented in T2 |
| P3 | Procedural wood-grain textures as small (64x64) I4/IA4 or CMPR textures, tinted by vertex colour | Tiny memory and texture-cache footprint vs. full-colour textures | Proposed for Step 4 |

### Main branch
- `main` not created yet: moves only after Alex confirms a build on a real Wii (rule 5).
