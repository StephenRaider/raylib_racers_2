# Raylib Racers GO: renderer audit

Jan 2, 2027 · @Jyotiraditya

## Findings in short

1. **Cars are the biggest block of geometry.** With 20 cars, they and their shadows are 68% of 1.55 million triangles and 87% of the uniform uploads. A car far away still costs about 22,000 triangles; your budget is 500 to 2,000.
2. **Light is solved per pixel, every frame,** although the circuit, the sun and the lamps are fixed. Sun shadows of scenery are not baked.
3. **Culling works.** Objects outside the view or behind hills are left out before drawing. Trees are truly instanced. These are not the main problem.
4. **The new edge smoothing never ran** in the builds of 2 January. This is my fault and is repaired in the branch. The speed-up from leaving out the old smoothing is real; the cost of the new one is unknown.
5. **LOW is not yet a light renderer.** It draws 1.37 million triangles against MEDIUM’s 1.55 million, in almost as many calls.
6. **Your shadow atlas was never tested.** Combined with decals it deserves a real trial.
7. **No figure so far describes a race.** Nearly all tests stood still, and the game has no opponents yet.

**To decide together:** first measure the repaired build with 20 cars and find the ceiling with the minimum-cost experiment. Then choose between car shadows as decals (rank 2), proper car meshes (rank 3) and baked sun (rank 5).

In this report, *measured* means on a Pixel 8a, *counted* means on the test computer running the phone’s code, and *estimate* or *calculated* means neither.

## Phone results after the audit (2 January, APK 06, 20 cars)

- MEDIUM with 20 moving cars: 40 to 55 FPS in rain by day, 42 to 49 in heavy rain at night, 49 to 73 in the dry. The 30 FPS target is met on average, without opponents' driving or physics.
- The repaired edge smoothing costs 0 to 2 ms.
- **Correction to section 12:** with a full grid in rain at night the processor is the limit, not the pixels: 14.9 of 21.5 ms remain with 5 % of the pixels. Work per car and spray come first there.
- Floor by day on MEDIUM: 8.8 ms with plain colours and 20 cars, 5.3 ms with one car.

Tables: `mobile/docs/OPTIMISATION_PROGRESS.md`.

## 1. Current state

| Item | State |
| --- | --- |
| Newest code | `fe42e0d` on `claude/project-thread-hm3vje`. It is 0.7.1 (`a4e0419`) plus one repair, see below |
| Newest APK | `05_grid.apk`, 0.7.1, built without errors on the laptop. **It has never run on a phone** |
| Newest APK that ran on the Pixel 8a | `03_trees.apk`, in standing test scenes |
| On the Pixel when last connected | `00_baseline.apk` |
| Checks | 39 of 39 desktop tests pass on `fe42e0d`; the phone program builds for the test computer |

**Fault found by this audit.** The new edge smoothing (QUICK, FINE) has not run in any APK from 01 to 05. `setPost()` in `renderer2.cpp` started each frame with fresh settings and dropped the value that `fitTargets()` had just set. The old 4x multisampling was off as well, so those builds have no edge smoothing. The step that enlarges the picture with sharpening was lost in the same way ever since it was written (`2badfcd`). A log line in a test copy showed it: `edges 0`, `up 0` before, `edges 2`, `up 1` after the repair. The repair is in `fe42e0d` and in no APK.

### What is in which build

| Change | 0.7.1 APK | Notes |
| --- | --- | --- |
| 4x multisampling off | In use, all levels | Measured on the Pixel |
| Edge smoothing of the finished picture | Present, never ran | Repaired in the branch only; cost unknown |
| Mip levels for surfaces | LOW everywhere; MEDIUM and HIGH all but the tarmac | LOW’s mode measured, the MEDIUM/HIGH mode not |
| Simpler light for scenery | LOW; trees on all levels | Measured |
| Trees simpler sooner | LOW 45%, MEDIUM 85%, night ×0.55 | LOW’s 45% not measured |
| Cars simpler sooner, far ones in fewer parts | All levels | Not measured on a phone |
| Hidden-by-land map | All levels | Counts proven, no frame-rate gain shown |
| Ambient occlusion, 64-bit light | Off on all levels, switch kept | Measured on HIGH |

### The pipeline

*Diagram: One frame on MEDIUM, 20 cars, by day: 793 calls, 1.55 million triangles (One frame on MEDIUM: passes, calls and triangles)*

Processor: what to draw · Distance, view and hidden-by-land tests; trees gathered per tile and level; cars by one box each\
1\. Car shadow map · 1024 square, 24 m · 27 calls, 123k\
2\. Near shadow map · 2048 square, 110 m · 60 calls, 411k\
3\. Scenery, trees · forward, near to far · 332 calls, 456k\
4\. Cars · same picture as 3 · 310 calls, 552k\
5\. Sky, smoke, spray · soft clouds half size · 5 calls, 1.5k\
6\. After-effects · motion blur, glow, tones (then smoothing, enlarging) · 13 calls, 24 picture switches\
7\. Dials and buttons · full screen size · 46 calls, 588 kB sent

It is a forward renderer on OpenGL ES 3: each surface is lit as it is drawn. The far shadow map is drawn once on LOW and MEDIUM and then reused. Light is kept in a 32-bit format (R11F\_G11F\_B10F) with a 24-bit depth texture.

## 2. Visibility: what is not drawn

The game does leave objects out **before** they reach the graphics chip. The code is in `TrackScene::gather`, `draw` and `drawTreesNear` (`track_scene.cpp`), `Renderer::inView` (`gfx.hpp`) and `HiddenMap` (`hidden.cpp`).

| Test | Done? | How |
| --- | --- | --- |
| Outside the view | Yes, on the processor | First the box of a whole mesh group, then clusters of up to 96 to 200 triangles, about 14 m. Trees per tile, then per tree. Cars by one 3.6 m box |
| Too far | Yes | Crowd 260 m, props 420 m, bushes, and the fog’s range |
| Hidden by hills | Yes, worked out beforehand | For each 20 m of track and each ground square: the height below which the land hides everything. 1.1 MB |
| Hidden by buildings, barriers, trees or cars | **No** | The graphics chip may still reject such pixels by depth |
| Too small on screen | **No** | A tree far away is still one flat card of 2 triangles |
| Queries to the graphics chip, hierarchical depth | **No** |  |
| Shadow casters outside the view | Handled | Shadow passes test against the light’s area and the swept view, not the camera’s view |

The hidden map switches itself off when the camera is over 3.5 m high or over 3 m beyond the barriers.

### Counts at s = 600 m, by day, MEDIUM, 2400 × 1080, 20 cars

|  | Looked at | Too far | Outside view | Hidden by land | Drawn |
| --- | --- | --- | --- | --- | --- |
| Scenery clusters | 15,601 | 1,089 | 5,505 | 2,374 | 6,633 |
| Trees | 56,944 | 0 | 22,262 | 463 | 34,219 |
| Bushes | 7,254 | 6,724 | 249 | 5 | 276 |

The loaded scenery has 1.85 million triangles, of which 311,000 are drawn. Trees are sent in tiles with a margin, so 42,421 tree instances are submitted for 34,219 that pass the test.

These figures are *submitted* work. How much of it the chip then throws away behind nearer surfaces is not measured: that needs Arm’s or Qualcomm’s own profilers.

**Judgement.** View and land tests work well and are not the main problem. What is missing is a screen-size test, barriers and grandstands as hiders, and hiding cars behind hills. Hierarchical depth on the chip is a poor fit for OpenGL ES here: it needs the previous frame’s depth read back or compute passes, and the processor test already has precomputed data for a fixed circuit.

## 3. Draw calls and triangles

**Earlier draw figures were too low.** The lab counted one draw per object and material. The phone gets one OpenGL call per visible stretch of a mesh (`drawRanges`, `gfx.cpp`), because the Pixel has no call that draws several stretches at once. This table counts the real OpenGL calls, taken on the test computer running the phone’s renderer.

### By scene, at 2400 × 1080

| Scene | Level | Calls | Triangles | Uniform uploads | Program changes |
| --- | --- | --- | --- | --- | --- |
| One car, day | MEDIUM | 432 | 568k | 1,681 | 362 |
| 20 cars, day | LOW | 750 | 1,368k | 8,630 | 944 |
| 20 cars, day | MEDIUM | 793 | 1,552k | 8,669 | 986 |
| 20 cars, day | HIGH | 797 | 1,717k | 9,623 | 1,070 |
| 20 cars, rain at night | LOW | 753 | 1,349k | 9,340 | 1,052 |
| 20 cars, rain at night | MEDIUM | 811 | 1,478k | 9,377 | 1,090 |
| 20 cars, rain at night | HIGH | 829 | 1,613k | 10,031 | 1,182 |
| 20 cars, forest | MEDIUM | 700 | 1,406k | 8,869 | 1,026 |
| 20 cars, start straight | MEDIUM | 736 | 1,318k | 8,612 | 954 |

Arm advises staying under about 500 calls a frame on OpenGL ES. **LOW draws almost as many triangles as MEDIUM**, so a weak phone gets little relief there.

### By pass: 20 cars, day, MEDIUM

| Pass | Calls | Triangles | Share of triangles | Uniform uploads |
| --- | --- | --- | --- | --- |
| Car shadow map | 27 | 123k | 8% | 27 |
| Near shadow map (about 373k of it cars) | 60 | 411k | 26% | 49 |
| Scenery | 302 | 310k | 20% | 779 |
| Trees and bushes | 30 | 146k | 9% | 100 |
| Cars | 310 | 552k | 36% | 7,549 |
| Sky, smoke | 5 | 1.5k | under 1% | 43 |
| After-effects | 13 | under 1k | under 1% | 114 |
| Dials and buttons | 46 | 8k | under 1% | 8 |

**Cars, with their shadows, are about 1.05 million of 1.55 million triangles (68%) and 87% of the uniform uploads.**

### Scenery by kind

| Kind | Calls | Triangles drawn | Triangles loaded |
| --- | --- | --- | --- |
| Ground | 74 | 97k | 982k |
| Road | 27 | 45k | 86k |
| Far land | 27 | 42k | 139k |
| Structures, grandstands | 30 | 29k | 96k |
| Signs | 20 | 21k | 44k |
| Barriers, fences | 35 | 19k | 146k |
| Kerbs | 13 | 15k | 33k |
| Paint | 10 | 15k | 28k |
| Crowd | 15 | 10k | 132k |
| Tyre marks | 4 | 9k | 15k |
| Buildings, glass | 34 | 5k | 74k |
| Props | 16 | 4k | 72k |

### Batching today

- **Trees are truly instanced.** 42,421 trees take 30 calls, not hundreds.
- Fixed scenery is merged into large shared buffers; venue and tree textures are in atlases.
- **Cars are not instanced or batched.** A car takes about 15 calls and some 380 uniform uploads. Cars of one model share a mesh, and the livery is a texture.
- No texture arrays. State is sorted by pass and kind, not by program across kinds.
- Dials: about 590 kB of vertex data is sent each frame, for 8,000 triangles.

Suspension, wings and floor cannot be listed separately: each car file has them merged into one body.

## 4. Cars

Only the 2013 cars exist: 11 models. Figures are ranges over the models read, triangles per car.

| Part | Full | 2 cm copy | 5 cm copy |
| --- | --- | --- | --- |
| Body (suspension, wings, floor, cockpit) | 32,000 to 36,300 | 23,100 to 25,600 | 14,200 to 15,400 |
| Each wheel | 4,280 to 4,520 | 3,370 to 3,670 | 1,250 to 1,770 |
| Helmet | 4,820 | 1,670 | 398 |
| Driver’s body | 1,304 | 1,084 | 502 |
| Hands and arms | 1,452 | 256 | 256 |
| Steering wheel, DRS flap | 312 to 552 | about 265 | about 145 |
| **Whole car, about** | **58,000 to 61,000** | **41,000** | **22,000** |

With a full grid the average car on screen costs 27,600 triangles. The shadow copy drawn in the near map is about 21,000 to 22,700.

| Your budget | Today | Gap |
| --- | --- | --- |
| Player 20,000 | about 60,000 | Keep more for the player; one car is a small share |
| Near opponent 10,000 | 41,000 to 60,000 | 4 to 6 times over |
| Middle 5,000 | about 22,000 | 4 times over |
| Far 2,000 | about 22,000 | 11 times over |
| Tiny 500 to 1,000 | about 22,000 | 20 to 40 times over |

**Why it is stuck at 22,000.** `makeCoarse` (`car_render.cpp`) merges corners that fall into the same 2 or 5 cm cell. That keeps thin parts such as suspension arms and wing plates, and does not remove hidden insides. It was quick and safe, but it is not a proper simplification.

**What is realistic.** Properly simplified meshes of 10,000, 5,000, 2,000 and about 600 triangles, with detail kept in a normal map. With three cars near, six in the middle and ten far, cars would fall from 552,000 to roughly 200,000 triangles and their shadows from about 500,000 to under 100,000. This is an estimate from counts, not a measurement.

| Question | Answer |
| --- | --- |
| Chosen by size on screen? | Yes: by how many cm a pixel covers at the car |
| Stable when switching? | No hysteresis and no fade. Flicker at the limit is possible; not seen in stills |
| Shared parts across an era? | No. 11 separate bodies and wheel sets; 19 MB in all |
| Back sides skipped? | Yes, except leaves and thin sheets |
| Hidden insides removed? | No |
| Livery separate from shape? | Yes, textures |
| Vertex size | Position in its own stream; the rest as full floats (texture 8, normal 12, colour 4, tangent 16 bytes). Could be packed to about half |
| Index size | 32 bits; Arm advises 16 |

## 5. Trees and scenery

**What the tree change really did:** it picks the simpler copies that already existed at a shorter distance. It did not make any new kind of tree.

| Step | Triangles | Trees sent (s = 600, MEDIUM) |
| --- | --- | --- |
| Full | 174 to 314 | 20 |
| Half | 98 to 180 | 151 |
| Third | 54 to 104 | 321 |
| Lumps | 14 | 969 |
| One flat card | 2 | 40,960 |

The flat cards are 97% of the trees but 82,000 of 146,000 triangles. In rain at night, MEDIUM sends 99,000.

| Technique | State |
| --- | --- |
| Simplified 3D trees | Done, 3 steps plus lumps |
| Single card | Done, one view only |
| Crossed planes | Not as a separate step |
| Cards with several views (impostors) | Not done |
| One card for a group of trees | Not done |
| Backdrop mesh for the forest edge | Not done |
| Instancing | Done |
| Light baked into the leaves | Partly: colour and shade per vertex |
| Simpler shader | Done, all trees |
| Cheap cut-outs | Partly: cut by `discard`, drawn after solid surfaces |
| Overdraw measured | No |

Measured on the Pixel: leaving out all trees saves 16% on LOW by day, nothing certain on LOW in rain at night, and 7% in the forest scene. So new tree assets can gain at most that much on LOW. MEDIUM was only measured with the earlier build and 4x multisampling (33% and 28%), and has to be measured again.

**Other scenery.** Ground and far land have coarser copies by distance. Buildings, grandstands, barriers, signs and the crowd have **no** simpler copies: they are drawn whole or left out. The crowd ends at 260 m. At night trees switch sooner; fog shortens the range; rain simplifies nothing.

## 6. Lighting

Nearly all light is worked out **for every pixel, every frame** (`kPbrFS` and `kWeatherFS` in `gfx.cpp`).

| Step per pixel | Fixed or changing? | Pixel 8a cost, older builds |
| --- | --- | --- |
| Sun with highlight | Sun is fixed during a session | All lighting: 22 to 48% |
| Sky light from spherical harmonics, one set for the whole circuit | Fixed | With reflections 14 to 30% |
| Reflection of the sky picture | Changes with the view | Included above |
| Shadow reading, up to 3 maps with 4 looks each | Scenery fixed, cars move | 11 to 15% |
| Dark patch under each car: a loop over up to 12 cars, on **every** surface | Cars move | 8 to 13% |
| Lamp highlights, 3 to 12 lamps per pixel | Lamps fixed, view moves | 11 to 17% at night |
| Car shadows from lamps: cars × lamps × 3 boxes, ground within 160 m | Cars move | Not separated with a full grid |
| Car reflections on wet road, loop over up to 12 cars | Cars move | Wet road 10 to 17% |

These percentages come from standing scenes with one car and 4x multisampling. They overlap and must not be added.

**Why LOW still costs a lot.** LOW has simpler light for scenery and trees, a smaller picture and smaller shadow maps. Road, ground and cars still run the full chain above, and the number of triangles hardly falls.

### What is baked already, and what is not

| Technique | State |
| --- | --- |
| Soft shade (ambient occlusion) per vertex, land and trees | Baked |
| Sky light as spherical harmonics | Baked, but one value for the whole world |
| Blurred sky for reflections | Baked |
| Floodlight pools on the ground | Baked at start into the track map (`poolLight`) |
| Hidden-by-land data | Baked |
| Sun shadows of fixed scenery | **Not baked** |
| Bounced light, lightmaps, light probes along the track | **Not done** |
| Radiance transfer (PRT), reflection probes | **Not done** |
| Light per vertex for far things | **Not done** |

### Real Racing 3

EA’s own article says its night lighting relied on spherical harmonics, and that cars received shadows per pixel when passing trees and buildings. We use the same mathematics for the sky, but not its main benefit: **different light at different places**. The article gives no costs or data layout, so nothing more can be claimed about their method.

### Baking the sun

The circuit is fixed and each session has one sun position, so sun shadows of scenery can be stored. Sizes below are my calculations.

| Option | Storage | At run time | Limits |
| --- | --- | --- | --- |
| **Sun mask per scenario**: lit or not, 25 cm texels, 30 m each side of the track, 8 scenarios | about 3 MB each, 24 MB in all (ASTC 6×6) | One texture look instead of near and far map | Fixed sun positions; cars need their own shadows; upright walls need a mask of their own |
| **Same mask per vertex** for land further out and scenery | under 1 MB each | Free in practice | Coarse edges |
| **Horizon map**: height of the skyline in 16 directions | about 7 MB at 1 m, uncompressed | Two looks and a comparison, any sun position | Soft edges; poor for trees and fences |
| **Light probes along the track**: every 10 m, 3 across | about 0.1 MB per scenario | One blend per car on the processor | Cars only see changes every few metres |
| **Full lightmaps with bounced light** | tens of MB per scenario | One look | Needs new texture coordinates for all scenery; longest to build |

**My preference:** sun mask plus track probes, for day, morning, dusk and night. It fits a fixed circuit, keeps the look, and lets LOW drop the near and far maps for scenery. The possible gain is limited by what shadow reading costs: 11 to 15% in the old measurements. Radiance transfer is mainly for light that turns around an object and is not worth it here.

## 7. Shadows

| Map | Size LOW / MEDIUM, HIGH | Covers | Redrawn |
| --- | --- | --- | --- |
| Car map | 512 / 1024 | 24 m round the driven car | Every frame |
| Near map | 1024 / 2048 | 110 m | Every 2nd frame alone, **every frame once other cars are in it** |
| Far map | 2048 | Whole circuit | Once on LOW and MEDIUM; HIGH moves it along |

A pixel can read all three: 4 looks each in the car and near map, 1 in the far map. Simple surfaces take 1. The patch under a car is worked out per pixel, not drawn as a decal.

| Part | Pixel 8a, older builds |
| --- | --- |
| All shadows | 17 to 25% |
| Reading and filtering them | 11 to 15% |
| Drawing the maps | 1 to 9% |
| Maps of the other 21 cars | 0 to 5% |
| Patch under the cars | 8 to 13% |

**Reading shadows costs more than drawing them.** At night the near map still draws 373,000 triangles of cars. Whether that map is needed when floodlights dominate should be checked.

### Your shadow atlas

**It was never built or tested.** I measured only what the other cars’ shadow maps cost, 0 to 5% on a standing Pixel scene, and advised against it on that basis. That advice was too narrow, because the atlas could do more than replace those maps.

| Question | Answer |
| --- | --- |
| Contents | The shadow shape of one shared car per era, seen along the sun, for a range of sun directions and heights |
| Size, calculated | 9 directions (the car is symmetrical) × 4 heights × 256 × 128, one byte: 1.2 MB per era, before compression |
| At run time | One flat, soft-edged decal per opponent on the road |
| What it saves for sure | About 373,000 triangles in the near map, and the need to redraw that map every frame |
| What it can also save | The loop over 12 cars on every pixel, if the patch under the car goes into the same decal |
| What it does not save | Reading the near map for scenery. That takes the baked sun mask as well |
| Where it shows | Shadows on walls, on other cars and over kerbs. Cars within about 10 m should keep a real shadow |

So the atlas is worth building **together with** the decal patch and the sun mask. Alone, the evidence still says it gives little on the Pixel. On phones that struggle with triangles it may give more; that is untested.

## 8. Shared assets and the graphics chip

### Calculate once, store once, reuse

| Asset | Shared today | Would sharing save memory? | Would it save time? |
| --- | --- | --- | --- |
| Cars of one model | Mesh shared | Already | No: each is still drawn on its own |
| Wheels, helmet, driver across models | Separate copies in each file | Yes, several MB | Only if drawn as instances: 80 wheels could become a few calls |
| Era shadow shapes | Not done | Small | Yes, see section 7 |
| Trees | Shared and instanced | Already | Already |
| Scenery textures | Atlases, ASTC, 62 MB | Mostly done | Few changes left to save |
| Light | Sky shared; sun worked out per pixel | Costs storage | Yes, see section 6 |

### How the phone’s chip is used

| Point | State | Evidence |
| --- | --- | --- |
| Draw near things first | Two distance bands, then cut-outs | `track_scene.cpp` |
| Depth pass beforehand | None, as Arm advises |  |
| Overdraw | **Unknown** | No measurement |
| `discard` for leaves and fences | Used, drawn late | Arm advises to avoid it where possible |
| Low-resolution depth on Adreno | Should work for solid surfaces. Cut-outs cannot help in its first step (Mesa documentation) | Not measured |
| Textures | ASTC; `NEAREST` full size on the tarmac, mip levels elsewhere; anisotropic looks on part of the surfaces | `loadTextureSets` |
| Discarding old depth and colour | Done with `glInvalidateFramebuffer` | `gfx.cpp` 4047, 4061 |
| Switching pictures | 30 a frame, 24 of them in the after-effects | GL counter |
| After-effects | 8 to 14% on older builds | Measured |
| Shader branches | Many cases chosen per pixel; separate lean versions exist for some kinds | `gfx.cpp` |
| Precision | Medium precision in most light code; not checked line by line |  |
| Vertex data | 32-bit indices, full floats | `StaticMesh` |
| Calls and uniforms | 793 and 8,669 on MEDIUM with 20 cars | Section 3 |
| Data sent each frame | 634 kB dry, 940 kB in rain at night | GL counter |
| Objects created while driving | None seen in the code read; not traced on the phone |  |

**Does the desktop origin cost us?** Yes, in three places: one large shader that solves everything per pixel, car meshes made for desktop viewing, and many small passes after the scene. The basis is sound for phones: tile-friendly formats, no deferred buffers, instanced trees and culling before drawing.

A change to Vulkan is not needed first. It would make calls cheaper on the processor, but not the pixels, and that is where the Pixel’s time was found.

## 9. Minimum-cost experiment

**Feasible now, mostly without new code.** The lab already has switches for it. It needs the phone for about 15 minutes. It shows the ceiling, and is not a proposal for how LOW should look.

| Step | What is on | Switch |
| --- | --- | --- |
| 0 | 20 cars, plain colours, no shadows, no trees, no after-effects | `shader=UNLIT`, `leave`, `bloom=0`, `blur=0`, `cars=20` |
| 1 | plus sun and sky in their simplest form | `shader=SIMPLE` |
| 2 | plus shadows | `shader=SIMPLE_SHADOW` |
| 3 | plus trees | `trees` |
| 4 | plus the full light | normal shader |
| 5 | plus after-effects | defaults of the level |
| 6 | Step 0 with no cars, then 1, 5, 10 and 20 | `cars` |

Step 6 shows what each car costs the processor and the vertex stage. If step 0 is not far above 30 FPS on a weak phone, simpler light cannot save it and triangles and calls must fall first.

## 10. How good are the tests so far?

| Weakness | Affected |
| --- | --- |
| Car stood still in nearly all lab tests | All percentages. Standing still hides faults such as the lost road grain |
| Mostly one car | The shares of light, shadow and trees |
| The 20 or 22 cars are copies with no driver, physics or collisions | All grid figures. The game has no opponents yet |
| Hot phone: about 45% slower at 41 °C | Comparisons between runs. Within a run, old and new were alternated |
| Different builds compared | Older reports |
| Chip timers only in some rounds; frame time otherwise | Processor and graphics shares |
| One kind of chip (Arm Mali, Pixel 8a) measured in detail | Nothing may be carried over to Adreno |
| Counts come from the test computer | Calls and triangles are the same code, but timings there mean nothing |

### The benchmark to use from now on

1. The car drives the same 90 seconds by autopilot, from a grid start through the forest to the long straight, with 20 cars on the road around it.
2. Three conditions: day, rain by day, rain at night. Each level at its own picture size, plus one run at a fixed size.
3. Order old, new, new, old. Start below 36 °C, note temperature at start and end.
4. Record median, slowest 1% and share of frames over 33.3 ms, with chip time and main-thread time apart.
5. Add opponents’ driving and physics as soon as they exist. **Until then no result may be called a race result.**

| Phone | Role | Today’s data |
| --- | --- | --- |
| Pixel 8a | Target: 30 FPS, 20 cars, MEDIUM, all conditions | Detailed, standing |
| Nothing Phone (1) | Adreno, middle | 0.5.2, MEDIUM, one car: 26 FPS dry, 15 to 18 in wet or night |
| Redmi Pad SE | Stretch | None |
| S23 Ultra | Adreno, fast | Picture fault found and fixed; no clean figures |

## 11. Status matrix

Measured benefits are from the Pixel 8a in standing scenes, one car, unless noted. Effort: S up to a day’s module, M several modules, L a new part of the pipeline.

| Technique | Status | Active presets | Source-code evidence | Measured benefit | Visual impact | Implementation effort | Reason for delay |
| --- | --- | --- | --- | --- | --- | --- | --- |
| View culling | IMPLEMENTED AND VERIFIED | All | `gather`, `inView` | Counted: 5,505 of 15,601 clusters left out | None | Done |  |
| Hidden by land | IMPLEMENTED AND VERIFIED | All | `hidden.cpp` | Counted: 2,374 clusters; no FPS gain shown | None | Done |  |
| Hidden by buildings, barriers | NOT IMPLEMENTED |  |  |  | None | M | Overlooked |
| Cars hidden by hills | NOT IMPLEMENTED |  | cars only pass `inView` |  | None | S | Overlooked |
| Screen-size culling | NOT IMPLEMENTED |  |  |  | Low | S | Overlooked |
| Tree instancing | IMPLEMENTED AND VERIFIED | All | `drawTreesNear` | Counted: 42,421 trees in 30 calls | None | Done |  |
| Trees simpler sooner | PARTIALLY IMPLEMENTED | All, strongest on LOW | `treeReach` | LOW 5 / 11 / 4.5% (day / rain night / forest), at an earlier setting | Low | Done | New tree kinds not reached |
| Tree impostors, groups, backdrops | NOT IMPLEMENTED |  |  | At most 16% on LOW | Medium | L | Offline assets; low ceiling |
| Car copies by 2 and 5 cm cells | IMPLEMENTED BUT NOT BENCHMARKED | All | `makeCoarse`, `a4e0419` |  | Low | Done | Phone not connected |
| Proper car LOD meshes | NOT IMPLEMENTED |  |  |  | Low if done well | M | Offline assets. I chose the quick way first |
| Cars merged or instanced | NOT IMPLEMENTED |  | `bindMaterial` |  | None | M | The true call count was not known |
| 4x multisampling off | IMPLEMENTED AND VERIFIED | All | `kTiers` | LOW 35 / 32 / 20%, MEDIUM 29 / 29 / 21% | Stair steps until the repair ships | Done |  |
| QUICK, FINE smoothing | IMPLEMENTED BUT NOT BENCHMARKED | All, **branch only** | `kEdgeFS`, `setPost`, `fe42e0d` | Unknown; earlier figures withdrawn | Better edges | Done | My fault, found today |
| Sharpened enlarging | IMPLEMENTED BUT NOT BENCHMARKED | All, **branch only** | `upscale_`, `fe42e0d` | Unknown | Crisper | Done | Same fault |
| Mip levels, LOW | IMPLEMENTED AND VERIFIED | LOW | `gMips` = 2 | 12 / 16 / 16% | Road grain lost in motion | Done |  |
| Mip levels but tarmac | IMPLEMENTED BUT NOT BENCHMARKED | MEDIUM, HIGH | `gMips` = 4 |  | None seen | Done | Phone not connected |
| Plain scenery light | IMPLEMENTED AND VERIFIED | LOW; trees on all | `LITE_KIND` | LOW in rain at night 29%; no clear gain by day or in the forest | Low | Done |  |
| Light per vertex for far things | NOT IMPLEMENTED |  |  |  | Low | M | Not reached |
| Ambient occlusion (SSAO) | IMPLEMENTED BUT DISABLED | None | `Tier.ao` | Off saves 30 / 13 / 27% on HIGH | Medium | Done |  |
| 64-bit light | IMPLEMENTED BUT DISABLED | None | `compact` | Off saves 14 / 5 / 11% on HIGH | Very low | Done |  |
| Baked shade per vertex | IMPLEMENTED BUT NOT BENCHMARKED | All | `track_scene.cpp` 1057 |  | Good | Done |  |
| Baked floodlight pools | IMPLEMENTED BUT NOT BENCHMARKED | All | `poolLight` |  | Good | Done |  |
| Baked sun masks | NOT IMPLEMENTED |  |  | Ceiling 11 to 15% | Low | L | Offline assets; awaiting your choice |
| Horizon map | NOT IMPLEMENTED |  |  |  | Low | M | Alternative to the masks |
| Light probes along the track | NOT IMPLEMENTED |  | one set `sh` for all |  | Better cars under trees | M | Offline assets |
| Lightmaps with bounced light | NOT IMPLEMENTED |  |  |  | Better | L | Major change |
| PRT, reflection probes | NOT IMPLEMENTED |  |  |  |  | L | Poor fit, see section 6 |
| Nearest lamps only | PARTIALLY IMPLEMENTED | 3 / 6 / 12 | `prepareWeather` | Lamps 11 to 17% at night | Low | M | Per frame, not per place |
| Era shadow atlas | NOT IMPLEMENTED |  |  | Opponents’ maps 0 to 5% | Low | M | I advised against it; too narrow, see section 7 |
| Car patch as decal | NOT IMPLEMENTED |  | `carOcclusion` | Ceiling 8 to 13% | Low | M | Ranked later than smoothing; not reached |
| Near map every 2nd frame | PARTIALLY IMPLEMENTED | All, only when alone | `nearEvery` |  | None | Done | Cars move in it |
| Far map drawn once | IMPLEMENTED BUT NOT BENCHMARKED | LOW, MEDIUM | `farWhole` |  | None | Done |  |
| Atlases, ASTC | IMPLEMENTED AND VERIFIED | All | `packed` | Memory: a quarter or less | None | Done |  |
| Texture arrays | NOT IMPLEMENTED |  |  |  | None | M | Small expected gain |
| Packed vertices, 16-bit indices | NOT IMPLEMENTED |  | `StaticMesh` |  | None | S | Overlooked |
| Lighter dials upload | NOT IMPLEMENTED |  | GL counter |  | None | S | Overlooked |
| Wet road LOD | PARTIALLY IMPLEMENTED | LOW, MEDIUM | lean shader | Wet road 10 to 17% | Medium | M | Your answer on LOW is open |
| Minimum-cost renderer | EXPERIMENTAL | Lab only | `UNLIT`, `SIMPLE` |  | Test only | S | Needs the phone |
| Mip levels on the tarmac, MEDIUM | TESTED AND REJECTED |  | pictures in motion | 7 to 15% | Grain wiped out |  | Rejected for its look |
| Overdraw | UNKNOWN — REQUIRES INVESTIGATION |  |  |  |  | S | Needs Arm’s profiler |
| Anything on Adreno | UNKNOWN — REQUIRES INVESTIGATION |  |  | Two friends’ benchmarks |  | S | Hardware |

**In plain words:** the largest items left open were mostly not blocked. I took the switches that were quick and could be undone first, and left the work that needs new baked files or car meshes for later. Four small ones I simply overlooked.

## 12. What to do next, ranked

Gains are ceilings from older standing tests or plain estimates. None is a promise.

| Rank | Work | Possible gain | Look | Effort |
| --- | --- | --- | --- | --- |
| 1 | Measure the repaired build with 20 moving cars, plus the minimum-cost experiment | Shows the truth |  | S |
| 2 | Patch under cars as decals, with the era shadow atlas | Patch 8 to 13%, maps 0 to 5%; 373k triangles | Nearly the same | M |
| 3 | Proper car meshes: 10k, 5k, 2k, 600 | 350k triangles; the cars cost 12 to 16% in all on the Pixel | Nearly the same | M |
| 4 | One material and one call for most of a car | Most of 7,500 uniform uploads and some 200 calls; processor time | Same | M |
| 5 | Baked sun masks, 4 scenarios first | Up to 11 to 15% | Same or better | L |
| 6 | Night and wet: lamps chosen by place, cheaper reflections | Part of lamps 11 to 17% and wet road 10 to 17% | To be judged | M |
| 7 | Light probes for cars | Mostly better looks | Better | M |
| 8 | Tree groups and forest backdrop | At most 16% on LOW | To be judged | L |

**Quick work** beside these: cars hidden by hills, screen-size culling, packed vertices, lighter dials.

**Two kinds of phone, two limits.** On the Pixel, pixels are the main cost: 20-odd cars are most of the triangles but cost only 12 to 16% of the frame in the old test. So ranks 2, 5 and 6 matter most there. Weak phones may be held back by triangles and calls instead, where ranks 3 and 4 matter most. That is a hypothesis; step 6 of the experiment tests it.

### Plans for the top four

| Work | How | Proof |
| --- | --- | --- |
| 1. Measure | New APK from `fe42e0d`. Lab list `grid`, then the moving benchmark, old and new alternated | Median, slowest 1%, frames over 33.3 ms in day, rain, rain at night |
| 2. Decals and atlas | Tool renders one era car along 9 × 4 sun directions. Opponents beyond 10 m leave the shadow maps. The 12-car loop goes from all shaders | Switch on and off in one run; pictures on slopes, kerbs, near walls |
| 3. Car meshes | Simplify offline with an openly licensed tool (meshoptimizer, MIT), remove hidden insides, bake detail into normal maps, switch with hysteresis | Count triangles; pictures at the switching distance; 1 to 20 cars |
| 4. Fewer calls | Body, wheels and driver share one material table; wheels as instances | Calls and uniforms by counter; main-thread time on the phone |

**About your target,** 30 FPS with 20 cars on MEDIUM in all conditions: the old build reached 43 FPS by day and 22 in rain at night with 22 cars. Without multisampling, one car in rain at night went from 19.7 to 13.9 ms. The target therefore looks within reach, but it is **not proven**: smoothing, moving cars and opponents’ physics all come on top.

## 13. Corrections to my earlier reports

1. **“FINE smoothing costs nothing measurable.”** Wrong: it was not running. Comparisons of FINE at 75 and 80% picture size are withdrawn too.
2. **The sharpened enlarging** was described as in use. It never ran.
3. **Draw counts** (“561”, “711 to 412”, “about 770”) mixed objects and real calls. Use section 3.
4. **“42% fewer draws” in 0.7.1** counts objects, not OpenGL calls.
5. **“Mip levels keep the road’s grain”** was true only standing still.
6. **The tree work** was called an optimisation of trees. It only switches existing copies sooner.
7. **The shadow atlas** was judged from the cost of shadow maps alone. It was never tested.
8. **“22 cars” tests** had no opponents’ driving, physics or sound.
9. **The driven car’s sharp shadow** went to the car ahead when others were near, in all builds before 0.7.1.

## 14. Sources

- [Arm GPU Best Practices, rev. 3.4](https://documentation-service.arm.com/static/67a62b17091bfc3e0a947695?token=): calls per frame, culling, index size, cut-outs, no depth prepass
- [EA: how Real Racing 3 gets its motor running](https://www.ea.com/news/under-the-hood-how-real-racing-3-gets-its-motor-running): spherical harmonics at night, shadows on cars
- [Mesa: low-resolution depth on Adreno](https://docs.mesa3d.org/drivers/freedreno/hw/lrz.html)
- [Horizon mapping](https://en.wikipedia.org/wiki/Horizon_mapping); further reading, not read in full: [Ambient Aperture Lighting](https://advances.realtimerendering.com/s2006/Chapter8-Ambient_Aperture_Lighting.pdf)
- Qualcomm’s own guide could not be read: its pages need a browser with scripts. Khronos and Android guides were not consulted.
- Counters: `mobile/docs/audit/tools` in the repository. Phone figures: `mobile/docs/OPTIMISATION_PROGRESS.md` and `mobile/docs/lab`
