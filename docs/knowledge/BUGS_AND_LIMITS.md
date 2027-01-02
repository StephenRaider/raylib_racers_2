---
name: Known bugs, regressions, limitations
---
# Known bugs and limits (add when found; move to REJECTED/STATUS when resolved)

## Android game
- **Edge smoothing (FINE/QUICK) was silently off in APKs 01-05**; phone figures labelled FINE there mean "no smoothing". Repaired in `fe42e0d`; it costs 0 to 2 ms (APK 06). Any code that calls `setPost()` must keep `edges`/`upscale` set by `fitTargets()` (`apps/viewer2/renderer2.cpp`). Also the sharpening upscaler since `2badfcd`.
- APKs 06 (0.7.2, measured) and 07 (0.7.3, built 2027-01-02, speed not measured) are the newest; `05` never ran on a phone.
- 20-car target (30 FPS, MEDIUM, all conditions) is met **on average** with APK 06 (40 to 73 FPS, moving), but the slowest hundredth of the frames in rain takes 28 to 36 ms, and the other cars are copies without drivers, physics or sound. No figure describes a race.
- Rain at night with 20 cars is held back by the processor (about 16 ms on the main thread), not by pixels. Cause not traced.
- Spray: `drawSoft()` has a budget of picture area and drops the largest puffs first. Until 0.7.3 that took the driven car's own spray away in a grid; `Soft::rank` keeps a share for it and for cars close by. Keep that when touching it.
- A test flag set with `debug.rrgo` stays until it is cleared: the game then always opens in the benchmark. Always clear it at the end (`PHONE_LAB.md`; in PowerShell a plain `""` clears nothing).
- `--lab NAME` overwrites `NAME.csv`: pull the file before running the same list at another level. Pictures of `--benchmark --shots` can't be pulled from a release build.
- Heat: after 11-13 min on USB power the phone throttles to 30 FPS; a 40 FPS-when-hot mode needs a 20 min heat test.
- Wires, distant poles and thin lines break into dashes without MSAA; a larger picture helps.
- Mip mode 2 removes the road's grain in motion (so only LOW uses it on tarmac); mode 4 (MEDIUM/HIGH) saved 3.7 ms by day with 20 cars, unclear in rain at night (noisy).
- Far hills are 41,000 triangles on LOW with no simpler copy (needs `--bake-hidden` rebake).
- HIGH's distance blur never starts on a clear day (strength x height under 0.5).
- Changing preset without RESTART GAME used to apply only part of it (mostly fixed by module I: a level holds whole until restart).
- Vivo/Adreno 829: rain and spray not drawn on HIGH (unproven cause: depth texture from `framebufferTexture2DMultisample` in `gfx.cpp`); workaround SAFE GRAPHICS.
- Owner felt the wheel looked less shiny on MEDIUM: not reproduced in dry day pictures; which wheel/weather/build is unknown.
- On a few cars the blades beside the cockpit cover small flank logos.
- Kerb vibration: owner unsure; options VIBRATION OFF/ON/NOT ON KERBS exist.
- Cars far away still cost ~22,000 triangles (budget 500-2,000); 0.7.1 made them simpler sooner: 1.3 ms saved on LOW by day, nothing sure on MEDIUM.
- The handling model is the 2013 car only; eras 2000-2026 not modelled.
- Non-2013 cars' origin: `assets/cars` 2013 pack has unproven origin (settle before sale). Desktop RR2 still uses it; the phone APK must not.

## Desktop RR2
- Rare "DNF robot crashed" with `--sandbox` (2 in ~480 runs at Spa, cause unknown, not a segfault).
- Robots built for ABI 14 or older at a mid-race rain start still crash out (PR 14) until rebuilt with rain support.
- Car is planar: no vertical motion, ride-height aero, camber. Overtaking between matched cars rare. `gapfollow`/`simple` never pit.
- README.md still says "current ABI version is 11" in one place and "only the Mercedes model is bundled" in "Current limits": both stale (ABI is 14, `include/rr/robot_api.h`).
- Windows/macOS builds untried; MSVC build of PR 14 not done.
- Circuit Raylib turn 1 (TODO item 7), Highmoor off-line samples on softs at 5% caution, other `docs/TODO.md` items.
