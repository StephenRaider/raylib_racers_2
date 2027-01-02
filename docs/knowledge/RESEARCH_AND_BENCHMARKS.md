---
name: Research, references, optimisation findings, raw data
---
# Research and benchmarks

Reports were first published as private claude.ai pages; copies are now in `docs/knowledge/reports/` (charts and pictures omitted; raw data in `mobile/docs/lab`) and the audit in `mobile/docs/audit/`. The scope document is `GAME_SCOPE.md`.

## Where the optimisation knowledge is (read before touching performance)
| What | Where |
|---|---|
| Ledger of every optimisation tried: bottleneck, measured, look, decision; FPS by build | `mobile/docs/OPTIMISATION.md` |
| Module A-I state, APK list, test tables, next steps | `mobile/docs/OPTIMISATION_PROGRESS.md` |
| Renderer audit 2027-01-02 (counts, status matrix, corrections, ranked plan) | `mobile/docs/audit/RENDERER_AUDIT_2027-01-02.md`, counters in `mobile/docs/audit/tools` |
| Raw lab data (CSV, logs, shots): decomposition of cost, presets, dust, compare runs | `mobile/docs/lab/` (`full_cool.csv`, `main.csv`, `sections.csv`, `presets/*`, `compare_*.txt`) |
| Methods: lab, bench, endurance, governor | `mobile/README.md` ("Measuring on a phone", "The lab", "Frame rate and picture size") |
| Later APK 06 raw files | LOW, HIGH, one car and LOW `grid2` runs from `72b6015` are already tracked in this checkout under `mobile/docs/lab/bench_06` |
| Handoff reconciled against code and local artifacts | `CURRENT_STATE_RECONCILIATION_2027-01-02.md`: current source, baseline limitations, car/shadow/baking status and recommended modules |
| Report copies | `docs/knowledge/reports/` (cost decomposition, presets, performance, rain plan, career plan, team book) |
| Screenshots, own-car pictures, liveries | the owner's Claude project folder; not in Git |

## Key findings so far (each with its source file)
- Pixel 8a cost decomposition (MEDIUM, 65% picture, 2027-01-01): see OPTIMISATION.md "What each part costs". Trees 33% of a MEDIUM day frame in the old measurements; cars are 68% of triangles with 20 cars; light is solved per pixel every frame.
- Presets (2027-01-02): LOW and MEDIUM run the same scene shaders (LEAN); HIGH roughly doubles MEDIUM's frame time (90% picture, ambient occlusion, 64-bit light); LOW saves 23-25% over MEDIUM. HIGH's distance blur never starts on a clear day (bug-like, see BUGS).
- Dust off track cost 18.3 ms/frame with ~700 lit puffs; now 1.2 ms (`17ccca0`).
- Step results per module in the progress file (A: FINE for 4x MSAA; B mips; C HIGH waste; D trees; E plain light).
- FPS by build on the Pixel 8a: 47-87 FPS uncapped in all ten scenes at `9e1d427`, 0.78 GB; hot after 11-13 min on USB power, then 30 FPS.
- **20 cars moving, APK 06, 2027-01-02** (mean FPS: clear day / rain day / clear night / heavy rain night): LOW 60/58/80/61, MEDIUM 51/48/64/45, HIGH 50/42/68/37; one car MEDIUM 120/79/78/73. The floor and the cost of each part: progress file.
- 22 cars MEDIUM before module H: 43 FPS day, 22 rain night (standing, no opponents' driving/physics).
- Friends' phones (anonymous): Adreno 619 LOW 8 FPS (not targeted); Adreno 642L MEDIUM 26 FPS dry, 15-18 wet/dusk/night (0.5.2 or older); Adreno 740 (S23 Ultra) had a blank 3D picture in 0.3 (fixed 0.3.1); Adreno 829 HIGH 46 FPS, rain/spray invisible (suspected depth-texture issue; SAFE GRAPHICS turns off the tile multisample shortcut). 3DMark Wild Life Extreme: Nothing Phone (1) 692, Pixel 8a 2466, S23 Ultra 3645, S25 Ultra 5900.
- Adreno phones: nothing of the optimisation modules has been measured on them.

## Mobile Racing Visual Optimization Guide (2027-01-02)

Suggestions only, reviewed against 0.7.3 (`2ad8d6b`). No changes or new trials. Lab keys below are settings for a lab list. Older Pixel 8a data in `mobile/docs/lab/main.csv` covers several removal tests and a 512 car map. A removal test shows the cost of the existing effect. Any replacement needs its own comparison.

| Guide idea | Current path and quickest useful check |
|---|---|
| Rain-light streak on wet road | `prepareWeather` adds flashing rear lights. The road streak quad needs a small prototype. Preserve flash timing and check slopes, occlusion and overlap. |
| Packed wetness and simpler reflections | `groundMap` packs drying, water retention and height alongside floodlight data. `gfx.cpp` uses filtered sky plus wet reflections. Try `shader=NO_WETMIRROR` to isolate the extra layer. Matcap or single-lookup wet shading needs shader work. |
| Speed FOV and edge streaks | Dynamic follow already widens with speed in `apps/viewer/dynamic_cam.hpp`. LOW already disables motion blur. MEDIUM can compare `blur=0` in motion, though older tests showed little benefit. Speed streaks would be new. |
| Halo sprites instead of bloom | Lamp and rear-light halos already run separately. First try `bloom=0 halos=1` at dusk and wet night. Check sun glow separately. Compact R11G11B10F and RGBA8 both use 32 bits per pixel. No automatic halving of bandwidth. |
| Baked scenery and tight car shadows | Terrain ambient shade exists. Directional scenery bake, restricted caster list and projected chassis/wing cards remain open. Compare `carmap=512` and `carmap=256` against MEDIUM 1024. Coverage stays 24 m and 512 or below also selects rougher casters. This tests the combined tradeoff. |
| Opaque trees and distant fence ribbons | Existing instanced tree LODs and cutout fences differ from these proposals. `hide=trees` and `hide=barriers` give coarse cost checks. The latter includes barriers. Both replacements need new geometry or materials. Check ribbon blending cost. |
| Three or four spray sprites per rear wheel | 0.7.3 prioritises nearby spray with area and distance budgets. A per-wheel cap needs code. `spray=0` isolates drawing in the lab. Compare hard braking in a wet corner in motion for spikes and visibility. |
| Scene scale, native HUD, mip control and batching | Already separate, with sharpening, mip modes and grouped scenery. Compare lab `scale=50` and `sharpen=0` independently. Inspect grain and HUD in motion. Count actual GL calls for barrier ranges using audit tools. |

The proposed LOW 50%, MEDIUM 60–65%, HIGH 65–85% tiers are optional comparisons. Existing defaults are 60/65/90% of 1080 lines before overrides. For future tests compare fixed views and moving frame times including P99 on the same build and device. The guide's visual percentage and low-end gains are unverified.

## Car shadow geometry proposal (2027-01-02)

Owner prioritised shadows first. Research only. At 0.7.3 see `CarRender::drawShadow` in `apps/viewer2/car_render.cpp` and the fine/moving tests in `renderer2.cpp`. The far car caster already merges parts. It still uses about 22k triangles. The day audit counts about 123k in the close pass and 373k from cars in the near map. The 0.7.2 Pixel grid2 comparison in HANDOFF confirms the total. Reducing depth texture size alone leaves most geometry intact.

Earlier experiment found in `mobile/docs/lab/sections.csv`, Pixel 8a MEDIUM 0.6, standing 22 cars, day, first two untimed-by-GPU rounds. Total shadow triangles fell from 952.9k to 40.8k with `carshadow=box`. Frame medians were 18.303 and 19.113 ms versus repeated defaults of 18.638–19.446 ms. No clear large time gain. Current 20-car moving results with dedicated proxies remain unknown.

* [Epic proxy geometry](https://dev.epicgames.com/documentation/unreal-engine/proxy-geometry-shadows-in-unreal-engine) documents hidden simplified casters. First trial here would keep the existing map resolution and close casters, replacing only distant car silhouettes with a closed, position-only era mesh. Then try separate close proxies. Compare low sun and wheel contact, self-shadow leaks, walls, adjacent cars and moving transitions.
* [SuperTuxKart source](https://github.com/supertuxkart/stk-code/blob/master/src/graphics/shadow.cpp) fits a textured quad using suspension information. [FFX Runner developer notes](https://ffxrunner2.ffx.it/blob-shadow/) describe aligning contact shade to ground even in shade. For our banked circuit sample road heights near each tyre. A road-only patch misses vertical receivers. Preserve nearby real shadows, wet reflections and underside shading.
* The proposed shared directional atlas is our experiment. Compare against the proxy with a matched footprint and sun direction. At night try contact only for distant cars under floodlights. Exclude replaced cars from both the near draw and its moving test so scenery caching can resume. Keep `lampShade`, `carOcclusion` and wet reflection inputs distinct. [EA on Real Racing 3](https://www.ea.com/en-gb/amp/news/under-the-hood-how-real-racing-3-gets-its-motor-running) confirms scenery shadows received by cars, leaving car caster geometry unspecified.

Example budgets for three close and seventeen other cars, one submission each. Three 4k proxies and seventeen 600-triangle proxies total 22,200 triangles. Replacing those seventeen with single quads gives 12,034. These are design calculations. Check actual per-pass counts, CPU/GPU time, P99 and screenshots using the same moving 20-car route on Mali and Adreno before picking a default.

### Method B PC visual trial, 2027-01-02

Run `python tools/shadowlab/build.py D:/rrgo_shots/shadow32` with numpy, trimesh and Pillow. Open the generated `shadow32.html` locally in a WebGL 2 browser. It embeds the Thornbury GLBs as mesh data and textures, plus project tarmac. No server needed. Local captures in the same folder are day.png, low.png, sample.png and detail.png.

The standalone test projects the body, closed DRS flap and wheels onto flat ground. Left uses a fresh 1024² silhouette at the exact angle. Right samples a 2048×4096 R8 atlas generated at page load, 32 azimuths at 11.25° spacing for each of 12°, 22°, 38° and 60° elevation. Each 256² mask blends linearly with the next azimuth. Both views share simplified contact and lighting. No runtime driver, uneven receivers, self-shadowing, traffic or production renderer. This evaluates the footprint only.

Checked in headless Chrome on PC. At 67.5° azimuth and 22° elevation the silhouette is close with some fine detail lost. At half steps, especially 106.875° and 12° elevation, the shadow visibly splits near the outer edge. Use Halfway, On sample, Shadow only and Rotate sun to inspect. Rotation and the 0°/360° match checked. Owner visual review pending before any performance work or integration.

### Method A PC visual trial, 2027-01-02

The owner preferred trying a shadow mesh after reviewing the atlas. Generate the test with `python tools/shadowlab/build.py D:/rrgo_shots/shadow-proxy-final "C:/Program Files/Blender Foundation/Blender 3.6/blender.exe"`. Open `shadow-proxy.html` or the local `method-a-rotation.mp4` capture. The left view projects the full Thornbury mesh. The right projects a simplified body, beveled tyre meshes and the original closed rear flap, all at the same exact sun angle. Each side uses a 1024² silhouette with the same filter. The visible cars are identical.

The caster count in this scene falls from 51,102 to 2,503 triangles. The rear-wing shadow still has a thin extra opening in some views, and the tyre outline is simpler. The scene covers a flat road with one stationary car. Runtime FPS and shadows on other cars or walls remain unmeasured.

The follow-up adds a 945-triangle caster beside the original 2,503-triangle proxy and full 51,102-triangle reference. It removes small disconnected body parts, flattens nearly planar details and uses fewer tyre segments. The 945-triangle shadow has a wider gap near the rear wing at 22° sun height. It retains the broad footprint at 38°. Generate the three-way scene with the same build command and output folder `D:/rrgo_shots/shadow-three`. Local captures include `day.png`, `low-sun.png` and `shadow-comparison.mp4`.

The 963-triangle revision restores the rear wing's main plane, beam and endplates, plus the floor and diffuser roof, with 18 two-sided triangles. At 22° sun height, the average area missing from the full silhouette fell from 23.7% to 16.5% in a CPU mask comparison over 24 directions. This includes parts of the shadow hidden by the visible car. A physical opening under the rear wing is retained. `D:/rrgo_shots/shadow-panels/panels-compare.html` and `shadow-comparison.mp4` show full, 945 and 963 side by side.

The 999-triangle revision addresses two marked gaps seen around 275° azimuth at 22° elevation. It adds 36 triangles for simplified nose/tub and engine-cover hulls and a sidepod shoulder panel. The rear shadow reconnects and the front gap narrows. Some of the front outline and suspension detail remain simplified. A matching still, rotating clip and full/963/999 viewer are in `D:/rrgo_shots/shadow-approved-view`.

## External references
- FXAA idea (our own implementation); SMAA omitted: Adreno 540 study, 43 vs 60 FPS (Técnico Lisboa abstract linked in OPTIMISATION_PROGRESS.md).
- D_GGX from Filament (Apache 2.0, in `CREDITS.md`); raylib 5.5; Arm astc-encoder (Apache 2.0). Driver model "Race Car Driver - Low Poly" by tomkart (CC BY 4.0, credit needed).
- GRID Autosport mobile UI: public videos only, `mobile/docs/GRID_MOBILE_UI_REFERENCE.md`. Handling tuned by feel; never reverse engineered.
- Car models for reference only (Sketchfab, creator "Dave Love"/@Tyler_Dave): licences unreliable (Assetto Corsa/ripped textures); nothing downloaded into the repo.
- Rain physics plan and stages: see `STATUS.md` (PR 14); broadcast TV/director research is summarised in `docs/visual_overhaul/MASTER_PLAN.md`.
