# Optimisation progress (Raylib Racers GO)

For whoever goes on with this, a person or another agent: read this first. The brief is the owner's of 2 January 2027 (modules A to I:
"make the game faster first", small saved modules, every one with a switch, an APK and a measurement). What things cost: `OPTIMISATION.md`.

- Branch `claude/project-thread-hm3vje`. Not to be merged into the main branch without the owner's word.
- Known-good baseline: commit `8b6d71b` (game of 0.6 with the cheap dust).
- APKs: on the owner's laptop, `D:\rrgo_share\optimisation\NN_name.apk`. Not in Git. Older ones stay.
- How to measure: `mobile/README.md`, "The lab". Lists for these modules: `edges`, `mips`, `light` in `mobile/assets/lab`.
- Every figure below says where it is from. Nothing counts as faster before it was measured on a phone.


> **Correction, 2027-01-02 (audit).** From `01fc934` to 0.7.1 (APKs 01 to 05) the QUICK and FINE edge smoothing never ran in the
> picture: `setPost()` in `apps/viewer2/renderer2.cpp` began each frame with fresh settings and dropped `edges` and `upscale`, which
> `fitTargets()` had just set. All phone figures below that say FINE or QUICK are therefore figures for **no smoothing**; what
> leaving out 4x MSAA saves is real, what FINE costs is **unknown**. The sharpening upscaler had the same fault since `2badfcd`.
> Repaired after 0.7.1 (no APK yet). Draw figures called "draws" count one per object and material, not GL calls (audit, section 3).

## State

| | Module | State | Commit | Switch back |
|---|---|---|---|---|
| A | Edge smoothing of the finished picture instead of MSAA: FINE on every level | measured, in use | `01fc934` | OPTIONS, EDGE SMOOTHING, 4X MSAA; `--set msaa=4 --set edges=0` |
| B | Mip levels that keep the road's grain | measured; LOW mode 2, MEDIUM and HIGH mode 4 (road full) since 0.7; mode 4 itself not measured yet | `01fc934`, 0.7 | `--set mips=0..4` (0: as up to 0.6) |
| C | HIGH without waste | measured, in use | `d8cfc11` | `--set ao=1`, `--set compact=0`, `--set haze=1`, `--set softshadow=1` |
| E | LOW: plain light for all but road and cars; all levels: for trees | measured, in use | as C | `--set lite=0` |
| D | Trees get simpler sooner: LOW at 45 % of the old distances (65 % in APK 03), MEDIUM 85 %, and at night 55 % of that | measured, small gain | `aed8d85` | `--set trees=1` |
| F | Shadows: one look on plain surfaces, four on the rest | part of C and E | as C | as C and E |
| G | Night and wet road | not begun | | |
| H | Full grid (20 cars, the owner's number): cars get simpler sooner, far ones in fewer draw calls | first step built, to be measured | 0.7.1 | `--set carlod=0` (the choice of the sharp shadow map stays) |
| I | Levels changed without a restart | a level now holds whole until RESTART GAME, no more mixtures; EDGE SMOOTHING changes at once | `aed8d85` | |

## What was done, and what it costs the eye

**A.** QUICK (5 to 9 looks) and FINE (finds the ends of an edge, up to 21 looks, one where nothing has contrast), our own code after the
published idea of FXAA. All levels use FINE: it cost nothing measurable more than QUICK. Wires, distant poles and lines thinner than a pixel break into dashes
without multisampling; no filter of the finished picture can bring them back. A larger picture helps (the list `edges` measures 75 and 80 %).
SMAA was left out: on an Adreno 540 a study measured 43 instead of 60 FPS with it, FXAA 59, in the same scene
([Técnico Lisboa](https://fenix.tecnico.ulisboa.pt/downloadFile/1407770020546379/extended-abstract-antialiasing.pdf)).

**B.** Why the levels were not used: raylib gives a texture NEAREST until TRILINEAR is asked for, and the road's grain comes from just that.
Mode 2 takes the nearest level, one finer than asked for, without smoothing: spares the texture cache, but in motion the grain round the car
is gone, even two levels finer (seen on the test computer). So mode 4 for MEDIUM and HIGH: as 2, but the tarmac's colour and normals stay the full picture.

**C.** HIGH: no ambient occlusion, light in 32 bits, no haze blur, MEDIUM's shadow filter. HIGH keeps 90 % picture, 12 lamps, the full wet
road, full-size spray and all near detail. To look at: bands in the sky at dusk and night.

**D.** The five stages were there already: all leaf cards, half, a third, a few lumps, one flat picture (from 365 m on HIGH, 177 m on LOW).
LOW went flat at 115 m in APK 03, at night at 63 m; with 45 % sooner still. In the test computer's pictures the woods keep their outline and density. Not done: forest walls,
impostors seen from several sides, other scenery. Trees took 33 % of a MEDIUM frame by day in the old measurements; the list `trees` tells how much
of that the distances can save.

**E.** Plain light: sun and sky light without highlights, mirrors and fine normals, one look at the shadow map. Trees lose the pale sheen of
the sun and look greener. Checked on the test computer only, in day, forest and rain at night.

**H.** Owner's target: 30 FPS or more with 20 cars on MEDIUM on the Pixel 8a in all conditions. Before all this: 22 cars, MEDIUM, 43 FPS by day, 22 in rain at night
(37 C, standing, without opponents' driving or physics). Cars now take the copy with 2 cm cells once a pixel is 2 cm (was 5), and a new one with 5 cm cells from 5 cm on, with the wheels of an
axle in one draw and no steering wheel; in the near shadow map (10 to 20 cm a texel) a car is one draw of that copy. Counted on the test computer with 20 cars, MEDIUM,
day: shadow draws 193 to 41, scene draws 518 to 371, triangles 2.25 to about 1.5 million; rain at night 180 to 44, 529 to 370, 2.12 to 1.42 million. The sharp shadow
map went to the car ahead when one was near what the camera looks at, and the driven car got the blurred one: now it is the driven car's, moved 4.5 m forward to take in the two ahead.
To look at: a small highlight on the tyre of a car some 9 m ahead. Next here: the body's three parts and the driver in one draw (needs one picture for them), physics and driving of a real grid.

## Test results

Pixel 8a, APK 03 (`aed8d85`), 2 January 2027, the lab: car and camera standing, one setting changed every 2.5 s, three rounds, same picture size. Battery
34.9 to 40.6 C, thermal status 2 to 3 (warm: compare within a row, not between lists). No shader trouble. Percent of the frame time; `~` is within the noise.
Not to be added up. Raw files: on the laptop, `D:\rrgo`, local commits up to `2aa0768`.

| Saves | Level | Day | Night (A, B, C, E in rain) | Forest |
|---|---|---|---|---|
| A: FINE for 4x MSAA (medians) | LOW | 35 (14.0 to 9.1 ms) | 32 (13.7 to 9.3) | 20 (9.4 to 7.5) |
| A: the same | MEDIUM | 29 (13.1 to 9.3) | 30 (19.7 to 13.9) | 21 (13.3 to 10.5) |
| B: mode 2, one finer | LOW | 12 | 16 | 16 |
| B: the same | MEDIUM | ~ | 7 | 15 |
| E: plain light for the full one (trees and all but road and cars) | LOW | ~ | 29 | ~ (26, noisy) |
| D: 65 % (night 36 %) for 100 % | LOW | 5 | 11 | 4.5 |
| D: 85 % (night 47 %) for 100 % | MEDIUM | ~ | 8 | ~ |
| D: no trees at all, on top | LOW | 16 | ~ | 7 |
| C: no occlusion | HIGH | 30 | 13 | 27 |
| C: light in 32 bits, not 64 | HIGH | 14 | 5 | 11 |
| C: four looks at the shadow map, not the wide filter | HIGH | ~ | ~ | 7 |
| C: no haze blur | HIGH | ~ | 18 (noisy) | ~ |

(C, D and E: what the old way costs on top of the new one.) FINE at 80 % picture costs about what 4x MSAA did at 65 %. Plain light as on LOW would save
HIGH 11 % in the forest and nothing sure elsewhere, so HIGH keeps the full light.

## APKs (owner's laptop, `D:\rrgo_share\optimisation`)

| File | Commit | New in it |
|---|---|---|
| `00_baseline.apk` | `8b6d71b` | nothing, to compare with |
| `01_edges.apk` | `01fc934` | A, and B switched off |
| `02_high_and_light.apk` | `d8cfc11` | C and E |
| `03_trees.apk` | `aed8d85` | D and I |
| `04_measured.apk` | `dd1a213` (0.7) | the settings chosen from the measurements: FINE on LOW, mip levels, LOW's trees at 45 % |
| `05_grid.apk` | the commit "0.7.1" | H, first step |

To compare by hand: same GRAPHICS level, RESOLUTION on BALANCED, phone below 37 C, OPTIONS, BENCHMARK in each, and SHARE the result. 00 to 03 call
themselves 0.6, 04 calls itself 0.7. Installing one over another keeps the settings.

## Next steps

1. On the Pixel 8a with 05: the list `grid` (20 cars, day and rain at night) at `--quality 1, 0, 2`; BENCHMARK (moving) with 00 and 05, each level; then 05 with `--set mips=0` for what mode 4 saves.
   (Tried on 2 January, the phone was unplugged before a run ended.) The far hills are 41,000 triangles on LOW and have no simpler copy: one needs the hidden map baked again (`--bake-hidden`).
2. D: the trees have little left to give (the row "no trees at all"); rather the other distant scenery.
3. G, H, I as in the brief.
4. Adreno phones: the same lists on the Nothing Phone (1) and the S23 Ultra.
