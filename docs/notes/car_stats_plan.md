# Car stats and tokens for RR2: proposal (discussion draft, nothing implemented)

## What exists today (from the repo)
- "Tokens" are the **development points**: every team rates its car in stats from 0 to 10, 5 is the stock car, and a team has a fixed budget (8 stats x 5 = 40), so raising one stat means lowering another. Rules live in `specs/development.json`, set with `--dev "top_speed=8,downforce=3"` and applied by `applyDevelopment` (`src/core/spec.cpp`) to `CarParams` as `value *= 1 + per_point * (points - 5)`.
- Stats were built for the old 2006 car and tuned on Circuit Raylib. They still work in the core sim (`race.cpp:140`), but the RR2 menu hides them: commit e6d2aa2 forces all stats stock under `RR2_RENDERER` and removes the stats buttons. `docs/TODO.md` item 5 already asks for this rework (KERS, DRS, engine and brake temperature, track evolution).
- The robots see the result through `RRCarSpec`, so the planners adapt to the stat-modified car.

## Proposed stats (10, budget 50, 0 to 10, 5 = stock)
Column "sim" says whether the sim can use it today.

| Stat | What it changes (per point) | 0 to 10 swing | Sim |
|---|---|---|---|
| Top speed | `dragCoeff` -0.8%, plus `drsDragScale` so a low-drag car gains a little less from DRS | about 0.3 s/lap | yes |
| Engine power | `torqueScale` +0.9% | about 0.25 s/lap | yes |
| Downforce | `downforceCoeff` +0.6%, `dragCoeff` +0.2% | about 0.25 s/lap | yes |
| Handling | `tireMu` +0.15%, `yawInertia` -0.4% | about 0.3 s/lap | yes |
| Tyre care | `wearPerJoule` -5%, `tireSlideHeat` -2% | tyre life +-25% | yes |
| Brakes | `maxBrakeForce` +3%, `brakeCoolSpeed` +4% (later brake fade) | stopping distance, brake fade | yes (temps exist) |
| Pit crew | `pitServiceScale` -4% | stop 2.8 s to about 2.2 s / 3.4 s | yes |
| Fuel efficiency | `fuelPerJoule` -1.6% | fuel use +-8%, matters because there is no refuelling | yes |
| KERS | `kersPower` +3%, `kersEnergy`/`kersStore` +5%, `kersEfficiency` +1% | store 3 to 5 MJ, power 100 to 140 kW | yes (params exist) |
| Cooling | engine and brake cooling vs drag: hot-day and following-closely penalty | n/a | **needs engine temperature (TODO item 3)** |

New in this list: KERS (new car system), a DRS link inside Top speed, and Cooling. Cooling should wait for the engine temperature model; until then the budget is 9 stats x 5 = 45.

## How much tokens can change things
Default I picked: keep it **linear and small**, so no stat is a must-have.
1. Keep 0 to 10, but allow only **2 to 8 per stat** at first. A team can specialise (two 8s paid for by two 2s) but can't zero a stat out.
2. A full 2 to 8 swing in any lap-time stat should be worth at most **about 0.15 to 0.2 s a lap**, roughly the gap between neighbouring top teams. Tyre care, fuel and pit crew should matter through strategy rather than raw pace.
3. Diminishing returns above 5 (each point above 5 gives about 70% of a point below 5) so stacking one stat is less efficient than spreading.
4. Every effect gets re-calibrated on the 2013 car on Highmoor Ridge and the other tracks, not just Circuit Raylib, then checked by racing varied bots with varied setups (as TODO item 5 asks).

## Balance across the 11 cars and teams
- Every team has the same budget (50). The default setups are distinct archetypes with the same cost, for example: slipstream/DRS overtaker (top speed, KERS), corner car (downforce, handling), long-stint car (tyre care, fuel, pit crew), all-rounder (all 5s).
- Existing "Apply style stats" button stays: it suggests an archetype to match the driving algorithm.
- Stats change the car only. The driver or algorithm is never touched.

## Out of scope
- A detailed differential model (decided): `diffLock` stays fixed in the spec, and no stat touches it.
- Ride height, camber, tyre pressure, suspension geometry and MGU-H stay not planned, as in the TODO.

## Decisions I need from you
1. Is the 2 to 8 limit with diminishing returns fine, or do you want the plain 0 to 10 linear rule back?
2. Should KERS be a stat now, and Cooling wait for the engine temperature model?
3. Should stats show in the RR2 menu again (team stats page and testing page), and are team presets per team fixed (as now) or editable?
