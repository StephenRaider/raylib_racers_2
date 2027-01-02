# How to build a Raylib Racers bot

A short guide for people and for AI coding agents. Read it top to bottom once; after that, the checklist at the end is all you need.

## 1. What a bot is

A bot is a small library with three functions. The simulator owns the physics and calls you 50 times a second:

```
create()   once at the start: read your settings, look at the track, plan
drive()    every tick: read sensors  ->  decide  ->  write steer / throttle / brake
destroy()  once at the end: free your memory
```

That is the whole contract. Everything else is optional.

## 2. Quick start (5 minutes)

1. Make a folder `bots/mybot/` and put `mybot.c` in it (copy the starter below).
2. Rebuild: `cmake --build build`. Any folder in `bots/` becomes a bot automatically.
3. Race it: `./build/rr_race --laps 3 --car mybot --car simple`
4. Watch it: `./build/rr_viewer --car mybot --car racingline`

A 3-lap race runs in about a second, so you can try ideas very fast.

## 3. The loop every bot runs: sense, decide, act

| Step | Question | Where the data is |
|---|---|---|
| **Sense** | Where am I? How fast? What's ahead? | `in->angle`, `in->track_pos`, `in->speed_x`, `in->track[19]` range finders, `in->nearby[]` cars |
| **Decide** | Where should I be and how fast should I go? | your code: a target line and a target speed |
| **Act** | Turn that into controls | `out->steer` (-1..1), `out->accel` (0..1), `out->brake` (0..1) |

Every bot in the repo, from the 35-line starter to the 1,600-line John F One, is this loop. The big ones just make better decisions.

## 4. A minimal bot that finishes races (35 lines)

Tested on `main`: it finishes a 3-lap race with no hits.

```c
#include <math.h>
#include <stdlib.h>
#include "rr/robot_api.h"
#include "../common/rr_params.h"
#include "../common/rr_awareness.h"

typedef struct { float caution, max_steer, tc; } Bot;   /* per-car state */

static void* create(const RRTrackInfo* track, const RRCarSpec* car, int index,
                    const char* params, RRRobotConfig* cfg) {
    Bot* b = calloc(1, sizeof *b);
    b->caution   = rr_param(params, "caution", 6.0f);  /* m/s^2 we assume we can brake at */
    b->max_steer = car->max_steer;
    b->tc        = 1.0f;                               /* traction control state */
    return b;
}

static void drive(void* self, const RRSensors* in, RRControl* out) {
    Bot* b = self;
    /* SENSE: how far is clear straight ahead? (range finder 9 points forward) */
    float clear = in->track[9];
    /* DECIDE: the fastest speed we could still stop from within that distance */
    float target = clear < 0 ? 10.0f : 12.0f + sqrtf(2.0f * b->caution * fmaxf(0.0f, clear - 15.0f));
    /* ACT: steer to line up with the track and stay central; throttle/brake towards target */
    out->steer = fmaxf(-1, fminf(1, (-in->angle - 0.5f * in->track_pos) / b->max_steer));
    float err = target - in->speed_x;
    if (err > 0) out->accel = fminf(1.0f, 0.3f + 0.25f * err);
    else         out->brake = fminf(1.0f, -0.15f * err);
    rr_grip_guard(in, out, &b->tc, b->max_steer);       /* traction control + slide catching */
}

static void destroy(void* self) { free(self); }

static const RRRobotApi api = {RR_ABI_VERSION, "mybot", "me", create, drive, destroy, NULL, NULL};
RR_EXPORT const RRRobotApi* rr_robot_entry(void) { return &api; }
```

The maths in one line: from speed `v` you can stop in `v² / 2a` metres, so with `d` metres clear you may go `√(2ad)`. That is the same braking rule John F One uses, just applied to one sensor instead of the whole lap.

## 5. Tuning: make it faster with data, not guesses

Read every number you might want to change with `rr_param`, then sweep it:

```sh
for c in 4 6 8 10 12; do ./build/rr_race --laps 3 --car mybot --params caution=$c; done
```

What the starter does when you sweep `caution`:

| caution | best lap |
|---|---|
| 4 | 1:43.5 |
| 6 | 1:32.2 |
| 8 | 1:24.8 |
| 10 | 1:19.3 |
| 12 | 1:15.0 |

For reference, John F One laps this circuit in about 0:53. Races are deterministic, so any change in lap time comes from your change. Add `--json out.json` for results or `--telemetry dir/` for a CSV per car each tick (speed, position, your `out->debug[]` values). Plot those to see where you lose time.

## 6. Levelling up

Each step is a self-contained project. Do them in roughly this order:

| Level | Idea | Skills you practise | See |
|---|---|---|---|
| 1 | Target speed from the range finders (the starter) | kinematics, control | `bots/simple` |
| 2 | Steer towards the longest free direction | geometry, sensing | `bots/gapfollow` |
| 3 | Plan a racing line in `create()` from the track points | optimisation, curvature | `racingline.cpp:206` |
| 4 | Speed profile: corner limit plus a backwards braking pass | physics, dynamic programming | `racingline.cpp:298` |
| 5 | Pure-pursuit steering on your line | robotics, control | `racingline.cpp:1255` |
| 6 | Avoid and pass cars using `in->nearby[]` | state machines, decision making | `racingline.cpp:949` |
| 7 | Pit strategy: measure fuel and wear, search for the best plan | data analysis, search | `bots/racingline/strategist.hpp` |
| 8 | Learn grip per stretch of track across laps and sessions | online learning, statistics | `racingline.cpp:1089` |

`reports/john_f_one_explained.md` walks through levels 3 to 8 as John F One does them.

## 7. Working with an AI agent

These guidelines keep a large bot manageable:

- **Point the agent at three files:** this guide, `include/rr/robot_api.h` (the contract) and `docs/ROBOTS.md` (what every sensor means).
- **One concern per function** (or per file once it grows): line, speed, steering, racecraft, strategy. Ask for changes one concern at a time.
- **Every magic number becomes a named param.** Agents and people can then tune without reading code.
- **Prove each change with a race.** Ask the agent to run the same `rr_race` command before and after, and to report the lap times.
- **Use `out->status` and `out->debug[]`.** They show in the viewer and telemetry, so you can see what the bot thinks it is doing.
- **Keep state in your struct, never in globals.** The same library may drive several cars.

## 8. Checklist

- [ ] `create` / `drive` / `destroy` exported, `abi_version = RR_ABI_VERSION`
- [ ] All state lives in the struct returned by `create()`
- [ ] Controls stay in range: steer -1..1, accel and brake 0..1
- [ ] Traction control (`rr_grip_guard`) is called last in `drive()`
- [ ] Getting unstuck (`rr_recover`) is called first in `drive()`, once you race other cars
- [ ] Every tunable number is read with `rr_param`
- [ ] It finishes a 3-lap race alone and against `racingline` with no hits
- [ ] A parameter sweep shows where it gets faster and where it starts to crash
