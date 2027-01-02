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
> leaving out 4x MSAA saves is real, what FINE costs was unknown until APK 06 (0 to 2 ms, below). The sharpening upscaler had the same fault since `2badfcd`.
> Repaired since 0.7.2 (APK 06). Draw figures called "draws" count one per object and material, not GL calls (audit, section 3).

## State

| | Module | State | Commit | Switch back |
|---|---|---|---|---|
| A | Edge smoothing of the finished picture instead of MSAA: FINE on every level | measured, in use | `01fc934` | OPTIONS, EDGE SMOOTHING, 4X MSAA; `--set msaa=4 --set edges=0` |
| B | Mip levels that keep the road's grain | measured; LOW mode 2, MEDIUM and HIGH mode 4 (road full); APK 06 mode-4 day result below, wet night inconclusive | `01fc934`, 0.7 | `--set mips=0..4` (0: as up to 0.6) |
| C | HIGH without waste | measured, in use | `d8cfc11` | `--set ao=1`, `--set compact=0`, `--set haze=1`, `--set softshadow=1` |
| E | LOW: plain light for all but road and cars; all levels: for trees | measured, in use | as C | `--set lite=0` |
| D | Trees get simpler sooner: LOW at 45 % of the old distances (65 % in APK 03), MEDIUM 85 %, and at night 55 % of that | measured, small gain | `aed8d85` | `--set trees=1` |
| F | Shadows: one look on plain surfaces, four on the rest | part of C and E | as C | as C and E |
| G | Night and wet road | not begun | | |
| H | Full grid (20 cars, the owner's number): cars get simpler sooner, far ones in fewer draw calls | partial; APK 06 measured about 1.3 ms saved on LOW day, MEDIUM inconclusive; proper offline LODs/material consolidation outstanding | 0.7.1 | `--set carlod=0` (the choice of the sharp shadow map stays) |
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

### Pixel 8a, APK 06 (0.7.2, smoothing repaired), 2 January 2027, midday

Battery 37.6 to 40.1 C, thermal status 2 to 3, no shader trouble. Raw: `mobile/docs/lab/bench_06` (laptop commit 72b6015; the earlier part is in Git).

**Moving, test driver, 9 s a scene, 20 cars** (copies in front of the driven car: no drivers, physics or collisions of their own). Mean FPS, in brackets the median ms.
The first scene holds one 2 to 3 s stall at its start, which lowers its mean; go by its median.

| Run | Clear day | Rain, day | Clear night | Heavy rain, night |
|---|---|---|---|---|
| MEDIUM as it is, 1st (39.5 C) | 48.6 (15.7) | 39.8 (24.6) | 55.6 (17.6) | 41.7 (23.3) |
| MEDIUM as it is, 2nd (38.5 C) | 54.1 (12.6) | 55.3 (17.1) | 73.3 (13.4) | 48.8 (20.0) |
| MEDIUM, no smoothing, two runs | 58.4, 49.3 (12.2, 13.9) | 49.2, 43.5 (20.1, 22.3) | 67.4, 74.0 (14.4, 12.9) | 44.7, 45.2 (22.2, 21.6) |
| MEDIUM, 4x MSAA, two runs | 42.5, 39.7 (15.9, 17.1) | 46.2, 37.6 (21.4, 26.7) | 58.6, 51.7 (16.9, 19.0) | 41.4, 39.2 (23.9, 25.0) |
| LOW, two runs | 60.0, 59.4 (11.1, 10.9) | 59.5, 57.2 (16.8, 16.8) | 84.4, 76.6 (11.7, 12.3) | 66.5, 55.3 (14.2, 17.7) |
| HIGH, one run | 49.8 (13.7) | 41.6 (24.2) | 67.5 (14.6) | 37.1 (26.7) |
| MEDIUM, one car | 119.9 (8.1) | 78.7 (12.5) | 77.6 (12.8) | 72.5 (13.6) |

- The target (MEDIUM, 20 cars, over 30 FPS) is met on average in all four scenes. Slowest hundredth of the frames: 20 to 36 ms, so in rain some frames still miss 33 ms.
- FINE costs 0 to 2 ms (medians, two runs each): inside the noise between runs. 4x MSAA costs about 2.5 to 3 ms more than FINE.

**Standing, 20 cars, medians, ms saved by leaving a part out** (`*` beyond the noise; rain at night was noisy on MEDIUM).

| Left out | MEDIUM day | LOW day | MEDIUM rain night | LOW rain night |
|---|---|---|---|---|
| Frame as it is | 16.7 | 12.3 | 21.5 | 20.7 |
| The 19 other cars | 2.0 * | 1.3 * | 5.8 * | 5.7 * |
| All rain, wet road, lamps, spray | none | 0.7 * | 8.7 * | 8.4 * |
| All shadows | 3.3 * | 1.1 * | none | 1.4 * |
| Patches under the cars | 1.2 * | 0.8 * | none | none |
| Trees | 4.9 * | 1.4 * | 2.3 * | none |
| 95 % of the picture's pixels | 9.5 * | 5.4 * | 6.5 * | 6.3 * |
| New mip levels (what the old cost more) | 3.7 * | 3.7 * | the old one was faster, noisy | none |

**What is left without pixels:** with the picture at 5 % rain at night still takes 14.9 ms on MEDIUM and 14.5 on LOW, by day 8.2 and 7.1. The main thread's own time is 16 ms there.
So a full grid in rain at night is held back by the **processor**, not by pixels. Not traced yet; suspects: spray puffs of 20 cars, draw calls and uniforms.

**The floor** (list `floor`, 20 cars, day, ms; MEDIUM / LOW): plain colours 8.8 / 9.6; one car only 5.3 / 5.7; no cars 4.9 / 5.2; simplest light 8.6 / 9.5; and shadows 7.9 / 9.1;
and trees 10.8 / 9.7; and the full light 11.8 / 12.0; the whole picture 15.5 / 13.3. So 19 cars cost 3.5 to 3.9 ms before any light is worked out.

### 0.7.3: spray with a full grid (owner, 2 January)

With 20 cars the driven car had no spray: `drawSoft()` drops the puffs that cover the most first, and those are the ones nearest to the camera. Now the driven car's have at least 45 % of
the budget, cars within 45 m come next, others last. Phones: cars beyond 45 m throw larger and fewer puffs, beyond 100 m none. Rain and heavy rain hide the distance sooner (fog 0.005 and
0.014 by day, 0.011 at night). Checked in pictures; the speed is not measured yet.

### One simple shadow mesh for every car (APK 08, Pixel 8a, 2 January 2027, afternoon)

The owner's idea with Codex's mesh: `thornbury-2013-shadow-999.glb` (999 triangles, made by `tools/shadowlab` on the laptop's branch `codex/current-state-audit`) casts
the shadow of **all** cars. Code `758d668`; off unless `carshadow=simple` (lab) or `--set carshadow=3` (benchmark). `simplefar` / 4: the driven car's sharp map keeps its own mesh.
Without `assets/cars/shadow/simple.glb` in the package the switch does nothing. 28 to 38 C, heat status 0 to 1, no shader trouble.

Standing, 20 cars, list `carshadow`, 4 rounds (ms a frame; "saved" is the paired difference, +- its spread; shadow triangles in thousands):

| | today: median, shadow triangles | simple, all cars: saved, triangles | simple, not the driven car: saved | no car shadow maps: saved |
|---|---|---|---|---|
| MEDIUM, day | 11.07, 537 | -0.30 +- 0.59, 60 | 0.32 +- 0.47 | 0.99 +- 0.71 |
| MEDIUM, rain at night | 18.15, 497 | 1.26 +- 0.67, 20 | 0.58 +- 1.63 | 0.13 +- 2.11 |
| LOW, day | 9.44, 478 | -0.10 +- 0.28, 59 | -0.19 +- 0.19 | 1.48 +- 1.18 |
| LOW, rain at night | 15.81, 439 | 1.69 +- 1.52, 20 | 0.47 +- 1.66 | 1.34 +- 1.33 |

Moving, 20 cars, `--benchmark 9 --cars 20`, order A B B A (median ms; A today, B simple for all):

| | A1 | B1 | B2 | A2 | reading |
|---|---|---|---|---|---|
| MEDIUM, clear day | 11.32 | 10.21 | 10.98 | 12.41 | B 1.3 faster |
| MEDIUM, rain, day | 16.73 | 17.70 | 17.33 | 17.36 | B 0.5 slower, noise |
| MEDIUM, clear night | 13.49 | 13.17 | 13.77 | 14.41 | B 0.5 faster, noise |
| MEDIUM, heavy rain, night | 18.04 | (10.29) | 18.40 | 18.89 | no difference; B1 is an outlier, not explained, left out |
| LOW, clear day | 11.07 | 10.11 | 10.46 | 10.75 | B 0.6 faster |
| LOW, rain, day | 14.04 | 14.88 | 11.18 | 15.76 | the runs disagree |
| LOW, clear night | 11.08 | 11.83 | 12.00 | 11.34 | B 0.7 slower |
| LOW, heavy rain, night | 15.47 | 15.44 | 16.03 | 16.33 | no difference |

**Verdict:** about 90 % of the shadow triangles go (420,000 to 480,000 a frame), yet no gain holds in both kinds of test: the clear day is faster only when moving, rain at night only when standing.
At best about 1 ms on this phone; triangles in the shadow maps are not what holds it back. Even no car shadow maps at all saves only 0 to 1.5 ms.
It may matter more on weak phones; not measured. Not checked yet: how the shadow looks in the game. Left off; the owner decides.

### Weak devices: Redmi Pad SE, 0.7.3 (owner's benchmark, 2 January 2027, 16:35 IST)

Xiaomi 23073RPBFG, Snapdragon 680, Adreno 610, 8 GB, Android 15. LOW, 864 x 540 (45 %) on 1920 x 1200, Edelmatt, Ardennes Ring, one car, 28 C, no heat limit, shaders all working. Average 15 FPS.

| | FPS | slowest 1 % |
|---|---|---|
| Clear, day | 19 | 14 |
| Partly cloudy, day | 19 | 15 |
| Overcast, day | 19 | 14 |
| Damp, day | 10 | 1 (a stall, not explained) |
| Rain, day | 13 | 12 |
| Heavy rain, day | 13 | 11 |
| Clear, dusk | 13 | 11 |
| Rain, dusk | 12 | 11 |
| Clear, night | 13 | 11 |
| Heavy rain, night | 13 | 11 |

30 FPS needs a frame 1.6 times cheaper in the dry and 2.3 to 2.5 times in the wet, at dusk and at night (damp: 3). 3DMark Wild Life Extreme: 123 against the Pixel 8a's 2466.
What limits it is **not known**: pixels, triangles or the processor.

**Proposal, not approved: a fourth level below LOW**, built up from nothing instead of LOW with parts left out. Sun, scenery shadows and floodlight pools baked into the track's pictures; no shadow maps at all; a stored soft
shadow under each car; cars with one small mesh, one material and one stored reflection picture; far land and forest as flat pictures; wet road with a stored blurred reflection; drawn straight to the screen in one pass.
What Real Racing 3's makers said in public: about 30,000 polygons a car, ran on the iPhone 4, and only newer devices got better live reflections, more light per pixel, normal maps, finer cars and textures. Baking is not mentioned there.

## APKs (owner's laptop, `D:\rrgo_share\optimisation`)

| File | Commit | New in it |
|---|---|---|
| `00_baseline.apk` | `8b6d71b` | nothing, to compare with |
| `01_edges.apk` | `01fc934` | A, and B switched off |
| `02_high_and_light.apk` | `d8cfc11` | C and E |
| `03_trees.apk` | `aed8d85` | D and I |
| `04_measured.apk` | `dd1a213` (0.7) | the settings chosen from the measurements: FINE on LOW, mip levels, LOW's trees at 45 % |
| `05_grid.apk` | the commit "0.7.1" | H, first step |
| `06_repaired.apk` | `f739a0b` (0.7.2) | edge smoothing really runs |
| `07_spray.apk` | the commit "0.7.3" | spray with a grid, shorter view in rain |
| `08_shadow_test.apk` | `758d668` + the mesh (laptop branch `claude/shadow-test`); still calls itself 0.7.3 | the simple car shadow as a switch, off: plays like 07 |

To compare by hand: same GRAPHICS level, RESOLUTION on BALANCED, phone below 37 C, OPTIONS, BENCHMARK in each, and SHARE the result. 00 to 03 call
themselves 0.6, 04 calls itself 0.7. Installing one over another keeps the settings.

## Next steps

1. Find what the main thread does in rain at night with 20 cars (16 ms): spray, draw calls, uniforms. Then 07 against 06 in the same run (`--benchmark 9 --cars 20`).
   The far hills are 41,000 triangles on LOW and have no simpler copy: one needs the hidden map baked again (`--bake-hidden`).
2. D: the trees have little left to give (the row "no trees at all"); rather the other distant scenery.
3. G, H, I as in the brief.
4. Adreno phones: the same lists on the Nothing Phone (1) and the S23 Ultra.
