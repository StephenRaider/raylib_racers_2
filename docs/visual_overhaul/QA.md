# QA: visual overhaul against the pre-overhaul version

Checked commit 27563ac against 8cf03a5 (origin/main). Linux, GCC, Mesa software OpenGL. Not checked: a real GPU, MSVC, macOS,
and any commit newer than 27563ac.

## Results
| Check | Result |
|---|---|
| Fixed-seed races, old vs new `rr_race`, 10 tracks, 8 mixed bots, 3 laps, noise 0.01 | pass 10/10: results JSON, stdout and telemetry identical |
| Same with `--wear-rate 6` | pass 10/10 |
| Viewer vs headless, same seed (oval 3 laps director cam, spa 2 laps TV, monza 1 lap heli) | telemetry identical up to the flag; see L1 |
| `git diff 8cf03a5 -- src bots include tracks` | only `src/core/config.{cpp,hpp}`: viewer options `--look 4`, `--bench` |
| `-DRR_BUILD_VIEWER=OFF` | builds; `rr_race`, `rr_bothost` link no graphics libraries |
| ctest, old and new | 38/38 and 38/38 |
| Cameras 0-9 on 10 tracks, looks 0-4, quality 0-2, 1/11/22 cars (480x270) | 100/100 load and save, no new warnings |
| Menu, testing, race, results 1-6, menu pages; 1280x720, 1600x900, 2560x1080; `rr_viewer` | all load |
| `rr_trackview`, 10 tracks | all run |
| ASan + UBSan: 10 tracks, menu, testing, results | no reports; restart finds H1 |

Race check: `python3 tools/check_race_integrity.py OLD/rr_race NEW/rr_race [-- extra args]`. It ignores only the JSON fields
`wall_time`, `cpu_avg_ms`, `cpu_max_ms`.

## Defects

### H1. Use-after-free on the TV camera after a new race on the same track (verified, introduced by the overhaul)
`apps/viewer2/tv_cameras.hpp:265` keeps `const rr::Track* tr_`, set once by `build()` (`renderer2.cpp:296`, only when `spots` is
empty). The track belongs to the `rr::Race`. A new race on the same track keeps the Renderer (`main.cpp` `buildScene`) and frees
the old race, so the next frame reads freed memory in `Cameras::remaining` (`tv_cameras.hpp:94`, from `renderer2.cpp:325`).

Trigger: `rr_viewer2 --track oval --car racingline --car racingline --no-menu --camera 2`, press R. ASan: heap-use-after-free.
By reading, not run: the same applies to the director's TV shots, the next qualifying or practice run, a season's next round on
the same track, and Esc then Start.

Fix: give `Cameras` the current track on every call (the spots stay valid), or clear `spots` whenever the race changes.

### Low
- L1 (verified, not from the overhaul): the viewer's results JSON differs from headless in `sim_time`, `distance`, `tire_wear`
  and `rubber_on_line`, because it is written some steps after the flag. Positions and times match.
- L2 (verified by `RR_VENUE_STATS=1`, cause not examined): vertices reported inside a barrier: spa 341, silverstone 14, monza 8;
  the other seven tracks 0. `venue.cpp` says there should be none. Some may be fence tops leaning over (not confirmed).
- L3 (by reading): `renderer2.cpp` `setLook` sets the exposure, so cycling the sky with K discards an exposure set with `,` `.`.
- L4 (by reading): `venue.cpp` `crowd` does not bound `from`/`to`; a mistyped venue line can hang the load.
- L5 (verified, very likely older: that HUD code is unchanged): `GL_INVALID_VALUE in glScissor` on the testing screen at 640x360; at
  1280x720 the championship page's panels overlap and results with 22+ cars run into the footer.

## Code review: nothing else found
Read the diff of `apps` and `CMakeLists.txt` (large new geometry code was skimmed). No 16-bit index overflow (builders reserve
before each primitive), no division by zero reachable with the shipped data, texture units 0-14 (limit 16), profiler inactive
without `--bench`, asset paths do not depend on the working directory any more than before, longest shader literal 13.4 KB.
Textures stay bound on units 1-14 after the scene, with no effect seen. The profiler's query objects are never deleted.

Not measured: GL object leaks over repeated track changes (LeakSanitizer was off and no run switched tracks), MSVC build.
