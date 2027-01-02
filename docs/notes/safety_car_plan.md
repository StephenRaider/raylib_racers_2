# Safety car, yellow flags and VSC: plan

Status: plan only, nothing built. Based on a read of `src/core/race.cpp/.hpp`, `include/rr/robot_api.h` (ABI 13),
`bots/common/*`, `apps/viewer*`, `assets/cars/*` and `/mnt/project-files/rr2-assets/ASSETS_INDEX.md`.
Defaults picked: dry only, deterministic triggers (no randomness; same seed gives the same race, in or out of the sandbox).

## 0. What the repo gives us

- Race rules live in `Race` (`race.cpp`): `callRobots()` -> `stepCar()` per car -> `resolveWalls` / `resolveCarPair` -> `updateProgress` / `updateWheels` / `updatePit` -> `updateOrder`. Penalties go through `givePenalty()`. Blue flags (`updateBlueFlags`) are the nearest existing "flag" and show the pattern: host computes per-car state, puts it in `RRSensors`, HUD draws it.
- The host already overrides robot controls in `Race::step()` (pit limiter, pit service, cool-down). A host-side "SC limiter" fits the same slot.
- `coolDownControl()` already drives cars to pit lane and parks them; `Car::stuckTime` (60 s -> DNF), `Car::lastUncontrolled`, `Car::lastContact`, `Contact` list, `onTrack`, `wheelsOutside` already exist: most detection inputs are there.
- `placeOnGrid()` gives a standing grid; there is no rolling start or formation machinery to reuse.
- Bot API is ABI 13; ABI 2..12 bots still load because fields are only appended (`RR_ABI_MIN_VERSION`). Pattern for a bump is established (ABI 13 added pit rules and gated host behaviour on `c.abi >= 13`). Sandbox protocol (`bot_protocol.hpp`, `robot_driver.cpp`) serialises RRSensors, so it must be extended in step.
- Bots: `racingline` (John F One / Spongebob / Dave / Granny), `gapfollow`, `simple`, plus `bots/common/rr_recovery.h` (U-turn / reverse when stuck) and `rr_awareness.h`.
- Viewer v1 draws `f1_gearari` (low poly); viewer v2 (`CarRender`) draws `f1_2013_02` (the 2013 Mercedes pack, with DRS flap, wheels split out). Both viewers read the same `Race`, so SC state added to `Race` reaches both.
- The 3D model is the open question: see section 8.

## 1. Incident detection (host, deterministic)

All checks run inside `Race` at the robot rate (50 Hz), race session only, not in the first 10 s after lights out, not in the pit road (`pitZone`), not for `dnf`/`finished` cars. Each rule produces an *incident record* {car, s, time, kind, severity}, kept in a list so replays and the log can show them.

| Kind | Rule | Severity |
|---|---|---|
| Crash | wall hit with closing speed > 8 m/s, or car-car contact with closing speed > 6 m/s (existing `Contact`, `resolveWalls` impact `vn`) | 2 |
| Stopped | speed < 2 m/s for > 3 s, not in pit state, not the first 5 s of the race, not on the grid | 1 if off the racing surface (> 1.5 m outside the white line), 2 if on/over it |
| Spun / facing wrong way | `abs(angle) > 1.9 rad` for > 1.0 s while speed < 25 m/s | 1 off line, 2 on racing surface |
| Rejoining | a car flagged above with `abs(track_pos) < 1.3` and moving (> 3 m/s) and heading roughly back onto the track | keeps the incident open and raises it to 2 while the car is within 5 m of the racing surface |
| Debris / damage | damage jump above a threshold plus car not retired. Optional, skip for v1 | |

Incident lifetime: opens when a rule fires, closes when the car has been on the racing line, pointing the right way, > 15 m/s for 2 s, or has been retired (`dnf`). A car that goes `dnf` leaves the track (marshals already remove it from collisions in `step()`), so its incident closes at once. Hysteresis on every threshold (+25%) stops flicker.

A *cluster* is two or more severity-2 incidents within 300 m / 20 s, or any incident on a corner flagged "blind" (later), or one severity-2 incident that has lasted more than 12 s (a car that cannot be removed). Clusters, not single incidents, are what trigger an SC (section 3).

Thresholds live in `RR_SC_*` defines in `robot_api.h` (like `RR_PEN_*`) and in a `RaceConfig` block so tests can tighten them. Add `--safety-car {off,auto,force@LAP}` and `--vsc {off,auto}`; default `auto`, because the user wants it; `off` keeps all old benchmark races bit-identical.

Open question for the user: should a retired car (robot crashed, ran out of fuel) count? Default: yes, it is removed instantly, so it triggers a local yellow only if it stopped on the track first.

## 2. Yellow flags (local)

- Per-sector flag state: split the lap into marshal sectors (about 20 per lap, or the existing track turns from `RRTurn`). A sector is yellow while it holds an open severity-1 incident, and double yellow for severity 2 (and the sector behind it, by about 150 m).
- Rule on yellow: no overtaking in the yellow zone, lift, and be ready to stop. Enforced by the host, like the pit limiter: cars in a yellow zone get a *delta* (a speed cap, default 0.75 x their speed at entry, never below 40 m/s on yellow and 25 m/s on double yellow). New bots read `yellow_flag` / `speed_cap`; old bots get the cap enforced silently (throttle cut, brakes applied above the cap, same code as the pit limiter), so they still behave.
- Penalties (race session): passing under yellow (car ahead in a flagged sector, same lap, overtakes cleanly) = 5 s `givePenalty(..., served=true)`, `RR_PEN_YELLOW_PASS`; exceeding the cap by more than 3 m/s for more than 1 s = 5 s once per sector. This uses the same served-in-the-pits penalty plumbing as `RR_PEN_PIT_SPEEDING`.
- Flag clears when the incident closes, with a short green-flag zone so cars can accelerate (50 m).
- Yellow does not change the order or gaps: it is the cheapest feature and could ship alone (step 2 below).

## 3. Safety car deployment

Trigger (all deterministic, evaluated every robot tick):
1. A cluster exists (section 1), or
2. Any severity-2 incident whose car is not retired and has been stationary on the racing surface for > 6 s, or
3. Debris / more than 3 yellow sectors open at once, or
4. `--safety-car force@LAP` for tests.
No SC in the last 2 laps unless the incident blocks the road; no SC on lap 1 before turn 1 completes (a first-lap crash is red-flag territory, which we do not implement; document it).

State machine (`SCState`): `NONE -> DEPLOYING -> ACTIVE -> IN_THIS_LAP -> NONE`, with `VSC_ACTIVE` / `VSC_ENDING` as a sibling branch.
- `DEPLOYING`: SC car appears in the pit-exit lane (or at the start line if the track has no pit) and accelerates to the SC pace. Message "SAFETY CAR DEPLOYED" shown at once; cars slow to a delta.
- `ACTIVE`: SC car drives the centreline racing line at SC speed. Cars must stay within 10 car lengths (approx. 60 m) of the car ahead behind the SC and not overtake, except for the unlapping rule below.
- `IN_THIS_LAP`: SC lights go out (the viewer shows it); leader sets the pace; SC enters the pit lane at the end of that lap; restart at the control line (start/finish) like real F1.
Minimum duration: 2 laps behind the SC (real F1 is "at least 1 lap"); max: tied to incident clear time + 1 lap.

## 4. Bunching / queueing the field

- **SC speed and line.** SC car follows the racing line at a speed profile from curvature: `v = min(sqrt(a_lat / |curvature|), v_max_sc)` with `a_lat` about 15 m/s^2 and `v_max_sc` about 60 m/s (2013 F1 SC was a Mercedes SLS, quick but not racing pace), plus pit-lane speed on pit-lane entry and a floor of 25 m/s so tyres and brakes keep temperature. Use the same pure-pursuit steering style as `coolDownControl()` (or just move it kinematically along the centreline since it never collides). Decision: **make the SC a host-driven kinematic object, not a `Car` in `cars_`**, so it is never part of the order, the opponent sensors, car-car collision, penalties or `RR_MAX_CARS`. It has pose (s, lateral, yaw), speed and a visible model.
- **Field control.** Because robots do not all know the SC exists, the host enforces:
  - A speed cap per car = `min(SC speed + margin, vehicle ahead speed + catch-up allowance)`. The car behind the SC leader may close to 5 car lengths (30 m) of the SC; every other car must hold between 8 m (a tight gap that still avoids rear contact) and 25 m (about 4 car lengths) of the car ahead.
  - Catch-up: a car more than 40 m behind the car ahead is allowed up to `+15 m/s` over the SC speed (to close up). Closing up is not a penalty.
  - Overtaking is barred (a car passing another between the SC line and the SC-end line is a 5 s served penalty).
- **How the field actually bunches.** Real F1 bunching happens because the SC is slow and the field is behind the leader. Here: when `DEPLOYING` starts, the leader has the SC ahead of it at the SC position (the SC is placed on track just ahead of the leader if the leader is within about 600 m of the pit exit, otherwise it waits at the pit exit and the leader must reach it, i.e. a *late* pick-up). Cars behind the SC and the leader get the cap and the gap rule above and close up naturally.
- **Order of cars between the SC and the leader.** Only matters for lapped cars (below).
- **Where the SC deploys.** The SC leaves the pit exit onto the track; if the leader has already passed, it picks up the first car it meets; real F1 then lets lapped cars unlap. Decision: the SC goes out when deployed, picks up the leader at the next time the leader reaches it. This is the part that most needs tuning.
- **Pit lane under SC.** Pits stay open (a free stop is a big strategic effect). Pit lane speed limit stays; no pit penalties change. A car that enters the pit lane during the SC period keeps its lap and rejoins at the back of the line, in the order it exits. Pit exit light stays red while the SC train passes the pit exit (like real F1): a car exiting must wait for the train (hold at the exit line; cars enter the line behind the last SC-train car). Implementation: a *pit exit red* flag per tick: exit open only if the nearest train car is more than 80 m away from the exit; the host holds the car with the pit limiter and brakes until green. Under old robots this needs a host hold (they never expect it): same as `service_penalty_left`, hold the car with brakes at the exit line.
- **Lapped cars.** Real F1 (2013) let lapped cars unlap when the SC says so (message "LAPPED CARS MAY OVERTAKE"). Plan: from the start of `IN_THIS_LAP` minus one lap, lapped cars that are between the leader and the SC may pass the cars ahead (up to the SC), and then catch the tail. Simple version: v1 skips unlapping (lapped cars stay put, the order still rejoins correctly because `updateOrder` compares laps). v2 adds it.
- **Restart.** When the SC lights go out, the field stays in order; the leader controls the pace between the SC-exit line and the control line (start/finish); once the leader crosses the line, the cap is lifted and normal racing resumes; no passing before that line (penalty rule above). The SC itself goes into the pit lane (path plus speed limit), gets parked, and disappears.
- **Race laps.** Laps under SC count as racing laps (no change to `lapsDone`). `maxTime_` must extend (an SC adds time): add `scTime * 1.0` to `maxTime_`. Fuel use drops under SC (the existing fuel-per-distance model gives that for free); tyre wear drops; tyre temps drop (soft tyres cool: a nice side effect).
- **Finishing under SC.** If the SC is out at the flag, race ends under SC, no overtaking, order as is (2013 rule).

## 5. VSC (cheap)

VSC ("virtual safety car") needs no car and almost no queueing: all cars get a lap-speed delta of about 65% of normal lap speed (host enforced the same way as the yellow cap, with a *delta time* target), no overtaking, and gaps are *frozen* (relative gaps stay what they were at VSC start). A tiny extra: at VSC end ("VSC ENDING") cars get 10 s to speed up. Cost: about the yellow-flag cap code plus a "delta" target; 0.5 day on top of step 2. Recommended: build after yellow flags, before the real SC, as a stepping stone and a fallback for slight incidents (severity 1 in two sectors, or a single stopped car off the track).

## 6. Bot API (ABI 14)

Bump `RR_ABI_VERSION` to 14 (keep `RR_ABI_MIN_VERSION` 2; old bots load). Append only.

`RRTrackInfo` (create-time): `sc_speed_max`, `marshal_sector_count` (no change needed otherwise).
`RRRobotConfig`: `sc_enabled`, `vsc_enabled`.
`RRSensors` (appended after the ABI 13 block):
- `int flag_state` : RR_FLAG_GREEN / YELLOW / DOUBLE_YELLOW / SC / VSC / SC_ENDING / RED (reserved).
- `int yellow_zone` : 1 if the car is in a flagged sector now, plus `float yellow_ds` (distance to the next flagged sector, m, -1 none).
- `float speed_cap` : m/s, 0 if none (the host's current cap for this car, so a new bot can slow in good time instead of hitting the limiter).
- `int sc_state` : 0 none, 1 deploying, 2 active, 3 in this lap, 4 VSC, 5 VSC ending.
- `float sc_ds` : distance ahead to the SC car along the track, m (-1 if none), and `float sc_speed`.
- `int sc_pos` : this car's place in the SC queue, `float gap_ahead` / `int car_ahead` (the car in front in the train, which the bots otherwise would have to infer from opponents).
- `int pit_exit_open` : 1 if the pit exit light is green.
- `int unlap_allowed` : 1 if this car may pass to unlap now (v2).
- `int safety_penalty_risk` : 1 when the car is within 2 m/s of getting a yellow-pass penalty (helps bots avoid them).
`RRControl`: nothing new required (old controls suffice). Optional: `RRControl.sc_ack` no.
Sandbox: extend `bot_protocol.hpp` and `RobotDriver` serialisation with the new fields; append at the end so ABI <14 bots get zeros. Add `c.abi >= 14` gating: for ABI < 14 the host enforces the caps hard (limiter); for ABI 14 bots, the host enforces only after a 0.5 s grace (so a bot has a chance to react itself) and with a slightly softer limiter.
Docs: add an "ABI 14: flags, VSC and the safety car" section to `docs/ROBOTS.md`; new constants in the header with comments (same style as `RR_PIT_*`).

## 7. What the bots need to do

- `bots/common/rr_safety.h` (new, same style as `rr_recovery.h`/`rr_awareness.h`): `rr_sc_follow(in, out, margin)` returns a speed target while `sc_state != 0` or `yellow_zone`: `min(speed_cap, sc_speed + margin)`; keeps `gap_ahead` between 8 and 20 m with a P controller on gap error; `rr_yellow_lift(in)` for local yellow.
- `racingline`: at the top of its `drive()` call after the blue flag and recovery code, apply the rr_safety cap to its `speedCap`; tyre-temperature-aware (soften the line, weave to warm tyres during SC if `tire_temp` low, optional later); decide pit stops under SC (cheap stop: if `sc_state != 0` and tyres worn > threshold or the plan says a stop within N laps, pit now). `strategist.hpp` is the place for this: add a `scBonus` to the stop decision.
- `gapfollow`, `simple`: apply `rr_sc_follow` and use `rr_recover` as before. Granny/Dave/Spongebob share `racingline`'s code so get it for free.
- Incident-clearing behaviour: bots that stop or spin must not block: `rr_recovery.h` already does U-turn/reverse; add "when `sc_state != 0` do not attempt a U-turn into oncoming SC-train cars: wait for the gap" (a light check on `opponents[]` sectors).
- Old bots (ABI < 14): host limiter only; a test (`tests/sc_legacy`) proves they still finish with no penalties.

## 8. The 3D safety car model

What exists: `assets/cars/f1_2013_02` (Mercedes F1 car, 2013 pack, CC BY 4.0, Dave Love, about 402k triangles in the source, already cut into `body.glb`, `wheel_*.glb`, `drs_flap.glb`) and `assets/cars/f1_gearari` (low-poly F1 car). **There is no road car or safety-car model in the repo or in `/mnt/project-files/rr2-assets` (ASSETS_INDEX.md): only F1 cars, track layouts, buildings, props, PBR materials, HDRIs.** No Mercedes SLS / AMG GT.

Options:
1. **Source a model (recommended).** Needs the user to supply, or approve me downloading, a CC-BY (or CC0) 3D model of a safety car, ideally the Mercedes SLS AMG (2013 F1 safety car, the car the user mentioned) or the AMG GT (2015+). Sketchfab has many; the licence must allow redistribution and modification (CC BY 4.0 like the F1 pack; avoid BY-NC and BY-ND, per the existing assets index). Needs: .glb/.gltf with a body and, ideally, separate wheels; any size under about 100k triangles (decimate if more); a light bar can be added by us. The user can drop the file in `D:\RR2 assets` and I will inspect it (like the 2013 pack was inspected: licence, polys, wheels, textures).
2. **Build a stand-in from primitives** (about half a day): a low, wide two-door coupe made from boxes/lofts plus a roof light bar (amber + red LEDs), wheels from `f1_2013_02/wheel_front.glb` reused scaled, paint in SC green/black. Good enough to ship v1; can be swapped later because the loader reads a folder with `body.glb`/`wheel_*.glb`/`car.json`. Risk: it looks like a toy next to the 2013 pack.
3. **Procedurally modify the F1 car** (not recommended): a closed cockpit and a light bar on an open-wheel car does not read as a safety car.

Pipeline for whichever model: add `assets/cars/safety_car/` with `body.glb`, `wheel_front.glb`, `wheel_rear.glb`, `car.json` (hubs, light bar node), `README.md` with credits, add the credit line to `CREDITS.md` (CC BY needs it in any shipped build). Convert/decimate with a small `tools/import_safetycar.py` (same style as `tools/import_assets.py` and `tools/rig_drs.py`): split wheels, centre origin to the wheelbase centre on the ground, orient (+Y up, +Z forward, +X left, as in `f1_2013_02/README.md`). Light bar: two emissive materials toggled by `SCState` (amber flashing while active, off at "IN_THIS_LAP" - real F1 turns the SC lights off at that point). Load via a thin `SafetyCarRender` class reusing `CarRender::load/shareFrom/update` (it already does suspension, wheel spin, PBR paint) with a pose fed from the SC kinematic state instead of a `rr::Car`. In viewer v1, a `CarModel`-style draw with the same pose.

## 9. Viewer / HUD / timing

- **Banner and flag state**: top-centre banner (`SAFETY CAR`, `VSC`, `YELLOW SECTOR 7`, `LAPPED CARS MAY OVERTAKE`, `SAFETY CAR IN THIS LAP`), yellow/green mini-sector strip along the minimap (`Hud::drawMinimap`) and a flag icon per tower row (`Hud::drawTower`; the blue-flag row highlight is the pattern). Bots with penalties for passing under yellow already surface through penalty log lines.
- **Timing tower**: SC row shown at the top of the queue while active, gap column switches to "in train" distance; sort unaffected (`updateOrder`).
- **Cameras**: director (`director.cpp`) cuts to the SC and the leader on deployment and restart; a new "SC cam" (chase on the SC car) and a follow camera that can target the SC.
- **Sound**: SC engine note (reuse `engine_sound` with a lower-revving V8; can borrow the v8 clips in the project files) and a message ping.
- **Results / logs**: `Race::writeJson` gains an `incidents` list, `sc_periods` (start/end laps and times) and per-car yellow penalties; `printResults` prints "SC: laps 5-7". Race log in the viewer lists them.
- **Replay**: `Race::carsForReplay` pattern: add the SC pose to the replay buffer.
- **Headless**: `rr_race` prints SC periods in the summary; `--quiet` stays unchanged when SC is off.

## 10. Tests

New `ctest` entries in `CMakeLists.txt`, in the pattern of `pit_rules_*` using small test robots under `tests/`:
- `sc_detect_stopped` / `sc_detect_spin` / `sc_detect_crash` : a test robot that deliberately stops or spins at lap N; expect an incident and yellow in the JSON log; no false positives with `simple`/`racingline` running a clean 5-lap race on `oval`, `circuit`, `highmoor` (regression guard for thresholds).
- `sc_deploy_force` : `--safety-car force@2`: expect SC active within N s, no car overtakes between SC lines, gaps within the band, restart at the control line, then normal racing.
- `sc_no_overtake` : a robot that tries to pass under SC gets the 5 s served penalty.
- `sc_legacy_abi` : an ABI 13 robot finishes a race with a forced SC and no penalties, no crash into the field (host limiter works).
- `sc_pit_exit` : pit exit stays red when the train passes (a robot that boxes under SC).
- `sc_determinism` : same seed, same SC timeline, run twice (and sandbox vs in-process).
- `sc_off_unchanged` : `--safety-car off` results match the current baseline race JSON exactly.
- `vsc_basic` : VSC speed delta and gap freeze.
- Soak: all example bots, 6 tracks, 30 laps, random forced incidents; assert no collisions caused by the host limiter and that every race ends.
Model/viewer: screenshot test via existing `--screenshot --at` path with `--safety-car force@1`.

## 11. Step order, rough effort, risks

| # | Step | Effort | Risk |
|---|---|---|---|
| 1 | Incident detection + incident log (no behaviour change), `--safety-car` flag parsing, thresholds in `robot_api.h`, tests for no-false-positives | 1 day | False positives on real races: tune on all tracks with all bots |
| 2 | ABI 14 structs, sandbox protocol, yellow flag state in sensors, host speed cap (limiter style), yellow-pass penalty, HUD banner/strip, `rr_safety.h` | 1.5-2 days | Cap fights the bots' own control and makes spins; needs gentle limiter |
| 3 | VSC (delta + frozen gaps) | 0.5-1 day | Frozen-gap bookkeeping with pit stops |
| 4 | SC kinematic car + state machine + field queueing/gap rules + no-overtake penalty + restart + pit exit light | 3-4 days | The hard step: bunching without pile-ups, lap counting, `maxTime_`, determinism, first-lap exceptions |
| 5 | Lapped cars unlap | 1 day | Order and gap logic with lap differences |
| 6 | Bots: `racingline` (+ strategist SC pit logic), `gapfollow`, `simple`, recovery tweak | 1.5 days | Bots getting caught by the host cap; strategy for cheap stops |
| 7 | 3D model: source/approve (blocked on the user) or build stand-in; import tool; `SafetyCarRender`; light bar; viewer 1 and 2 draw | 1-2 days (model supplied) / 2-3 (stand-in) | Licence, quality, wheel split, scale |
| 8 | HUD/timing tower, director camera, sound, results/JSON/log, replay | 1.5 days | Many small touchpoints in `hud*.cpp`, `main.cpp` (1.5k lines) |
| 9 | Tests, soak, docs (`ROBOTS.md`, README, `CREDITS.md`) | 1.5 days | Flaky determinism across sandbox |

Total about 12-16 days of focused work; steps 1-3 are a shippable first milestone (yellow flags + VSC, about 3-4 days) and the real SC follows. Biggest risks: (a) host speed caps interacting with robot control (mitigation: soft limiter, grace for ABI 14, tests with every bot); (b) the field bunching rules (tune on several tracks); (c) the model (needs the user's input); (d) false positives in detection (tune with soak runs); (e) changing results of existing benchmark races (mitigation: `off` switch and an `sc_off_unchanged` test; default on only for new races).

## 12. Things I need from the user

1. A safety-car 3D model, or a go-ahead to source one (CC BY / CC0 only), or accept a stand-in built from primitives. Preferred car: Mercedes SLS AMG (2013) or AMG GT?
2. Default `auto` for the SC in all races, or only in the viewer / when `--safety-car auto` is passed?
3. Do pits stay open under SC (my default, realistic) or close until the field has bunched (older F1 rule)?
4. Red flags: out of scope here (my default); a first-lap crash is then only a yellow/SC.
5. Should unlapping (step 5) be in the first release? Default: no.
