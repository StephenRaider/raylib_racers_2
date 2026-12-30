# Broadcast-realism visual overhaul: master plan and project state

Brief: the "Raylib Racers broadcast-realism visual overhaul" prompt (neutral F1 TV look, every circuit, render-only,
event-screen performance). Reference pack is research-only and is NOT stored in the repo.
This file is the recovery point for future sessions: update the status tables as work lands.

## Ground rules (from the brief)
- Render-only. No change to `src/`, `bots/`, `include/rr/`, physics, tracks (`tracks/*.trk`), collision, replay. Headless (`rr_race`) untouched.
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

## Milestones
| # | Scope | Status |
|---|---|---|
| 0 | Audit, baselines, docs | done (this PR) |
| 1 | Neutral "broadcast" look (`--look 4`, K cycles): exposure, neutral grade, light vignette, reduced blur | done (this PR), needs critic pass on GPU |
| 2 | Data-driven weather/time presets (`assets/presets/*.json`): clear, partly cloudy, overcast, dusk, night; per-track override; wet road material (render-only, no grip link) | next |
| 3 | Asset acquisition (Poly Haven / ambientCG CC0): asphalt, concrete, gravel, HDRIs incl. dusk/night; manifest | next (parallel with 2) |
| 4 | Vertical slice: one track (suggest Monza, flat and open, big gap to refs) with grandstands, pit building, bridge, light poles, fences, crowd billboards, skyline | after 2-3 |
| 5 | Rain: wet road, spray capped pooled billboards, mist; night: floodlights (baked/vertex + few dynamic) | after 4 |
| 6 | Roll out to remaining 9 tracks via shared prop kit + deterministic placement tool with exclusion zones | after 4 |
| 7 | Broadcast camera pass (pit-straight, corner, long lens, fallbacks when occluded) | after 6 |
| 8 | Perf gates on real GPU (event 1080p60, full grid), regression (ctest, per-track full bot race, headless hash compare) | each milestone |

## Track checklist (visual status; physics untouched)
| Track | Identity plan | Status |
|---|---|---|
| circuit (Circuit Raylib) | modern permanent circuit, big pit complex, grandstands | baseline only |
| oval | speedway: tall grandstands, infield lakes | baseline only |
| brands | wooded British park, bowl grandstands | baseline only |
| silverstone | flat airfield: hangars, wide runoff, wing pit building | baseline only |
| hungaroring | hot bowl, dry grass, hillside crowds | baseline only |
| monza | royal park forest, banking remnants, big pit/paddock | baseline only |
| sepang | tropical: palms, huge roofed grandstand, humid haze | baseline only |
| zandvoort | dunes, sand, coastal grass, banked turns | baseline only |
| spa (Ardennes Ring) | alpine forest, existing detail is the best yet | baseline only |
| highmoor | moorland/alpine, dramatic elevation | baseline only |

## Benchmarking
`rr_viewer2 ... --bench 60` runs 60 s (after a 5 s warm-up) with vsync off and no frame cap and prints avg FPS, 1% low and p99 frame time. On hybrid laptops force the exe onto the discrete GPU in Windows Graphics settings first.

## Decisions
- D1: Added as a new look (4) instead of retuning looks 0-3, so existing screenshots/README stay reproducible. Default look unchanged.
- D2: `PostParams` gained `vignette` and `neutral` (defaults reproduce the old picture exactly).
- Open questions for the project owner: event GPU/resolution; whether `--look 4` should become the default; whether weather should ever feed physics (currently: no).

## Review log
- M1 self-review only (software GL, no GPU). Remaining visual criticisms: terrain stripes in the heli view, empty horizons, flat asphalt in the TV view,
  car silhouettes small/pink-ish in the Monza TV shot. Independent critic pass pending.
