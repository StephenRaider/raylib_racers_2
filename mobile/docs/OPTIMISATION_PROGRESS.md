# Optimisation progress (Raylib Racers GO)

For whoever goes on with this, a person or another agent: read this first. The brief is the owner's of 2 January 2027 (modules A to I:
"make the game faster first", small saved modules, every one with a switch, an APK and a measurement). What things cost: `OPTIMISATION.md`.

- Branch `claude/project-thread-hm3vje`. Not to be merged into the main branch without the owner's word.
- Known-good baseline: commit `8b6d71b` (game of 0.6 with the cheap dust).
- APKs: on the owner's laptop, `D:\rrgo_share\optimisation\NN_name.apk`. Not in Git. Older ones stay.
- How to measure: `mobile/README.md`, "The lab". Lists for these modules: `edges`, `mips`, `light` in `mobile/assets/lab`.
- Every figure below says where it is from. Nothing counts as faster before it was measured on a phone.

## State

| | Module | State | Commit | Switch back |
|---|---|---|---|---|
| A | Edge smoothing of the finished picture instead of MSAA | built, to be measured | `01fc934` | OPTIONS, EDGE SMOOTHING, 4X MSAA; `--set msaa=4 --set edges=0` |
| B | Mip levels that keep the road's grain | built, off until measured | `01fc934` | `--set mips=0..3` (0 is the default) |
| C | HIGH without waste | built, to be measured | `d8cfc11` | `--set ao=1`, `--set compact=0`, `--set haze=1`, `--set softshadow=1` |
| E | LOW: plain light for all but road and cars; all levels: for trees | built, to be measured | as C | `--set lite=0` |
| D | Trees get simpler sooner: LOW at 65 % of the old distances, MEDIUM 85 %, and at night 55 % of that | built, to be measured | `aed8d85` | `--set trees=1` |
| F | Shadows: one look on plain surfaces, four on the rest | part of C and E | as C | as C and E |
| G | Night and wet road | not begun | | |
| H | 22 cars | not begun | | |
| I | Levels changed without a restart | a level now holds whole until RESTART GAME, no more mixtures; EDGE SMOOTHING changes at once | `aed8d85` | |

## What was done, and what it costs the eye

**A.** QUICK (5 to 9 looks) and FINE (finds the ends of an edge, up to 21 looks, one where nothing has contrast), our own code after the
published idea of FXAA. LOW uses QUICK, MEDIUM and HIGH use FINE. Wires, distant poles and lines thinner than a pixel break into dashes
without multisampling; no filter of the finished picture can bring them back. A larger picture helps (the list `edges` measures 75 and 80 %).
SMAA was left out: on an Adreno 540 a study measured 43 instead of 60 FPS with it, FXAA 59, in the same scene
([Técnico Lisboa](https://fenix.tecnico.ulisboa.pt/downloadFile/1407770020546379/extended-abstract-antialiasing.pdf)).

**B.** Why the levels were not used: raylib gives a texture NEAREST until TRILINEAR is asked for, and the road's grain comes from just that.
Mode 2 takes the nearest level, one finer than asked for, without smoothing: should keep the grain and still spare the texture cache.

**C.** HIGH: no ambient occlusion, light in 32 bits, no haze blur, MEDIUM's shadow filter. HIGH keeps 90 % picture, 12 lamps, the full wet
road, full-size spray and all near detail. To look at: bands in the sky at dusk and night.

**D.** The five stages were there already: all leaf cards, half, a third, a few lumps, one flat picture (from 365 m on HIGH, 177 m on LOW).
Now LOW goes flat at 115 m, at night at 63 m. In the test computer's pictures the woods keep their outline and density. Not done: forest walls,
impostors seen from several sides, other scenery. Trees took 33 % of a MEDIUM frame by day in the old measurements; the list `trees` tells how much
of that the distances can save.

**E.** Plain light: sun and sky light without highlights, mirrors and fine normals, one look at the shadow map. Trees lose the pale sheen of
the sun and look greener. Checked on the test computer only, in day, forest and rain at night.

## Test results

None on a phone yet: on 2 January the Pixel was not connected when the builds were ready. Desktop build and its 39 tests pass.

## APKs (owner's laptop, `D:\rrgo_share\optimisation`)

| File | Commit | New in it |
|---|---|---|
| `00_baseline.apk` | `8b6d71b` | nothing, to compare with |
| `01_edges.apk` | `01fc934` | A, and B switched off |
| `02_high_and_light.apk` | `d8cfc11` | C and E |
| `03_trees.apk` | `aed8d85` | D and I |

To compare by hand: same GRAPHICS level, RESOLUTION on BALANCED, phone below 37 C, OPTIONS, BENCHMARK in each, and SHARE the result. They all call
themselves 0.6. Installing one over another keeps the settings.

## Next steps

1. Measure the four lists (`edges`, `mips`, `light`, `trees`) on the Pixel 8a with `--quality 0, 1, 2`, then choose the mip mode and the edge smoothing of each level.
2. D: if `trees` shows a gain, go lower on LOW; then the other distant scenery.
3. G, H, I as in the brief.
4. Adreno phones: the same lists on the Nothing Phone (1) and the S23 Ultra.
