---
name: Implementation status
---
# Status (update whenever something ships; dated entries)

Snapshot 2027-01-02, Android branch `claude/project-thread-hm3vje` at `2ad8d6b` (0.7.3). Live state: `/HANDOFF.md`.

## Branches and PRs (GitHub `StephenRaider/raylib_racers_2`)
| Branch | PR | State |
|---|---|---|
| `main` | | Base: RR2 up to the earlier merged PRs (1, 2, 5-11 merged/closed) |
| `claude/project-thread-que13h` | #13 open | Broadcast-realism visual overhaul (all circuits, weather, TV cameras, HUD/UI redesign, buildings). Plan/scores: `docs/visual_overhaul/MASTER_PLAN.md` |
| `claude/rain-physics` | #14 open | Rain physics stage 1, stacked on #13. `--weather damp|wet|storm|rain_later|drying|changeable` |
| `claude/project-thread-4hz3vp` | #4 open | General Championship edition |
| `claude/project-thread-hm3vje` | none | Android game (contains PR 13's branch merged in). 175 commits ahead of `main` |

## Desktop RR2 (done unless noted)
3D tracks with height/bank; PBR renderer; 2013 car with KERS/DRS; surfaces as data; V8 sound; HUD tower/map/panels; robots API 14 (incidents, VSC, yellow flags);
tyre/brake temps, rubber on track, team stats. Open in `docs/TODO.md`: air vs track temperature, engine temperature model, brake model review, track revamp with real elevation.
Rain physics stage 1 built (#14); not done: MSVC build, laptop FPS, weather in championships/testing, stages 2-3.

## Android game
- Works: practice mode, 11 own cars (`mobile/cars`), Ardennes Ring, 4 cameras, touch wheel and buttons, aids, weather/time/tyres, GRID-like menus and start sequence, benchmark,
  lab, endurance test, governor for picture size, SAFE GRAPHICS, SHARE text with shader trouble. Version 0.7.3.
- Optimisation modules A-I: table and state in `mobile/docs/OPTIMISATION_PROGRESS.md` (A, B, C, D, E, F measured/in use; G not begun; H first step built; I done).
- Edge smoothing (A) was broken in APKs 01-05 (ran as "no smoothing"); repaired in `fe42e0d`/0.7.2 and measured with APK 06: FINE costs 0 to 2 ms on the Pixel 8a.
- Full grid of 20 cars (copies, no drivers or physics), MEDIUM, moving, Pixel 8a: 40 to 73 FPS on average in four weathers (APK 06). 0.7.3: spray of the driven car back in a grid, shorter view in rain; its speed is not measured.
- Not built: opponents/race mode, career, other tracks/eras, engine temperature, radio calls, physics for eras other than 2013 (handling must eventually cover 2000-2026).
