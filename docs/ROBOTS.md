# Writing a robot

A robot is a shared library that drives one or more cars. The whole contract is
one C header, [`include/rr/robot_api.h`](../include/rr/robot_api.h), so a robot
can be written in C, C++, or anything else that can export a C function.

The design follows TORCS: the host owns the physics, calls your `drive()` at a
fixed rate (50 Hz by default) with a sensor snapshot, and applies the controls
you return until the next call.

## The smallest robot

```c
#include "rr/robot_api.h"
#include <stdlib.h>

static void* create(const RRTrackInfo* track, const RRCarSpec* car, int index,
                    const char* params, RRRobotConfig* config) {
    return calloc(1, 1);  /* your per-car state */
}

static void drive(void* self, const RRSensors* in, RRControl* out) {
    out->steer = 3.0f * (-in->angle - 0.5f * in->track_pos);  /* line up with the track, stay central */
    out->accel = in->speed_x < 25 ? 0.5f : 0.0f;  /* gently: full throttle in 1st gear spins the car */
}

static void destroy(void* self) { free(self); }

static const RRRobotApi api = {RR_ABI_VERSION, "tiny", "me", create, drive, destroy, NULL, NULL};
RR_EXPORT const RRRobotApi* rr_robot_entry(void) { return &api; }
```

Build it and race it:

```sh
cc -O2 -shared -fPIC -I path/to/raylib-racers/include tiny.c -o tiny.so
./rr_race --car ./tiny.so --car racingline
```

Or put it in the project as `bots/tiny/tiny.c` and rebuild. Every folder under
`bots/` (except `common/`) that holds `.c`/`.cpp` files is built as a robot named
after the folder, with no CMake edits; it lands in `build/bots/` and can be
named as `--car tiny`. Re-run the build after adding the folder (CMake
re-scans `bots/` by itself).

## Lifecycle

| Call | When | Notes |
|---|---|---|
| `rr_robot_entry()` | library load | return a static `RRRobotApi`; set `abi_version` to `RR_ABI_VERSION` (ABI 15; the host also loads robots built for ABI 2 and later) |
| `create(track, car, index, params, config)` | once per car | return your state, or `NULL` to refuse. Plan here: you get the full track geometry and car spec. |
| `drive(self, sensors, control)` | every 1/robot-hz s | `control` arrives zeroed except `gear`. Fill it in. |
| `destroy(self)` | end of race | free your state |
| `debug_path(self, xy, max)` | viewer frames (optional) | write up to `max` (x, y) points; the viewer draws them in the car's colour |
| `session_end(self, summary)` | end of the session, before `destroy` (optional, ABI 8) | how the session went (`RRSessionSummary`: laps, best lap, lap times, tyres, fuel); the last chance to write notes to the weekend memory |

The same library can drive several cars in one race (`--car racingline --car
racingline`), so keep state in the pointer you return from `create()`, not in
globals.

## Race weekends (ABI 8)

A weekend is three sessions, and every car gets a fresh robot (`create()` to
`destroy()`) for each one:

| Session | `config->session` | What happens |
|---|---|---|
| Practice | `RR_SESSION_PRACTICE` | alone on track, up to `config->session_laps` laps (15 by default). Any tyres, pits open, no tyre-set limit: try compounds, measure wear and fuel |
| Qualifying | `RR_SESSION_QUALIFYING` | alone: an out lap and two flying laps. The best lap sets the grid |
| Race | `RR_SESSION_RACE` | everyone together |

Testing mode runs with `RR_SESSION_TEST`. `sensors->session` repeats the
session while driving.

**Weekend memory.** `config->memory` points at `config->memory_size`
(`RR_SESSION_MEMORY`, 256 KiB) bytes that belong to your car for the whole
weekend: zeroed before practice, the same bytes in qualifying and the race,
thrown away afterwards. It is the only thing that carries from one session to
the next (robots may not keep files), so put your notes there: braking points,
grip per corner, how many laps a set of softs lasted. The pointer stays valid
until `destroy()`. A quick race with no weekend gets a fresh, zeroed memory.

```c
typedef struct { unsigned magic; int practice_laps; float soft_wear_per_lap; } Notes;
Notes* notes = (Notes*)config->memory;
if (notes->magic != 0x4E4F5445) { memset(notes, 0, sizeof *notes); notes->magic = 0x4E4F5445; }
```

**Turns.** `track->turns` lists the corners (`track->num_turns` of them),
numbered from the start line like a real circuit's: `RRTurn` gives each one's
direction, start, apex and end distance, tightest radius and the angle it turns
through. They come from the track's shape, so the ids are the same in every
session of the weekend, which makes them good keys for per-corner notes. While
driving, `sensors->turn` is the turn you are in (0 on a straight),
`sensors->next_turn` the next one ahead and `sensors->next_turn_ds` the
distance to its start.

## Competition rules

Contests run robots with `--sandbox --cpu-cap MS` (see
[COMPETITION.md](COMPETITION.md)). Then your robot runs in its own process
and cannot open files, sockets or threads, so keep everything in memory and
carry notes between sessions in the weekend memory. Each `drive()` call has a
CPU budget: an answer over it is ignored (the car keeps its last controls), and
more than 50 of those retire the car. Do expensive planning in `create()`.
Anything you `printf` goes to the simulator's stderr.

## Sensors (`RRSensors`)

SCR / TORCS-style sensors:

| Field | Meaning |
|---|---|
| `angle` | car heading minus track direction, rad. Positive: nose points left of the track axis |
| `track_pos` | 0 on the centreline, +1 at the left tarmac edge, -1 at the right. Beyond ±1 you are off the tarmac |
| `track[19]` | range finders to the tarmac edge, m (max 200). Directions come from `config->track_sensor_angles` (degrees, positive left), which you may change in `create()`. All -1 when off the tarmac |
| `opponents[36]` | nearest car in each 10° sector, m (200 if none). Sector `i` covers [-180+10i, -170+10i) degrees; 0° is straight ahead |
| `speed_x`, `speed_y`, `yaw_rate` | body-frame velocity (x forward, y left) and yaw rate |
| `rpm`, `gear`, `wheel_spin` | `wheel_spin` > 0 means the rear tyres are past their grip: use it for traction control |
| `damage` | accumulated collision damage, repaired in the pits. Growing linearly to 8000 it costs up to 35% of the downforce, 12% of the engine power and 8% of the mechanical grip, and adds 10% drag |

Race state: `dist_from_start`, `dist_raced`, `lap`, `race_laps`, `race_pos`,
`num_cars`, `cur_lap_time`, `last_lap_time`, `best_lap_time`.

Ground truth, like a TORCS robot gets: world pose `x`, `y`, `yaw`, the nearest
centreline sample `track_index`, and `on_track`. `surface` (ABI 11) is what is under the
car's centre: `RR_SURF_TARMAC`, `_KERB`, `_GRASS`, `_GRAVEL`, `_DIRT`, `_PIT` or `_RUNOFF`. Kerbs and run-off
grip almost like tarmac (97% and 95%), grass 70% with extra drag, gravel 55% with more, dirt 65%.

Wheels and track limits (ABI 12): `wheel_track_pos[4]` and `wheel_surface[4]` (front left, front right,
rear left, rear right) give each wheel's lateral position (m from the centreline, + = left; the white line is
at +-`half_width` of the track point there) and surface; `wheels_outside` counts the wheels beyond the line.
In a race, all four wheels beyond the white line for `RR_TRACK_LIMIT_DWELL` (0.25 s) is a strike, and another
for every 4 s it stays out. The first two strikes are warnings, each later one adds 5 s to the race time (it
shows in `penalties` / `penalty_time` and the race log). Putting two wheels over the line, on a kerb or run-off,
is free. No strike while the car is not in control: spun (more than 0.6 rad off the track direction), the front
tyres past their limit or the car sliding sideways (over about 7 degrees), or within 2 s of contact with a car or a
barrier, nor in the pit area. `track_limit_strikes`, `track_limit_exempt` and `track_limit_dwell` show the state.
The range finders (`track[]`) still read -1 once the car's centre is off the tarmac.

Consumables and pit:

| Field | Meaning |
|---|---|
| `fuel` | litres left. Fuel weighs `fuel_density` kg/l; at 0 the engine stops (5 s stopped with an empty tank is a DNF) |
| `tire_wear[2]` | front, rear: 0 new .. 1 worn out |
| `tire_grip` | grip multiplier from compound and wear (both axles averaged), 1 = new medium. Leaves out temperature: see `axle_grip` |
| `tire_compound`, `laps_on_tires` | `RR_TIRE_SOFT` / `MEDIUM` / `HARD`, or `INTER` / `WET` (ABI 15), laps since they were fitted |
| `pit_state` | `RR_PIT_NONE`, `RR_PIT_LANE` (speed limited), `RR_PIT_SERVICE` (in the box, controls ignored), `RR_PIT_DONE` (serviced, still in the lane) |
| `pit_stops`, `pit_box_s`, `service_time_left` | completed stops, where this car's box is (track `s`), time left while serviced |

What the tyres are doing (ABI 3), the signals a driver feels through the seat:

| Field | Meaning |
|---|---|
| `grip_use[2]` | front, rear: force asked of the axle over what it can give, worst wheel. ~0.9-1.0 is the limit; past ~1.1 the axle is sliding. Front high and rear low = understeer; rear high off throttle = oversteer; rear high on throttle = wheelspin |
| `slip_angle[2]` | front, rear slip angles, rad. Rear larger than front = the rear is stepping out |
| `accel_x`, `accel_y` | body-frame acceleration, m/s² (y + = left), as the suspension feels it |
| `wheel_load[4]` | N on each wheel: front left, front right, rear left, rear right |

Tyre temperature and other cars' air (ABI 4):

| Field | Meaning |
|---|---|
| `tire_temp[2]` | front, rear tyre temperature, °C. Tyres leave the warmers at 80 °C (race start and after a stop) |
| `tire_temp_window[2]` | the fitted compound's working window, low and high, °C: soft 85-105, medium 95-115, hard 105-125. Below it the tyre loses 0.25% grip per °C and grains (wear +1.5% per °C); above it 0.2% per °C and blisters (wear +6% per °C, so 17 °C over doubles the wear) |
| `tire_temp_wheel[4]` | (ABI 7) each tyre's temperature, °C: front left, front right, rear left, rear right. Each tyre's grip follows its own temperature; `tire_temp` is the mean of each axle's two |
| `brake_temp[4]` | (ABI 7) each brake disc's temperature, °C, same order. Braking heats the discs; their heat soaks through the wheel rims into the tyres with a lag of a minute or so, so heavy braking warms the tyres a little over the following laps |
| `brake_temp_window[2]` | (ABI 7) 350-1000 °C. Below it the brakes bite less (75% of full force when stone cold), above it they fade (0.2% per °C, down to 60%) |
| `axle_grip[2]` | front, rear grip multiplier right now: compound x wear x temperature |
| `ambient_temp` | air and track temperature (`--ambient`, default 25 °C) |
| `slipstream` | drag reduction from the car ahead, 0 .. 0.45 (strongest right behind it, gone 60 m back or 3.5 m to the side) |
| `dirty_air` | downforce lost to the car ahead, 0 .. 0.10, more of it at the front (gone 40 m back or 3 m to the side) |

Heat comes from the same sliding work that wears the tyres (cornering slip
in full, braking and traction slip in part) plus rolling under load, and the
airflow takes it away, more at speed. Driving harder or following closely
(dirty air makes the front slide) heats the tyres; lifting or a cleaner line
cools them.

Rain (ABI 15). The whole track has one water level that rises with the rain and dries after it:

| Field | Meaning |
|---|---|
| `rain` | falling now: 0 none .. 1 heavy |
| `track_water` | mm of water on the road, the same all round the track: about 0.25 damp, 1 wet, 3 the heaviest rain |
| `track_grip` | grip multiplier of that water for the tyres you are on, 1 = dry. `tire_grip` and `axle_grip` leave it out: multiply |
| `compound_grip[RR_NUM_TIRES]` | by `RR_TIRE_*`: the grip of a new, warm set of each compound on the road as it is now |
| `wet_race` | 1 once the race has been wet: the two-compound rule is off |

`RRRobotConfig.track_water` and `.rain` give the conditions at the start, for the choice of tyres. New-tyre grip
(`RR_WATER_GRIP`, straight lines between the columns):

| Tyre | Dry | 0.25 mm | 1 mm | 3 mm |
|---|---|---|---|---|
| Soft | 1.05 | 0.75 | 0.45 | 0.25 |
| Medium | 1.00 | 0.72 | 0.42 | 0.22 |
| Hard | 0.965 | 0.70 | 0.40 | 0.20 |
| `RR_TIRE_INTER` (window 60-90 C) | 0.92 | 0.95 | 0.85 | 0.55 |
| `RR_TIRE_WET` (window 45-75 C) | 0.85 | 0.90 | 0.95 | 0.80 |

Water also cools the tyres, so slicks fall below their window, while wet weather tyres overheat and wear out on a dry
road. Nobody tells you what the sky does next. `bots/common/rr_weather.h` has helpers: the grip of any tyre in any
water, and the water some seconds ahead if the rain stays as it is. A robot built for ABI 14 or older knows nothing of
this: if the track is wet when it starts or stops for tyres its crew fits wet weather tyres, but it does not slow down
or stop by itself when rain catches it on slicks, and will most likely crash.

KERS and DRS (ABI 10), on the 2013 car only (`specs/f1_2013.json`; all zero or
`RR_DRS_NONE` on cars without them). Both are off until you ask: set
`RRControl.kers` and `RRControl.drs`.

| Field | Meaning |
|---|---|
| `kers_store` | J in the store. The car starts with a full store (4 MJ) |
| `kers_deploy_left` | J the store may still release this lap (4 MJ a lap, then it starts again at the line) |
| `kers_harvest_left` | J the motor-generator may still recover this lap (4 MJ a lap) |
| `kers_power` | W now: positive while deploying, negative while recovering |
| `drs_state` | `RR_DRS_NONE` (no DRS, or not allowed: wet track, first two laps of a race, pit lane), `RR_DRS_OFF` (allowed, not earned), `RR_DRS_ARMED` (earned, the zone is ahead), `RR_DRS_AVAILABLE` (in the zone: request it), `RR_DRS_OPEN` |
| `drs_open`, `drs_zone`, `drs_next_zone`, `drs_next_ds` | the flap is open; the zone index we are in (-1 outside); the next zone and the metres to its start (0 inside it) |
| `drs_gap` | seconds behind the car ahead when we last crossed a detection point, -1 if none |

`RRTrackInfo.drs_zones[num_drs_zones]` lists the zones (`detect_s`, `start_s`,
`end_s`; they may wrap the start line). Tracks may give their own with
`drs <detect> <start> <end>` lines; without any, the longest straights of 450 m or
more (at most three) get one, starting 40 m after the corner and ending 130 m before the next.

- **KERS** is a 120 kW motor-generator on the crankshaft (the 2014 ERS-K figure, not 2013's 60 kW) (`RRCarSpec.kers_power`).
  `RRControl.kers` (0 .. 1) is the share of that power to add to the engine, scaled by the
  throttle, as torque (at most 200 N m at the crank). It stops at 4 MJ a lap
  (33 s at full power) and when the store is empty. Braking recovers energy
  automatically: the motor-generator takes up to 120 kW of the rear braking force (the
  total braking is what the pedal asks for), 4 MJ a lap at most, and 85% of that reaches the
  4 MJ store. Deploying loses 10% on the way out (4 MJ a lap at the crank costs 4.44 MJ from the store), so a braking-and-deploy round trip returns about 77%. The lap limits count energy at the motor-generator's shaft. Its weight is in the car's 642 kg. Fuel use is the engine's alone.
- **DRS** opens the rear-wing flap: drag x0.78 and downforce x0.90 (all lost at the rear axle,
  so the balance moves forward), over about 0.25 s (closing takes 0.15 s). In a race, a car
  earns it for a zone when it is within `RR_DRS_GAP` (1 s) of the car ahead when it crosses
  the zone's detection point, and only from lap `RR_DRS_FIRST_LAP` (3); a wet track (0.1 mm of water)
  switches it off. In practice, qualifying and testing it is free in every zone. Once `drs_state` is
  `RR_DRS_AVAILABLE`, hold `RRControl.drs` = 1: the flap stays open until you let go, touch
  the brake (`brake` >= 0.02), leave the zone or enter the pit lane. It must be requested
  again for the next zone.

Flags (ABI 3):

| Field | Meaning |
|---|---|
| `blue_flag`, `blue_flag_car`, `blue_flag_ds` | a car that is lapping you is within `RR_BLUE_FLAG_RANGE` (60 m or 1.2 s) behind: let it by. Holding it up within 30 m for more than `RR_BLUE_FLAG_LIMIT` (8 s) costs a `RR_BLUE_FLAG_PENALTY` (5 s) time penalty, added to your race time (once per lapping car) |
| `penalties`, `penalty_time` | time penalties so far and the seconds they add (not counting `penalty_owed`, penalties still to serve in a stop, ABI 13) |

Other cars, for racecraft: `nearby[num_nearby]` lists up to 8 cars, nearest
first by track distance. Each `RROpponent` has `ds` (track distance, + ahead),
`lateral` (their offset from the centreline, m), `speed`, their position and
heading in your body frame (`rel_x`, `rel_y`, `rel_yaw`), `race_pos`,
`pit_state` and `laps_ahead` (negative: a backmarker you are lapping).

## Controls (`RRControl`)

| Field | Range | Notes |
|---|---|---|
| `steer` | -1 .. 1 | +1 is full left; multiply by `car->max_steer` for the road-wheel angle |
| `accel`, `brake` | 0 .. 1 | |
| `gear` | -1 .. num_gears | ignored with automatic gears (the default) except `-1`, which selects reverse once the car is nearly stopped. Set `config->auto_gear = 0` in `create()` to shift yourself |
| `status` | 64 chars | shown in the viewer's car panel |
| `debug[8]` | floats | written to the telemetry CSV as `d0..d7` |
| `pit_request` | 0 / 1 | keep it set while driving to your box |
| `pit_fuel` | litres | fuel to add, clamped to the tank |
| `pit_tires` | 0 or `RR_TIRE_*` | 0 keeps the tyres |
| `pit_repair` | 0 / 1 | repair all damage |
| `pit_window[2]` | laps | optional (ABI 5): earliest and latest lap of your next planned stop, 0 = none. The viewer shows it |
| `pit_plan_tires` | 0 or `RR_TIRE_*` | optional (ABI 5): the compound you plan to fit then |
| `kers` | 0 .. 1 | (ABI 10) share of the KERS power to deploy, scaled by `accel`; 0 only recovers |
| `drs` | 0 / 1 | (ABI 10) hold at 1 to open the DRS flap while `drs_state` is `RR_DRS_AVAILABLE` |

## Fuel, tyres and pit stops

The physics is in `src/core/car.cpp`; the numbers a strategy needs are:

- **The car** is modelled on a 2004-2010 F1 car: 605 kg with the driver, a
  19,000 rpm V10 of about 660 kW, 7 gears, roughly 2.5x its weight in downforce
  at 300 km/h. A good lap of the circuit is about 53 s, ~305 km/h at the end of
  the straight, ~4.4 g in fast corners.
- **Fuel** burns in proportion to engine work: about 2.3 l per lap of the
  circuit at racing speed. The tank holds 65 l on every track, which is about
  28 laps of the circuit and fewer on longer tracks. A full tank adds 49 kg. `--fuel-rate X` scales consumption.
- **Tyres** wear in proportion to sliding work (cornering, braking, wheelspin).
  A medium loses about 0.02-0.03 per lap of the circuit, and a worn tyre slides
  more, so the rate grows through a stint. Grip falls 7% from new to wear 0.7,
  then off a cliff (-0.8 per unit of wear beyond 0.7). Softs grip 5% more and
  wear 2x faster; hards grip 3.5% less and wear 0.72x. Temperature outside
  the compound's window costs grip and adds wear (see ABI 4 above).
  `--wear-rate X` scales wear (handy for forcing stops in short races).
- **Slipstream**: a car up to 60 m behind another and within 3.5 m of its
  line has up to 45% less drag, so a faster car can close up on a straight
  and pull out to pass.

Starting fuel and tyres are set in `create()` through `config->initial_fuel`
and `config->tire_compound`. When the team has picked the starting tyres
(`--tires`, or the viewer's Grid page) `config->starting_compound_set` is 1,
`tire_compound` already holds that choice and changing it has no effect: plan
the fuel around it. `config` also tells you the race (ABI 5): `race_laps`,
`two_compound_rule`, the `fuel_rate` and `wear_rate` multipliers and
`ambient_temp`. In testing sessions (ABI 6) `pits_closed` is 1 (also in the
sensors): pit requests are ignored, so plan to run to the flag; and when the
team has chosen the starting fuel (`--fuel`, the viewer's Testing setup)
`starting_fuel_set` is 1 and `initial_fuel` already holds it.

**Testing an algorithm.** The viewer's Testing session runs one car alone and
graphs everything (see the README). The same recording works without a window:

```sh
./rr_race --car myrobot --params "grip=0.8" --laps 10 --no-pits --fuel 25 \
          --tires medium --quiet --test-log test_runs
```

saves `test_runs/run_NNNN/summary.json` (lap and sector times, fuel and wear
per lap, tyre temperatures, top and minimum speed, throttle and brake use,
and the moments worth a look: off track, contact, oversteer, understeer,
wheelspin, spin, stopped, with the lap and distance) and `telemetry.csv` (the
car 25 times a second). `test_runs/runs.json` collects every run's setup and
times, so a script or an AI tool can compare parameter sweeps.

**The pit lane.** `track->pit` describes it: `side` (+1 left), the stretch of
track it runs along (`entry_s` -> `lane_start_s` -> `lane_end_s` -> `exit_s`), the
lateral centre of the fast lane (`lane_offset`) and of the boxes (`box_offset`),
and the `speed_limit`. Between `lane_start_s` and `lane_end_s` a wall separates
the lane from the track, so you must have moved across before `lane_start_s`.

A stop, step by step:

1. Before `entry_s`, decide to stop and steer off the racing line towards
   `lane_offset`, braking to the limit by the entry line (`entry_s`; ABI 13, see
   below. Older robots only have to be at the limit by `lane_start_s`).
2. In the lane (`pit_state == RR_PIT_LANE`) the host's limiter cuts throttle
   above `speed_limit`. Set `pit_request` and the order fields.
3. Move to `box_offset` and stop within about 2.5 m of `pit_box_s`. The crew
   starts: `pit_state` becomes `RR_PIT_SERVICE` and the car is held still for
   `RR_PIT_SERVICE_BASE` (2 s) + max(fuel / `RR_PIT_FUEL_RATE` (2.5 l/s),
   `RR_PIT_TIRE_CHANGE` (3.5 s) if changing tyres) + `RR_PIT_REPAIR_PER_1000`
   (1 s) per 1000 damage when repairing, all times the car's
   `pit_service_scale`.
4. When `pit_state` turns to `RR_PIT_DONE`, drive back to `lane_offset`, then
   rejoin the track after `lane_end_s`.

**Pit road rules and penalties to serve (ABI 13).** The *pit road* is the part of
the track from the entry line (`entry_s`) to the exit line (`exit_s`) that is on the pit
side of the white line (`pit_zone` is 1 there; `pit_speed_limit` is the limit). For a robot
built for ABI 13 or later:

| Rule | Penalty |
|---|---|
| Speed: more than `RR_PIT_SPEED_TOLERANCE` (0.5 m/s) over the limit on the pit road. Be at the limit *at* the entry line | `RR_PEN_PIT_SPEEDING` (5 s), `RR_PEN_PIT_SPEEDING_HIGH` (10 s) if more than `RR_PIT_SPEED_HIGH` (1.4 m/s, about 5 km/h) over; once per visit, the worse one counts |
| Exit line: after the lane, keep the car's centre on the pit side of the white line until `RR_PIT_EXIT_MARGIN` (15 m) before `exit_s` | `RR_PEN_PIT_EXIT` (5 s) |

`pit_limiter` (`RRControl`) engages the host's limiter, which cuts the throttle and brakes
above the limit anywhere on the pit road; it cannot be at the limit for you at the entry
line. `pit_speeding` shows how far over the limit the car is and `pit_limiter` (`RRSensors`)
whether the limiter is acting. Robots built for older ABIs get the limiter automatically in
the lane (`lane_start_s` to `lane_end_s`, as before) and these two rules do not apply.

Causing a collision applies to every robot, in races only: the car whose nose hits another
car's side or rear at a closing speed of at least `RR_PEN_COLLISION_SPEED` (3 m/s) gets
`RR_PEN_COLLISION` (5 s), and `RR_PEN_COLLISION_HIGH` (10 s) from `RR_PEN_COLLISION_HIGH_SPEED`
(10 m/s). Wheel to wheel, head-on, and a car that was itself just knocked into another (within 1 s)
are racing incidents. Contact penalties are 2 s apart at most.

These three penalties are *served*: they are owed (`penalty_owed`) and the next stop in the
box holds the car still for that long before the crew starts (`service_penalty_left`,
`pit_state == RR_PIT_SERVICE`), with the crew's hands off the car. A stop with nothing to
fit (`pit_request` set, no fuel, tyres or repair) only serves the penalty and does not count
as a pit stop. Whatever is still owed when the car takes the flag is added to the race time.
Track limit, blue flag and two-compound penalties keep adding to the race time at once. The
race log lists served penalties with 0 s when given and a line when served (`penalty_served`
in the JSON, per stop and per car).

**Incidents, yellow flags and the virtual safety car (ABI 14).** In races the host watches for
incidents: a hard crash (a wall hit over 8 m/s or a car impact over 6 m/s, after which the car is
nearly stopped), a car standing still on the track for 3 s, or one across the track (angle over
1.9 rad) for 1 s. Such a car is *held*: the host brakes it and ignores its controls
(`held` is 1) so it cannot drive back into traffic, and releases it when the track behind it
is clear (nobody within 40 m, nobody arriving within 7 s; a car waiting right behind it does
not count). A released car has 6 s to get going
and is limited to 25 m/s for 10 s; if it is stuck or crashes again in that time, is held for
over 45 s, or is held a third time, it is taken off the track (retired, "removed after
incident"). A car stopped nose to tail behind a stopped car is blocked, not stuck: it is never
held or retired for waiting there. A retired car is gone at once: it leaves `nearby` and the
opponent sensors, has no collisions and no wake, and the viewers stop drawing it. A car that
stalls on the pit exit road (after the lane, before the exit line) for 10 s is retired
("stalled at the pit exit"), elsewhere after 60 s ("stuck"). A finished car is topped up with
a little fuel for its cool-down lap so it never runs dry on the racing line. While a car is held:
- the track from 250 m before it to 30 m after it is **yellow** (double yellow if it is on the
  racing surface): `flag_state`, and `incident_ds` is the distance to the incident ahead;
- the whole field runs under the **virtual safety car** (`vsc_state`): at least one lap (at most
  3 km) and until nobody is held, then 5 s of "VSC ending" before green.
`speed_cap` is the speed the host holds the car to (55 m/s in yellow, 35 m/s in double yellow,
40 m/s under the VSC, 25 m/s after a release), 0 if there is none. A car just behind another may
not run faster than it, so the field closes up without passing. The host enforces the cap for
every robot, ABI 13 and older included; ABI 14 robots get 1 m/s of slack so they can slow down
by themselves. DRS and KERS are off under a flag or the VSC. Overtaking (a car length clear)
after 3 s under a cap costs ABI 14 robots a 5 s penalty served in the pits. `--vsc off` turns
all of it off. The constants are `RR_FLAG_*`, `RR_VSC_*`, `RR_YELLOW_*`, `RR_VSC_SPEED` and so
on in `robot_api.h`. The race log lists incidents and VSC periods (`incidents` and `vsc` in the
JSON). Robots that do nothing about it keep working: the example robots aim at `speed_cap`
and stay put while held (`rr_safety.h`).

**The timing screen and race rules (ABI 5).** Every team sees the same
timing screen: `timing[num_timing]`, in race order, one `RRTimingEntry` per
car with its position, laps, `gap` to you in seconds (+ ahead, laps
included), last and best laps, `pit_state`, `pit_stops`, the compound fitted,
its age (`laps_on_tires`) and the compounds it has used. Track positions and
other cars' wear and fuel are not on it. `two_compound_rule` says whether the
race requires two different compounds (by default races over 20 laps;
`--two-compounds on|off|auto`); finishing without them costs
`RR_TWO_COMPOUND_PENALTY` (30 s). `compounds_used` is your own mask.

With that a robot can be its own strategist: compare the cost of each number
of stops, place a stop where the car rejoins in clear air (another car's gap
minus your pit loss), stop a lap early to undercut the car ahead, stay out
when it has stopped (overcut), or answer a rival's stop.

`bots/racingline` does all of this (`bots/racingline/strategist.hpp`):

- **Model.** A lap costs the reference lap, plus the compound's pace, plus
  the grip lost to wear, plus 0.023 s per kg of fuel. A stop costs the
  measured pit lane loss plus the service time plus 4 s for the risk of
  traffic and contact on the way in and out, so an extra stop has to earn it.
  Compound priors depend on how hot the car runs its tyres (`heat`): for a
  hot driver the soft barely gains anything and wears 2.75 times as fast as
  the medium; for a cool one it is 2.5% quicker and wears twice as fast. The
  hard wears 0.72 times as fast and is 1.5-3.5% slower. It starts from
  priors (the planned line's lap time, fuel from the track length with a 6%
  margin, wear from `heat`) and replaces them with what it measures: fuel and
  wear per lap since the last stop, clean lap times, the real time lost in
  the pit lane.
- **Plan.** Once a lap, a few hundred metres before the pit entry, it searches
  0 to 3 more stops, the lap of the next one and every compound order, checks
  fuel and tyre life (a planned stint ends by wear 0.7, the current one may
  stretch a little past it) and the two-compound rule, and keeps the fastest.
  The window is every lap for the next stop that costs at most a second more.
- **Racecraft.** Within a few laps of the planned stop it undercuts a car
  less than 1.5 s ahead, covers a car within 3 s behind that has just
  stopped, stays out when the car ahead has just stopped (overcut), and waits a
  lap if it would rejoin less than 1.5 s behind someone.
- **Fuel saving.** When the car is a little short of fuel for the finish
  (less than 13% of what it needs) and the tyres and tyre rule do not need a
  stop anyway, it lifts and coasts into the braking zones instead of making a
  splash stop. Coasting the last 75 m before a braking zone saves about 10%
  fuel for 0.2 s a lap. `save=0..1` forces it (0.3 coasts 75 m, 0.6 150 m).
- **Damage.** It stops to repair only when the time the damage will cost to
  the flag (up to 8% of a lap at 8000 damage) is clearly more than the stop.
- **Must stops.** Not enough fuel to the next pit entry or tyres past the
  cliff force a stop whatever the plan says.
- It publishes the window and the next compound in `pit_window` and
  `pit_plan_tires`; `RL_DEBUG=1` prints its plan each lap and every decision
  to stderr. Its `status` while pitting is the reason for the stop, which the
  race log records with each stop.

It drives a blended path into and out of its box.

## Racecraft

`racingline` also shows a simple approach to wheel-to-wheel racing with the
`nearby` list:

- **Follow**: never close on a car in your path faster than the gap allows.
- **Overtake**: when closing on the car ahead, move to the side that is
  cheapest through the next corners (checked with the speed the track allows
  at that offset), keep the side once alongside, and slow for the tighter or
  wider line.
- **Defend**: when a car on the same lap closes within 25 m behind, cover the
  inside of the next corner with one move, hold it for a few seconds, then
  return to the line.
- **Space**: never steer into a car that is alongside, or across one that is
  closing from behind (`rr_side_limits`). The line, a pass and a defence are
  all clamped to that space; when a pass is squeezed shut the car drops back
  behind instead of forcing it.
- **Aggression**: `attack` (default 1, 0.5 to 2) scales the following gap and
  how early a pass starts; the `spongebob` robot (racingline with other defaults) uses 1.4.
- **Blue flags**: keep to the side away from the lapping car, never attack
  while being lapped, and lift when it is close and the road ahead is not a
  slow corner (`rr_blue_flag_side`).
- **Tyres**: the speed profile assumes tyres in their window and scales with
  `axle_grip` when they are cold or hot; past `heat` °C over the window
  (default 5) it backs off on purpose to cool them.
- **Starts**: it holds its grid lane and eases onto the line over the first
  400 m instead of diving across the field.
- **The limit**: it learns how much grip each 20 m of track really has. A
  stretch where the tyres slid (`grip_use` past 1.1) or the car went off gets
  slower, and so does the braking zone before it; stretches driven well inside
  the limit on clean laps get a little faster each lap (up to `push`). On top
  of that `rr_grip_guard` manages wheelspin and catches oversteer.

Once a car has taken the flag the host takes over gradually: the robot keeps
steering at a reduced pace until the host takes it into the pit lane and parks
it.

Its `pass=0` and `defend=0` parameters switch the behaviours off for
comparison.

## Track and car

`RRTrackInfo` holds the centreline sampled about every metre: position,
direction, distance from the start, half width and signed curvature. That is
enough to plan a racing line (see `bots/racingline`).

Tracks can have hills and banking (ABI 9). `points3` runs parallel to
`points` with the road height `z`, the bank angle (`bank`, + = left edge
higher), the `grade` (dz/ds) and its rate of change `vert_curvature`; all 0 on a
flat track. Distances and curvature stay measured in plan view. The car feels
three things: gravity pulls it back by `g * grade` uphill and pushes it on
downhill (so braking distances change); a banked road holds it into a turn
towards the low side and presses the tyres into the road; and the tyre load
is `g + v² * vert_curvature`, so a compression gives grip and a crest takes it
away, all of it once `v² * -vert_curvature` reaches `g`. `RRSensors` also
gives `z`, `grade` and `bank` under the car. `racingline` folds all three into
its speed plan (`cornerSpeed()`); `rr_stopping_factor()` in `bots/common`
scales braking for the grade underfoot.

`RRCarSpec` gives mass, dimensions, steering lock, tyre friction, aero
coefficients (`drag = drag_coeff * v²`, `downforce = downforce_coeff * v²`),
gearing and brake force, so a planner can estimate cornering and braking limits.
Since ABI 3 it also has the CG height, track widths, aero balance, brake bias,
peak power and the multipliers its team stats give it (tyre wear, fuel
use, pit crew time): cars in one race can differ (see "Car specs and team stats" in the README).

## Parameters and experiments

Everything after `--params` reaches `create()` unchanged. The examples read
`key=value,key=value` with `bots/common/rr_params.h`:

```sh
for g in 0.75 0.8 0.85; do
  ./rr_race --car racingline --params "grip=$g" --laps 3 --quiet --json grip_$g.json
done
```

Races are deterministic: the same command line (and `--seed` when `--noise` is
used) gives the same result, so differences come from your change, not chance.
`--telemetry DIR` writes one CSV per car at the robot rate.

## Helpers in `bots/common`

- `rr_params.h`: read numbers out of the params string.
- `rr_recovery.h`: drop-in "get unstuck" behaviour (U-turn when facing the
  wrong way, reverse out of a barrier). Call `rr_recover()` first in `drive()`.
- `rr_safety.h`: `rr_flag_speed()` is the speed to aim at under a yellow flag or the VSC, and
  `rr_held()` fills the controls for a car the marshals hold (ABI 14).
- `rr_awareness.h`: racecraft and grip helpers all three examples use.
  `rr_side_limits()` narrows the lateral range you may move into around cars
  alongside or closing from behind; `rr_follow_speed()` is a speed cap for not
  running into the car ahead; `rr_blue_flag()` says where to go and how much
  to lift under a blue flag; `rr_grip_guard()` (call it last) is traction
  control plus oversteer and understeer handling from `grip_use` and
  `slip_angle`.

## The example robots

| Robot | Language | Uses | Idea |
|---|---|---|---|
| `simple` | C | SCR sensors + nearby cars | align with the track axis, target speed from the free distance ahead (never pits) |
| `gapfollow` | C++ | SCR sensors + nearby cars | steer towards the longest forward range finder, dodge cars ahead (never pits) |
| `racingline` | C++ | track geometry + pose + nearby cars | minimum-curvature line, friction-limited speed profile re-planned for fuel and tyres and learnt per stretch of track, pure pursuit, pit strategy, overtaking and defending |

All three use `rr_awareness.h` for side awareness, following, blue flags and
the grip guard.
