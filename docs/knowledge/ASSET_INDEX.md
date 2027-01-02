---
name: Index of images, data, audio and notes
---
# Index: where every image, dataset and note is

Four places. **A** is in Git (every agent has it). **B** is the owner's Claude project folder (`/mnt/project-files/`, visible only to Claude sessions in that project; NOT to Codex). **C** is the owner's laptop (`D:\...`). **D** is private claude.ai pages (not readable outside). If something in B or C is needed by an agent without access, ask the owner to copy it into Git (prefer `docs/media/`, small JPEG/PNG under ~1 MB each; no large binaries or APKs).

## A. In the repository
| Path | What | 
|---|---|
| `docs/images/*.jpg` (24) | RR2 desktop screenshots used by the README: start, TV, helicopter, HUD, orbit, T-cam Spa, testing screens, livery sheet, DRS, championship, results, menu |
| `docs/visual_overhaul/` | `MASTER_PLAN.md`, `ASSET_MANIFEST.md` (asset sources/licences), `PRESETS.md`, `QA.md`, `VENUES.md`; `shots/` (8): all-circuit helicopter/TV, before/after TV, Monza/Spa TV, rain spray, weather night onboard |
| `docs/media/android/` | Phone menu with steering wheel (centred / fog), LOD before/after (0.3-era friends build) |
| `docs/media/android_fork/` | Phone rebuild pictures: driving, loading screens, menus and start, RR2 display; shots of camera and weather, assists menu, car menu, night/rain/sunset |
| `docs/media/perf_lab/` | Performance report pictures (2027-01-02): preset levels close-ups, LOW plain light, rain night, trees MEDIUM above / LOW below, wheel shine MEDIUM old vs repaired, day/detail/levels |
| `docs/media/rain_physics/` | Rain stage 1 and the weather menu |
| `mobile/docs/lab/` | Raw benchmark data (CSV/logs); see its README. `presets/shots/` = pictures of every preset scene |
| `mobile/docs/audit/` | Renderer audit and counter tools |
| `mobile/cars`, `mobile/textures`, `assets/` | Shipping assets of the phone game / RR2 (cars, ASTC textures, sky, materials, branding, fonts, sound, venues, presets) |
| `tools/carlab/`, `tools/track_refs/` | Car generator and data; track references |
| `docs/notes/` | Plans and notes copied from the project folder (below) |
| `docs/knowledge/reports/`, `reference/` | Report copies and the scope PDF |

### `docs/notes/` (written 2026-10 to 2027-01; may be stale, check the code)
- Desktop plans: `car_stats_plan.md`, `car_stats_implementation_plan.md` (team stats, done for 2013), `safety_car_plan.md` (incidents, yellow flags, VSC; built), `weather_plan.md`, `graphics_realism_plan.md`, `showroom_ui_plan.md`, `gc_edition_plan.md` (General Championship edition, PR 4).
- Robot notes: `how_to_build_a_bot.md`, `john_f_one_explained.md` (the `racingline` robot walkthrough, as of commit 76d54a5), `tyre_sanity_check.md`, `highmoor_headless_weekend.md`, `franz_quali/` (qualifying experiment with robot franzhermann: README, used sources, grid script, result JSON/TXT).
- Assets: `ASSETS_INDEX.md` (inventory of the owner's `D:\RR2 assets`: a 2013 F1 pack by a Sketchfab author plus Real Racing 3 track packs, ripped: never use; licences of the 2013 pack as claimed there, origin still unproven, see DECISIONS).
- Phone: `AUDIT_AND_TEST_PLAN.md` (M0 audit of physics code and first test plan for the Android fork; draft of 2026-12-31); `BRIEF.md`, `AGENT_RULES.md`, `optimisation_list_status.md` (the 358-item optimisation list sorted into done/partly/not done/n.a., 0.6). `BRIEF.md`/`AGENT_RULES.md` are Claude-sub-agent working rules from the 1 Jan campaign (paths such as /tmp/... no longer exist); their substance is in AGENTS.md and DECISIONS.md.

## B. Owner's Claude project folder (not in Git; ask the owner to export what you need)
| Folder | Contents | Size |
|---|---|---|
| `visual_overhaul/` | PR 13 evidence: milestone shots `m2..m7_*.jpg`, `all_buildings/` (before/after per track), `backgrounds/`, `look2/`, `night_vs_real/`, `rain_lights/`, `round_tv/`, `screenshots/`, `ui_now/` (34 screens before redesign), `ui_v1..v9/` (UI iterations; v9 approved), `video/` (film_recorder.patch: shot recorder, not in PR), `zandvoort_buildings/`, `MASTER_PLAN.md` | 233 MB, 205 files |
| `graphics_post/` | Post-effects stills (DOF, bloom, motion blur, shadows, sunny haze, kerbs), `highmoor/` haze series, `readme/` (the README screenshots) | 70 MB |
| `own_cars/` | Our fictional cars: `blind_test/` (rounds 1-3), `round2..4/` (liveries, templates of all 11 teams, grid 2013 pictures), `game_0.5/`, `tcam_0.6/` (T-cam vs real car), first shapes | 66 MB |
| `gc/liveries/` | GC edition: 11 real-team liveries (default, guide, template, views json) + README | 23 MB |
| `engine_sounds/` | V8 synth: `v1/`, `v2/` (WAV renders, spectrograms, `car_engine_synth.hpp`, `demo.cpp`), `car_engine_sounds.zip` | 21 MB |
| `screenshots/rubber_dust/` | Rubber line, dust, tyre tracks | 13 MB |
| `uploads/hearth/` | Files the owner uploaded into chats, named by id with no extension (mixed: pictures, references) | 14 MB |
| Loose files at the top | Highmoor Ridge pictures/profile, livery default/guide/template, before/after and mask comparisons, menu and tyre pictures, `v8_engine_clip*.wav`, `bots_franz_pit_exit/franzhermann.cpp` | |
| `perf_lab/` | also has 4 PDFs of the phone reports (LOW/MEDIUM/HIGH, renderer audit, speed findings, frame time) | |
| `scope/Formula_Apex_Game_Scope.pdf` | copied to `docs/knowledge/reference/` | |
The pictures cited by `HANDOFF.md` or the reports that are marked "(picture)" live here unless copied in A.

## C. Owner's laptop
| Path | What |
|---|---|
| `D:\rrgo` | Android build checkout (own clone; builds and phone tests run here; never touch while tests run). Raw lab pictures: `mobile/docs/lab/presets/raw_shots_{low,medium,high}`, `raw_dust`, `modules/shots` (~100 MB, not in Git). Local git commits not pushed up to `2aa0768`: their data files are now in Git |
| `D:\rrgo_tools` | NDK, SDK, build tools |
| `D:\rrgo_share` | `RaylibRacersGO.apk` (friends' build), `optimisation\NN_*.apk` (00 baseline .. 05 grid; add newer ones here) |
| `D:\Raylib Racers 2` | Owner's own RR2 checkout: do not touch |
| `D:\Raylib racer`, `D:\Raylib Projects` | Raylib Racers 1 and other raylib projects |
| `D:\RR2 assets` | Asset packs (2013 F1 pack; RR3 ripped packs: never use) |
| `D:\RR2_reference` (planned) | Car reference models the owner downloads from Sketchfab (reference only) |

## D. Private claude.ai pages (content copied into A where listed)
Renderer audit (A: `mobile/docs/audit/`), presets, cost decomposition, performance, career plan, team book, rain plan (A: `docs/knowledge/reports/`).

## How to add to this index
New picture/data set: put a small curated version under `docs/media/<topic>/` or the data under `mobile/docs/lab/`, and add one row here. Do not commit APKs, videos or sets over ~5 MB without asking.
