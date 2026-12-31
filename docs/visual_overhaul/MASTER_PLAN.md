# Broadcast-realism visual overhaul: master plan and project state

Brief: the "Raylib Racers broadcast-realism visual overhaul" prompt (neutral F1 TV look, every circuit, render-only,
event-screen performance). Reference pack is research-only and is NOT stored in the repo.
This file is the recovery point for future sessions: update the status tables as work lands.

## Ground rules (from the brief)
- Render-only. No change to `src/` (but for viewer flags in `src/core/config.*`), `bots/`, `include/rr/`, physics, tracks (`tracks/*.trk`), collision, replay. Headless (`rr_race`) untouched.
- No new runtime engine, no RT/SSR/volumetrics. Raylib/OpenGL 3.3 + the existing `gfx::Renderer` (`apps/trackview/gfx.cpp`).
- Only legally reusable assets (CC0 / permissive), each logged in `ASSET_MANIFEST.md`. No broadcast imagery in-game.
- Every milestone: plan -> implement -> real in-engine screenshots -> independent critique -> technical review -> revise.

## Roles (functional, spawned on demand, not all at once)
Technical Director, Art Director, Rendering Engineer, Environment Artists (per circuit), Asset Acquisition, Performance Engineer,
Broadcast Director, QA, Independent Visual Critic. The critic never reviews its own work and compares screenshots to the references.

## Audit (Phase 0), measured on the dev container
Hardware: 4 vCPU, 15 GB RAM, no GPU. Rendering is Mesa software GL under `xvfb-run`, so frame times are NOT representative of event hardware.
- Build: cmake Release, `rr_viewer2` builds; `ctest` 38/38 pass (before and after milestone 1).
- Headless throughput: `rr_race --track spa --laps 5` with 8 racingline cars, 8.3 s wall.
- Real GPU (user's laptop): RTX 3060 Laptop (driver 32.0.15.6607) + AMD iGPU, Ryzen 7 6800HS, 15 GB, 1080p. Release/MSVC, `--bench 40`, 11 racingline cars, vsync off, discrete GPU forced.

| Scene | avg FPS | 1% low FPS | p99 ms | max ms |
|---|---|---|---|---|
| Spa TV cam, look 3 | 59.2 | 33.7 | 21.2 | 98 |
| Spa TV cam, look 4 | 54.9 | 27.0 | 25.0 | 158 |
| Monza TV cam, look 3 | 61.8 | 39.0 | 18.9 | 105 |
| Monza TV cam, look 4 | 59.7 | 33.4 | 21.7 | 121 |
| Spa heli cam, look 4 | 46.7 | 16.1 | 55.3 | 132 |

  GPU peaked 86-100% (1 s samples). Not yet measured: VRAM, GPU vs CPU split, load time. Headless: 7.4 s (8 cars, 5 laps, Spa) on the laptop.
  **Finding: the existing renderer already misses 1080p60 with lows of 16-39 fps, before any new content.** Perf work (profile passes: 2 cascades, SSAO, DoF taps, bloom, MSAA 4x) is now a priority and gates milestones 4+.
  Look 4 costs 1-4 fps more than look 3 (tighter DoF/bloom settings differ); to be profiled.
- Software-GL (container) screenshots take about 25 s each.
- Screenshot recipe: `xvfb-run -a -s "-screen 0 1920x1080x24" build/rr_viewer2 --track T --car racingline x6 --no-menu --mute --camera N --look L --width 1920 --height 1080 --screenshot out.png --at 25`
- Baselines: `shots/baseline_contact_tv_heli.jpg` (10 tracks, TV cam row then heli row).

### What already exists (do not redo)
PBR + clear-coat, SH9 sky + HDRI skies (3), 2 shadow cascades, 4x MSAA HDR, ACES, bloom, SSAO, DoF, motion blur,
haze, sun glare, instanced trees with LOD, baked terrain AO, tyre smoke. See `/plans/graphics_realism_plan.md` notes in project files.

### Findings vs the references
1. Existing looks are moody: dark, high contrast, warm/cool split, strong vignette, wide DoF/haze blur. TV frames are bright, neutral, crisp.  -> milestone 1 (done).
2. Environments are the largest gap. Most circuits are open grass with sparse conifers: few grandstands, no pit/paddock architecture on most tracks,
   thin barrier variety, no sponsors boards, no crowds, no distant skylines/mountains, flat horizon. Reference frames are dense with infrastructure.
3. Heli/overview shows regular horizontal banding stripes on terrain (mow-stripe/tiling), repeated texture patterns.
4. Only daylight skies exist: no rain/wet, dusk or night presets. No spray, wet road, floodlights.
5. Sky set is 3 HDRIs; no per-track weather/time presets.

## State (2026-12-31)
| Work | Status | Where |
|---|---|---|
| Broadcast look (`--look 4`), the default since 2026-12-31 | done | `gfx.cpp`, `renderer2.cpp` |
| Weather and time presets | done | `PRESETS.md`, `assets/presets` |
| Ground, kerbs, rubber, grass, trees, skies | done | `gfx.cpp`, `track_scene.cpp`, `tools/bake_trees.py` |
| Trackside kit and venue files, all 10 circuits, own kerb colours and landmark each | done | `VENUES.md`, `assets/venues` |
| Replaceable advertising boards | done | `assets/branding/README.md` |
| Trackside TV cameras, helicopter, director | done | `tv_cameras.hpp`, `occluders.hpp` |
| Liveries, driver model | done | `tools/make_liveries.py`, `assets/cars/driver` |
| Fewer draws and triangles, cached far shadows, threaded loading | done | profiler: `--bench S`, fixed frames with `--at T` |
| Frame rate on a real GPU: 93 to 209 fps on the RTX 3060 laptop, 11 cars, 1080p; rare stutters left | see Benchmarking | |

Pictures: `shots/before_after_tv.jpg`, `all_circuits_tv.jpg`, `all_circuits_helicopter.jpg`, `weather_night_onboard.jpg`.

## Critic scores (TV, helicopter and onboard shots against the reference pack, out of 10)
| | brands | circuit | highmoor | hungaroring | monza | oval | sepang | silverstone | spa | zandvoort |
|---|---|---|---|---|---|---|---|---|---|---|
| first critique | 5 | 4 | 4 | 5 | 5.5 | 5 | 5.5 | 5 | 6 | 6 |
| second critique | 5.5 | 6 | 6 | 6 | 6.5 | 7 | 6.5 | 5.5 | 7 | 6.5 |

The second critique's eight main points were worked on afterwards; no third critique was made.

## Known limits
- Thin lamp posts of the venues still cross a few TV shots (Brands Lane, Dunes of Zandhoek).
- Landmarks show mostly from the helicopter. Silverfield is still the plainest circuit.
- Spray is modest at low speed. Walls and trees are not mirrored in the wet road.
- Spectators cast no shadows; all helmets share one pattern.
- The stock car liveries (`--stock`, the cars that came with the project) carry real sponsors; the default ones do not.

## Benchmarking
`rr_viewer2 ... --bench 60` runs 60 s (after a 5 s warm-up) with vsync off and no frame cap and prints avg FPS, 1% low and p99 frame time. The table in the audit was measured before the new content and the performance work.

Same laptop, 2026-12-31, commit cf5eae5, all content in, 11 cars, 1080p (GPU memory about 1.6 GB):

| Run | avg FPS | 1% low | p99 ms | max ms |
|---|---|---|---|---|
| Spa TV | 68.8 | 40.0 | 17.0 | 90 |
| Spa helicopter | 65.9 | 39.5 | 18.2 | 89 |
| Monza TV | 73.4 | 36.9 | 19.6 | 92 |
| Sepang TV | 74.4 | 52.6 | 15.9 | 25 |
| Spa TV, heavy rain | 63.1 | 38.4 | 18.8 | 93 |
| Sepang TV, night | 61.3 | 29.7 | 27.5 | 102 |
| Silverstone follow | 73.0 | 40.3 | 17.3 | 93 |

The HUD took 10 to 13 ms of the CPU in each frame, because the minimap's track was drawn anew from thousands of circles: it is a
texture now. Measured again at commit 8cd2f32:

| Run | avg FPS | 1% low | p99 ms | max ms |
|---|---|---|---|---|
| Spa TV | 208.8 | 109.0 | 7.2 | 35 |
| Spa helicopter | 188.7 | 66.6 | 12.6 | 81 |
| Sepang TV, night | 93.2 | 34.3 | 23.6 | 116 |

Still open: single frames of 35 to 116 ms, about one in 25 s, which existed before the overhaul too (98 to 158 ms). They fell in the
section "sim + app", which then included waiting for the graphics chip; that is a section of its own now. Headless, no step of the
simulation takes over 12 ms after the start. `--bench` also lists the slowest frames and which section they spent their time in.

## Decisions
- D1: Added as a new look (4) instead of retuning looks 0-3, so existing screenshots/README stay reproducible. Look 4 is the default since 2026-12-31 (`--look 0` for the old one).
- D2: `PostParams` gained `vignette` and `neutral` (defaults reproduce the old picture exactly).
- Open questions for the project owner: event GPU/resolution; whether weather should ever feed physics (currently: no).

## Review log
- M1 self-review only (software GL, no GPU). Remaining visual criticisms: terrain stripes in the heli view, empty horizons, flat asphalt in the TV view,
  car silhouettes small/pink-ish in the Monza TV shot. Independent critic pass pending.
