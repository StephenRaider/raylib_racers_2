---
name: Architecture
---
# Architecture

Authoritative detail: root `README.md` (sections "What is in the box", "Layout", "Viewer v2", "Car physics") and `mobile/README.md` ("Layout").

- `src/core`, `include/rr`: headless simulation (spline tracks with height/bank, planar car with load transfer, tyres, aero, engine, KERS/DRS, pit lane, collisions,
  incidents, rubber on track). 500 Hz fixed physics, robots at 50 Hz, deterministic. Robot API `include/rr/robot_api.h`, ABI version 14 now (robots from v2 load). See `docs/ROBOTS.md`.
- `bots/`: example robots (`racingline`, `spongebob`, `franzhermann`, gapfollow, simple). `docs/COMPETITION.md`: how robots compete.
- `apps/`: `rr_viewer` (old, flat), `rr_viewer2` (`apps/viewer2`, PBR renderer: HDRI, cascaded shadows, instanced trees with LOD, baked terrain occlusion, DOF/bloom/motion blur,
  weather), `apps/trackview` (3D track/scene; shared with the phone game; culling by the baked "hidden map" `hidden.hpp`), HUD in `hud_follow.cpp`, `dynamic_cam.hpp`, `hud_style.hpp`.
- `specs/*.json`: car specs (2013, 2006) and team stats (`development.json`). `tracks/`: `.trk` + `.venue`, generated partly by `tools/trackgen.py` / `tracetrack.py`.
- `mobile/`: the phone game. Own CMake, Gradle project in `mobile/android`. Calls the shared renderer with `RR_ES3` defined (GLES3 differences). Files (see `mobile/README.md`):
  `view.cpp` (quality tiers `kTiers`, automatic resolution, weather/time mixes), `drive.cpp` (session), `sim.cpp` (RR2 physics + aids + arcade `shape`), `feel.cpp` (all per-car/per-era handling figures),
  `tyres.cpp`, `assist.cpp`, `menu.cpp`, `lab.cpp` (cost lab), `benchmark.cpp`, `governor.hpp`/`pacer.cpp` (frame rate and picture size), `settings.cpp`.
  Patches to dependencies: `patch_rlgl.cmake` (raylib's default shader was half precision: jittering racing line), `patch_raylib.cmake`, `patch_raudio.cmake`.
  Assets chosen for the APK by `mobile/tools/collect_assets.py`; textures packed to ASTC by `mobile/tools/encode_textures.py`.
- `tools/carlab`: generator of our fictional cars and liveries (see its README); `tools/*.py`: importers for trees, buildings, ground, drivers, liveries.
- CI: `.github/workflows/android-apk.yml` (APK + emulator start test). The artifact download 404'd for the owner, so APKs are built on their laptop.
- Tests: `tests/*` (ctest), `mobile/tests` (`handling_test`, `governor_test`).
