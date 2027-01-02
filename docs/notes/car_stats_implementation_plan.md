# Car stats: implementation plan (10 stats, budget 50)

Replaces the earlier draft. Differential stays out of scope. Nothing is built yet.

## Final stat list (0 to 10, 5 = stock, at most 2 to 8 at first; points above 5 count about 70%)
| # | Stat | Per point | Notes |
|---|---|---|---|
| 1 | Top speed | `dragCoeff` -0.8%, `finalDrive` -0.5% (longer gearing raises the rev-limited top speed), `drsDragScale` cut 3% smaller | trades against Engine power |
| 2 | Engine power | `torqueScale` +0.9% | |
| 3 | Downforce | `downforceCoeff` +0.6%, `dragCoeff` +0.2% | |
| 4 | Handling | `tireMu` +0.15%, `yawInertia` -0.4% | |
| 5 | Tyre | `wearPerJoule` -5%, `tireSlideHeat` -2% | renamed from Tyre management / Tyre care |
| 6 | Brakes | `maxBrakeForce` +3%, `brakeCoolSpeed` +4% | |
| 7 | Pit crew | `pitServiceScale` linear: 0 = 3.6 s, 5 = 2.8 s, 10 = 2.0 s (about 0.16 s a point) | |
| 8 | KERS | `kersPower` +3%, `kersEnergy`/`kersStore` +5%, `kersEfficiency` +1% | |
| 9 | DRS | cut in drag and downforce (`drsDragScale`, `drsDownforceScale` effect) +4% a point, flap travel time -4% a point | |
| 10 | Gearbox | shift time 60 ms to 20 ms (0 to 10) plus ratio spacing | **needs new sim support** |

Removed: fuel efficiency, cooling.

## Steps
1. **Sim: gearbox shift model** (`src/core/car.cpp`, `car.hpp`). Add `shiftTime` (s, default 0.04) to `CarParams` and its `field()` table. During a shift the engine torque is cut and the gear is held. Today a shift is instant. The 2013 spec gets its real value (about 0.04 s), so stock cars stay at stock behaviour.
2. **Sim: make DRS and top speed effects scale correctly.** `applyDevelopment` multiplies a value, but a DRS cut is `1 - scale`. Add an effect mode `"scale_deficit"` (value = 1 - (1 - v) * (1 + k * (points - 5))) to `spec.cpp`.
3. **Sim: diminishing returns and pit crew range.** In `applyDevelopment`, count points above 5 at 70%. Add a `"linear_abs"` effect mode for the pit crew (service time in seconds, 2.0 to 3.6).
4. **Rules file.** Rewrite `specs/development.json`: 10 categories, `budget` 50, `min` 2, `max` 8, effects from the table. Update `about`.
5. **Menu.** Remove the `m.rr2` guards that hide stats (commit e6d2aa2): team stats page, testing page stats, Apply style stats. The pages read the rules file, so most of this is deleting the guards and fixing the 8-stat layout for 10 rows.
6. **Presets.** Give each of the teams a different 50-point setup (overtaker, corner car, long-stint car, all-rounder, and so on) in the lineup, equal cost for all.
7. **Calibrate.** Using `rr_race`/headless runs of varied bots on Highmoor Ridge and the other tracks: measure the lap-time swing of each stat alone (target at most about 0.15 to 0.2 s a lap across 2 to 8), then run mixed setups and check that no setup wins everywhere. Adjust per-point values.
8. **Tests and docs.** Unit tests for the parser, budget, diminishing returns and the new effect modes; update the README stats table and `docs/TODO.md` item 5.

## Order and size
Steps 1 to 3 are sim changes (small), 4 to 6 are data and menu work, 7 is the longest. I would do them as one branch and one PR, with the calibration table in the PR.
