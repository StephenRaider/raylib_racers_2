# Weather for RR2: design discussion (nothing implemented)

Status: discussion only. Based on a read of the repo at `cd10219` (ABI 14, 10 stats, budget 50) and the other
plans in this folder. Every point is tagged:

- **[code]** checked in the repo (file given)
- **[est]** general F1 and tyre-physics knowledge, or my estimate, to be calibrated in the sim

## 1. What already exists

| Piece | State | Where |
|---|---|---|
| `--wet` flag | A bool that only switches DRS off. Help text: "there is no rain model yet". [code] | `config.hpp:47`, `config.cpp:43,126`, `race.cpp:921` |
| Compounds | Only soft, medium, hard (`RR_TIRE_*` 1..3). Grip x1.05 / 1.0 / 0.965, wear x2.0 / 1.0 / 0.72, windows 85-105 / 95-115 / 105-125 C. [code] | `robot_api.h:63`, `car.cpp:64-66` |
| Inter and wet tyres | **Textures only.** The v2 viewer can draw tread patterns (5 grooves wet, 3 intermediate) and green and blue lettering (tyre looks 3 and 4). The sim and the API know nothing about these compounds. [code] | `apps/viewer2/car_render.cpp:266-314`, `car_render.hpp:42,85` |
| Temperatures | Per-tyre, per-disc, per-rim temperatures; one `ambient` for air and track (default 25 C); tyres start at 80 C. [code] | `car.hpp:179`, `car.cpp:411-433` |
| Air vs track temp | Open TODO item 1. [code] | `docs/TODO.md` |
| Surfaces | `tarmac 1.00, kerb 0.97, grass 0.70, gravel 0.55 ...` as `muScale` plus extra drag, per wheel. Set by track geometry only. [code] | `track.cpp:505`, `car.hpp:138` |
| Tyre force | Pacejka-like lateral force and a friction circle. `mu` is scaled by compound x wear x temperature x load in one place (`muW[w]`). [code] | `car.cpp:304-327` |
| Brakes | Disc temperature gives force 0.6 to 1.0. Lockup follows from `muW` through the friction circle. [code] | `car.cpp:92-96,350` |
| DRS | Already off for `--wet`. [code] | `race.cpp:921` |
| Sky and fog | Three HDRIs (partly cloudy, overcast soil, mud road), cycled with a key. Fog is one constant. An overcast sky already exists as an asset. [code] | `assets/sky/*.json`, `renderer2.cpp:228-237`, `renderer.cpp:1055-1059` |
| Particles | Tyre smoke and dust only. No spray. [code] | `apps/viewer/effects.cpp:44-60` |
| Flags | Yellow, double yellow, VSC, incident holds and penalties (ABI 14). Safety car and red flag are plan-only. [code] | `robot_api.h:496-540`, `safety_car_plan.md` |
| Two-compound rule | 30 s penalty, no wet exemption. [code] | `robot_api.h:74` |
| Bots | `racingline` plans speeds from `tire_mu * grip * tire_grip` and learns a grip multiplier per 20 m. `tire_grip` is compound x wear, no temperature. [code] | `racingline.cpp:297-303,1076-1110,1175-1181`, `robot_api.h:326` |
| Randomness | One RNG from `--seed`, used for sensor noise; the rest is deterministic. [code] | `race.cpp:97` |
| README | Lists "no weather" under limits. [code] | `README.md:259` |

Summary: the visual inter and wet tyre assets and the DRS rule exist, and grip and temperature go through one
place. Everything that makes weather matter (water, grip, compounds, sensors, race control) is missing.

## 2. How to model it

### 2.1 State

- **Rain intensity** `R(t)`, 0..1, global at first, from a scripted forecast.
- **Water depth** `w` in mm per track bin (20 m along, a few lateral bands: racing line, off line, outside), updated at
  about 5 Hz: `dw/dt = rain_in(R) - drain(camber, slope) - evaporation(track temp, sun) - wipe(traffic)`. Cars pushing
  water off the line is what makes the dry line. Use the same grid as the learnt grip and as rubber-on-track
  (TODO item 2): build one `TrackSurfaceMap` for both. [code: 20 m bins exist in racingline; est: design]
- **Track temperature** separate from air. Rain cools it quickly, sun warms it. This is TODO item 1 and must come
  first. [est: 20 to 30 C drop within minutes of real rain]
- **Standing water** where the height profile has low points (`RRTrackPoint3` heights exist [code]; the puddle rule is est).

### 2.2 Grip (apply at `muW[w]`, `car.cpp:326`)

Multiplier on dry grip by water depth [est, to calibrate]:

| Compound | Dry | Damp (<0.3 mm) | Wet (1 mm) | Deep (3 mm+) |
|---|---|---|---|---|
| Soft | 1.05 | 0.75 | 0.45 | 0.25 |
| Medium | 1.00 | 0.72 | 0.42 | 0.22 |
| Hard | 0.965 | 0.70 | 0.40 | 0.20 |
| Intermediate (new) | 0.92 | 0.95 | 0.85 | 0.55 |
| Wet (new) | 0.85 | 0.90 | 0.95 | 0.80 |

Real F1 reference: intermediates are about 8 to 12 s a lap slower than slicks, wets 15 to 20 s slower, on a mixed
lap. [est] The sim should land near that through its own numbers.

Other effects [est]:
- First minutes of light rain on a rubbered track are slippery: an extra -10 to -15% for a few minutes.
- Kerbs and painted lines drop to about 0.55 to 0.65 wet (today 0.97 dry [code]). Grass about 0.4 wet. Gravel keeps its
  drag, and loses little grip.
- Aquaplaning above about 2 mm: grip collapses with speed (slicks above about 70 m/s, wets above about 40 m/s in deep water).

### 2.3 Temperatures

- The tyre heat model is `t += (heat - cool*(t - amb))/cap*dt` [code `car.cpp:429`]. Water adds cooling proportional to depth and
  speed, and `amb` becomes track temperature.
- New windows [est]: intermediates about 60-90 C, wets about 50-80 C. Slicks fall out of their window in the wet and lose
  0.25% grip per C below it [code `car.cpp:74`] on top of the water loss, with no extra code.
- Discs run cooler in the wet (window 350-1000 C, 0.75 force when cold [code `car.cpp:92`]); tune brake cooling by wetness.
- No engine temperature model exists [code, TODO 3]. Cooler air gives a little power (about 1% per 3 C [est]), which needs
  air temperature to be separate.

### 2.4 Aero, KERS, DRS

- DRS: replace the `wet` bool by `wetness > threshold` so it returns as the track dries [code `race.cpp:921`]. Real F1 leaves
  this to race control.
- Downforce: unchanged. Spray affects visibility, not aero. Aero grip is independent of water, so downforce is worth more.
- KERS: the friction circle already makes a wet exit spin; no special rule needed. `rr_grip_guard` (traction control) in
  racingline matters far more in the wet [code `racingline.cpp:1339`].

### 2.5 Visibility and spray

- Rendering: fog density from rain intensity, the `overcast_soil` sky, wet-road material (lower roughness, darker albedo where
  `w > 0`), puddle decals, rain streaks, spray rooster tails from the existing particle system. Art and shader work, no sim impact.
- Gameplay: bots read the true track geometry, so they don't need to see the road. Recommend **no** sensor-range penalty in
  v1: it makes bots worse in a way that is hard to read.

## 3. Race control

- **Safety car and wet start**: the SC is plan-only [code], so anything better than a standing start on wets depends on it.
- **Red flag** is not implemented and was out of scope for the SC plan [code]. Heavy rain in F1 ends in a red flag. Without it,
  a storm forces the bots through. Rule idea: mean water depth over X plus incidents over N suspends the race; cars go to the
  pits (the end-of-race `coolDownControl` can be reused [code]) and wait on a clock that is not race time. [est]
- **Two-compound rule**: waive it whenever inter or wet tyres were used, or the race was declared wet, as in F1.
- **Pit stops**: unchanged; wet to slick is just a tyre change (3.5 s [code `robot_api.h` RR_PIT_TIRE_CHANGE]).
- **Track-limit penalties**: could be relaxed while `w > 0.5 mm`. Not for v1. [est]

## 4. API and bots

### 4.1 What a bot needs

A bot can infer wetness only after it slides (`grip_use`, `slip_angle`, `axle_grip` against `tire_grip`). Minimum additive sensors (ABI 15):

| Field | Meaning | Needed for |
|---|---|---|
| `track_wetness` | 0 dry .. 1 flooded, at the car | grip planning now |
| `rain` | intensity 0..1 now | spotting a shower |
| `track_temp` | surface C, separate from `ambient_temp` (air) | tyre heat planning |
| `wetness_ahead[N]` | depth for the next N bins of 20 m | braking before a puddle, line choice (stage 3) |
| `forecast[k]` | rain at +5, +10, +20 min, noisy | tyre choice and pit timing (stage 3) |
| `RR_TIRE_INTERMEDIATE = 4`, `RR_TIRE_WET = 5` | new compounds | tyres |
| `wet_grip` | the water multiplier for the fitted compound at the car | planning |

Keep `tire_grip` meaning "compound x wear", because racingline divides `axle_grip` by it [code `racingline.cpp:1257`]; put the water
multiplier in a new field. Make the forecast imperfect (cells arrive early or late from the seed) or tyre choice has one right answer.

### 4.2 Effect on existing bots

- **ABI**: bump to 15, additive only, `RR_ABI_MIN_VERSION` stays 2 [code pattern]. The sandbox protocol serialises `RRSensors` as raw
  bytes, so it must be extended in step [code `bot_protocol.hpp:38,77`].
- **Old bots (ABI 2 to 14)** get no new fields but face the same physics. On a wet track `simple` on slicks will spin early.
  Recommended: no host protection for old bots (unlike the VSC cap [code]), a README note, and dry as the default so no existing run changes.
- **Determinism**: weather comes from `--weather <script>` and its own seeded RNG, never wall time or the sensor-noise stream.
  `--weather dry` stays bit-identical to today (the trick the SC plan uses for `--safety-car off`).
- **racingline and the four default drivers** (John F One, Spongebob, Dave, Granny, which are thin wrappers: `dave.cpp` is 4 lines [code]):
  the learnt 20 m grip bins are already a wet-grip estimator, but they learn slowly and only in clean air [code], so they lag
  every change in the water: spins at the start of a shower, slow once it dries. They need a shared weather layer in `bots/common/`
  (grip prior from `track_wetness`, drier-side line, earlier braking, compound choice and crossover), not four rewrites.
  TODO item 6 (cold tyres and lap 1) is the same weakness, and the wet makes it the main failure, so land item 6 first or together.
- **Franz**: I could not find a bot called Franz anywhere in the repo or in the project files (`bots/` has simple, gapfollow, racingline,
  dave, spongebob, granny). If it lives elsewhere, tell me where; I treat it as a normal ABI 14 bot that keeps loading and drives blind.
- **GC edition submissions**: zips carry a `gc_version` and rules in `gc.json` [code `gc_edition_plan.md`]. Add a `weather` field and
  bump the rules version. Suggest GC events stay dry by default, with an announced wet round, and tell submitters which ABI has the sensors.

## 5. Car stats (10 stats, budget 50) in the wet

The stats scale `CarParams` [code `development.json`], and the wet multiplies grip downstream, so each stat moves the right way with no code:

- Downforce, gearbox (smooth throttle), tyre care and pit crew gain value; top speed and engine power lose relative value
  (traction-limited). Handling scales dry `tireMu` and still works under the wet multiplier. KERS and brakes work as now; DRS is off while wet.
- So **no stat change is needed for v1**. The calibration pass in TODO item 5 [code] needs a wet column ("no setup wins in both
  dry and wet"). A possible later change is making mechanical grip count less in the wet.

## 6. Pit strategy and tyre choice

- The choice becomes inter, wet or slick at the start, and when to switch. A noisy forecast makes it a gamble.
- racingline measures each compound's pace in practice and plans from it [README, code]. With 5 compounds and different weather per session it
  cannot carry pace across sessions; key the weekend memory (`rr_weekend.h` [code]) on the weather.
- The crossover from inters to slicks (about when `wetness` drops under 0.15 and the line is dry [est]) is best learnt: time lost per lap on
  inters against the gain of slicks.

## 7. Staged plan

Effort: S about a day, M a few days, L a week or more. (All effort and risk figures are my estimates.)

| Stage | What | Effort | Risk | Needs |
|---|---|---|---|---|
| 0 | Track temperature separate from air (TODO 1) | S-M | low | none |
| 1 | **Minimal weather**: one global `wetness` per race (`--weather dry/damp/wet/drying`, linear over the race); inter and wet compounds with windows and grips; `track_wetness`, `rain`, `track_temp` sensors; DRS off while wet; waive the two-compound rule; HUD and menu; viewer sky, wet-road roughness and inter/wet tyre looks (assets exist). ABI 15 | M-L | medium (ABI, sandbox, menu) | 0 |
| 2 | Bot weather layer in `bots/common/` for racingline and the four drivers | M-L | medium (tuning) | 1, TODO 6 |
| 3 | Dynamic water: per-bin depth, dry line, drying, scripted rain, forecast and wetness-ahead sensors | M-L | medium | 1, 2 |
| 4 | Standing water, aquaplaning, wet kerb and grass grips | M | low-medium | 3 |
| 5 | Race control: safety-car start, red flag, wet track-limit relief | L | high | SC plan |
| 6 | Visuals: rain, spray, puddle reflections, fog from intensity | M-L | low | 1 |
| 7 | Wet stat calibration, GC wet rules | M | low | 1-3 |

**Minimal first version = stages 0 and 1**, with a grip-calibration run in testing mode first (the `tests/tyres` pattern [code]) so
the five compounds give the lap-time gaps in 2.2. It lets you run wet, damp and drying races with all compounds, without puddles or race control.

## 8. Risks

- Sandbox protocol: a missed field in the raw struct silently corrupts sensors. Add a size/layout test (the repo has `tests/limits`, `memcheck`).
- Determinism: give weather its own seeded RNG so dry runs stay bit-identical. [est]
- Bots lag every change in grip; the prior from `track_wetness` is what prevents default drivers spinning all race.
- Old bots crashing in the wet is realistic but ugly in demos; keep dry the default.
- Balance: wet tyres must feel like a decision, not a free win; the crossover must sit in a realistic window.
- Scope creep: keep red flag, spray and aquaplaning out of v1.

## 9. Questions that change the design

1. **Fixed or changing weather?** Fixed per race is stage 1 only. Rain that starts at lap 12 needs stages 3 and 2. Default: fixed first, on the same `wetness` variable stage 3 will drive.
2. **Scripted or random?** Default: scripted (`--weather "dry; rain@lap8:0.6; dry@lap20"`), seeded random later.
3. **Old bots**: let them suffer (my default) or give them a host speed cap?
4. **Forecast to bots**: noisy, about 20 minutes ahead (default), or none?
5. **GC edition**: dry only, or an announced wet round?
6. **Franz**: answered. Franz Hermann is a local-only bot (`bots/franzhermann` on your PC, excluded from git), so I could not read it. It already handles flags, VSC, KERS and DRS, so it is treated like racingline: it keeps loading at ABI 14 and gets the shared weather layer ported in at stage 2. Only a session on your PC can read its code and do that port.
