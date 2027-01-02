# How John F One drives

A walkthrough of the `racingline` robot as it stands on `main` (commit `76d54a5`). Line numbers refer to `bots/racingline/racingline.cpp` unless another file is named.

## The short version

John F One is a **plan-then-track** bot. When the session starts it works out, once, the ideal path round the track and the fastest speed it can carry at every metre of it. Every tick after that it just asks "where should I be, and how fast should I be going here?", steers towards the path and drives the throttle and brake to hit the target speed. Everything else (overtaking, defending, pit strategy, tyre and brake care, learning the grip) works by **nudging the path sideways or lowering the speed target**. Nothing overrides the core loop; it only bends it.

## Where the code lives

| File | Lines | What it holds |
|---|---|---|
| `bots/racingline/racingline.cpp` | 1421 | The whole driver: planning, the per-tick `drive()`, racecraft, learning, weekend notes, pit logic |
| `bots/racingline/strategist.hpp` | 176 | The race strategy optimiser (how many stops, when, which tyres, how much fuel) |
| `bots/common/rr_awareness.h` | 217 | Shared helpers: room beside other cars, following, hazards, blue flags, traction/oversteer guard, stopping factor |
| `bots/common/rr_recovery.h` | 97 | Getting unstuck: U-turns and reversing out of barriers |
| `bots/common/rr_safety.h` | 27 | Yellow flag / VSC speed cap, being held by marshals |
| `bots/common/rr_params.h` | 25 | Parses `key=value,key=value` parameter strings |

Spongebob, Dave and Granny Doris are not separate code. Each is a four-line file that sets a name and default parameters and then `#include`s `racingline.cpp` (for example `bots/dave/dave.cpp` sets `RL_DEFAULTS "grip=0.75"`). Parameters given at race time still win over those defaults (`param()`, line 82).

One oddity: `bots/common/rr_weekend.h` (weekend notes and brake care helpers) is not used by any bot. racingline has its own inline copies of the same logic, so that header is dead code today.

## The lifecycle

The host calls four functions (the API table is at line 1417):

1. **`create()`** (line 482), once per session: reads the params, copies the track, loads the weekend notes, plans the line, plans the speed profile, plans the strategy (which also picks starting tyres and fuel).
2. **`drive()`** (line 1129), every tick (50 Hz): sensors in, controls out.
3. **`sessionEnd()`** (line 464): saves what it learnt into the weekend memory for the next session.
4. **`destroy()`** and **`debugPath()`**: cleanup, and the racing line drawn in the viewer.

## Part 1: Planning the racing line (`planLine`, line 206)

The line is described as a **sideways offset from the centreline** at each track sample (`offset[]`, + is left). It minimises the total squared curvature of the path, which is the classic "minimum curvature" racing line: as straight as possible, using the full width.

- It is solved by gradient descent on the offsets, 3000 iterations, clamped so the line stays `margin` metres inside the tarmac edge.
- It runs **coarse to fine** (points every 24 m, then 12, 6, 3) so long sweeping corners converge quickly, then interpolates back to full resolution.
- Afterwards it computes the curvature of the finished line at every point (`kappa`, from a circle through three points 4 samples apart). That curvature drives the speed profile.

## Part 2: The speed profile (`planSpeed`, line 298, and `cornerSpeed`, line 273)

Two passes turn curvature into a target speed for every point:

1. **Corner limit.** For each point, the fastest speed where the tyres can still supply the cornering force. Downforce is included, so faster corners get more grip: `v² = μg / (k − μD/m)`. On banked or hilly tracks it solves the same balance with bank angle, crests and compressions by bisection.
2. **Braking pass.** Walking backwards round the lap, each point's speed is capped so the car can brake down to the next point's speed. The braking force is whatever friction is left after cornering (a friction circle), capped by the brakes, helped by drag, and helped or hurt by the slope.

What goes into the grip number `μ`: the car's tyre friction × `grip` param × the tyres' current grip × damage loss × the **learnt grip multiplier for that 20 m stretch** (`adj[]`, see Part 8). Braking uses the `brake` param share of capacity.

It is re-planned when fuel load changes by more than 3 kg, tyre grip drifts, the learnt grip changes (once a lap, line 1195), damage jumps, or the brake temperature changes the disc grip. On the very first lap with no notes from practice it gives up 5% on fast corners (`caution`) to be safe.

## Part 3: One tick of `drive()` (line 1129)

In order:

1. **Housekeeping**: on the first tick it remembers its grid slot. After a pit stop it resets the fuel and wear references.
2. **Early exits**: held by marshals (brake, done), or sitting in the box during service (brake, done).
3. **Learn the limit** for the current 20 m bin (Part 8).
4. **Recovery**: if spun or stuck, `rr_recover()` takes the controls completely (U-turn or reverse out). A planned pit stop is abandoned.
5. **Re-plan the speed profile** if damage, fuel or grip changed enough.
6. **Strategy check** (Part 6), once a lap just before the pit entry. In practice, the practice programme instead.
7. **Racecraft** (Part 5): returns how far to shift sideways from the line and may lower a speed cap.
8. **Smooth the sideways shift**: rate-limited to 2 m/s sideways so it never darts.
9. **Steering** (Part 4).
10. **Tyre and brake temperature** factors (Part 7).
11. **Target speed** = profile speed a little ahead × tyre factor, capped by racecraft, flags and hazards.
12. **Pit lane speed** rules if pitting.
13. **Throttle and brake** (Part 4).
14. **Grip guard**: traction control, oversteer catch, understeer lift.
15. **KERS and DRS**.
16. **Status text and debug values** for the viewer.

## Part 4: Steering, throttle and brake

**Steering** (line 1255) is **pure pursuit** plus two corrections:
- Pick a target point on the path `look × (6 + 0.22 × speed)` metres ahead and steer the arc that would reach it (Ackermann geometry with the wheelbase).
- Add a **cross-track** term that pulls towards the path at the car's current position, because pure pursuit alone drifts wide when the car understeers.
- Subtract a **yaw-rate damping** term (`yawgain`) comparing how fast the car is rotating against what the line's curvature asks for, which kills the weave at high speed.

The path being followed is the racing line plus the racecraft shift, clamped to stay clear of cars alongside. Off the grid (and when leaving the pits) it blends from where the car is to the racing line over 400 m, so it doesn't dive across the field.

**Throttle and brake** (line 1321) is a simple proportional controller against the target speed, looking about 0.15 s ahead to cover lag:
- Faster than target: brake `0.25 × error`.
- Slower: throttle `0.5 + 0.5 × error`.
- Lift and coast: if saving fuel or the brakes are hot, it lifts off up to 250 m before a braking zone.

Then **`rr_grip_guard`** (`rr_awareness.h:143`) cleans up the output:
- **Traction control**: if the rear tyres ask for more than 102% of their grip, throttle is cut quickly and given back slowly.
- **Oversteer**: if the rear slides more than the front, it countersteers into the slide, cuts throttle to 25% and eases off the brake.
- **Understeer**: if the front is past its grip, it unwinds some lock and lifts so the front bites again.

## Part 5: Racecraft (`racecraft`, line 949)

This returns a sideways shift from the line and can lower the speed cap.

- **Following** (line 955): for any car in its path ahead, it keeps a gap of `(1.5 + 0.07 × speed) / attack` metres and brakes in time for the car's speed. Cars doing under 5 m/s are treated as obstacles to go round, not queues to join.
- **Overtaking** (line 976): when catching the car ahead (looking `(8 + 0.15 × speed) × attack` m ahead), it tries both sides, needs 2.8 m of room, and picks the side that is fastest through the next 160 m of corners (`offLineSpeed`, usually the inside). It aims 3.4 m to the side of that car. Once alongside it commits to the side, with a 3% hysteresis to stop flip-flopping. If another car squeezes it out, it backs off and tucks in.
- **Defending** (line 1011): if a car within 25 m behind is closing, it moves to the inside of the next corner within 150 m. **One move**, held up to 6 s, and never across a car already on that side. Then a 3 s cooldown.
- **Blue flags** (line 1040): picks the side away from the lapping car, holds it, and lifts a little on straights only (corners stay at racing speed so backmarker trains don't hold up the leaders).
- **Never squeeze** (line 1057): `rr_side_limits` narrows how far left or right it may go, based on cars alongside or about to be, and the final target is clamped into that range.
- Whenever it is off the line, it slows for the tighter path with a 4% margin.

Separately, in `drive()`, `rr_hazard_speed` (`rr_awareness.h:74`) brakes for crashed, stopped or sideways cars ahead from braking distance away.

## Part 6: Pit strategy (`strategist.hpp` and `strategy`, line 684)

**The model** (`strategist.hpp:39`) predicts lap time as:

> reference lap × (1 + compound pace) + cost of tyre wear + 0.023 s per kg of fuel

Wear grows faster as tyres wear (`wearGrowth`) and past `wearLimit` the cost falls off a cliff. A stop costs pit lane time + service time (refuelling dominates) + a 4 s "stop risk" for cold tyres and traffic.

**The optimiser** (`strat::plan`, `strategist.hpp:103`) is brute force: every number of stops (0 to 3) × every lap for the first stop × every compound sequence (3^stops). Each candidate is simulated lap by lap, illegal ones (out of fuel, tyres past the limit, fuel tank overflow) are dropped, and the two-compound-rule penalty is added if needed. The cheapest wins. It also returns a **window**: the range of first-stop laps within one second of the best.

**At the start** (`initStrategy`, line 575) it builds the model from priors (lap time from its own speed profile, ~0.72 l/km fuel, wear scaled by `heat`), estimates pit loss from the pit lane geometry, then replaces those with practice measurements when notes exist. It runs the planner for each starting compound, picks the best, and fuels for the first stint plus a lap. In qualifying it picks whichever compound practice found fastest.

**Every lap** (line 684), 30 to 400 m before the pit entry:
1. Update measured fuel per lap and wear per lap.
2. Check **forced stops**: won't make the flag on fuel, tyres will be past the limit, or damage costs more over the remaining laps than a stop does.
3. Re-run the planner.
4. **Racecraft inside the window** (only when the window is open and the stop is within ~3 laps):
   - **Cover**: the car right behind just pitted → stop now.
   - **Overcut**: the car just ahead just pitted, and tyres are fine → stay out.
   - **Undercut**: within 1.5 s of the car ahead → stop now on fresh tyres.
   - **Traffic**: would rejoin within 1.5 s behind someone → wait a lap.
5. **Fuel save instead of a splash**: if it is only up to 13% short of fuel to the flag and nothing else needs a stop, it lifts and coasts instead.
6. If stopping: decide fuel, tyres and whether a repair is worth it, then switch to `PIT_IN` mode.

**Pit driving**: `pitOffset` (line 866) builds the path into the lane, to the box, and back out (crossing the exit line only at the very end to avoid the penalty). The speed is held at 93% of the limit and it brakes to stop on the box. Overshooting the box abandons the stop.

**Learning pit loss** (`learnTiming`, line 819): it times the pit entry-to-exit span with and without stopping and corrects its pit loss estimate.

**Practice** (lines 534 to 572) runs a fixed programme instead: a stint on each compound (medium, soft, hard, then medium again if there are 15+ laps), 4 laps each after the first, so it can measure every compound.

## Part 7: Tyres and brakes during a lap

- **Tyre temperature** (line 1275): compares the worse axle's grip against nominal. Past `heat` °C above the window on the hottest single tyre, it backs off up to 10% to cool them. A cold tyre costs 0.25% grip per °C below the window. This factor is smoothed over 1.5 s and the target speed is multiplied by its square root.
- **Brakes** (line 1299): cold discs (below the window) bite up to 25% less, overheated ones fade up to 40%. When the smoothed disc grip moves 3% from what the plan assumed, it re-plans the braking points (at most every 2 s). When discs get within 30 °C of fading it lifts and coasts to cool them.
- **Starting tyres and fuel** come from the strategy (Part 6). The compound pace and wear model also depend on `heat`: a hot-running driver gets almost no pace from softs but wears them 2.75× faster.

## Part 8: Learning the limit (`learnLimit`, line 1089)

The track is cut into 20 m bins, each with a grip multiplier (`adj`, starting at 1.0). As the car leaves each bin, if the run was **clean** (no traffic within 40 m, no racecraft moves, not pitting, above 15 m/s):
- **Over the limit** (grip use above 112%, or it spun or went off): cut that bin and the two before it (so it also brakes earlier), by 2.5% or 5% if it lost the car. Floor at 0.8.
- **Comfortably inside** (grip use between 40% and 90%): raise it by 1%, up to `push` (1.2 by default).
- In practice the step is doubled and it may go 5% further.

The new numbers take effect at the next lap's re-plan.

## Part 9: The weekend memory (lines 344 to 480)

At the end of each session it writes a block (`Notes`, line 344) to memory the host carries to the next session: the per-bin grip multipliers, reference lap time, fuel per lap, wear per lap, pit loss, and per-compound measured runs. `fitPace` (line 389) does a small least-squares fit over practice laps to separate each compound's true pace from the track getting faster as the bot learns it. Qualifying and the race load these notes at `create()` and use them instead of the priors (each measured pace only moves the prior halfway, because a race stint runs the tyres differently).

## Part 10: KERS and DRS (line 1375)

Both are deliberately simple:
- **KERS**: deploy whenever there is energy left, throttle is above 90%, the rear isn't spinning, and it's not in the pit lane. No saving it for a straight or a pass.
- **DRS**: open whenever it is available, throttle above 90%, not braking, not coasting, and the rear has grip.

## What you can tune

### Parameters (pass as `key=value` or set in a style file)

| Param | Default | What it does |
|---|---|---|
| `grip` | 0.8 | Share of the tyre friction the speed profile uses. The main "how fast" knob |
| `brake` | 0.7 | Share of braking capacity assumed. Higher brakes later |
| `margin` | 1.3 m | Distance kept from the tarmac edge |
| `look` | 1.0 | Steering lookahead scale. Lower is sharper but twitchier |
| `yawgain` | 0.06 | Yaw-rate damping in steering |
| `push` | 1.2 | How far above `grip` the learnt limit may climb |
| `learn` | 1 | 0 turns off limit learning |
| `caution` | 0.05 | Speed given up on fast corners on a first lap with no notes |
| `attack` | 1.0 | Racecraft aggression (0.5 to 2): closer following, earlier passes |
| `pass` / `defend` | 1 / 1 | 0 turns off overtaking or defending |
| `heat` | 5 °C | How far past the tyre window it keeps pushing before cooling them |
| `wear` | 0.7 | Tyre wear limit for strategy |
| `pit` | 1 | 0 never stops |
| `tires` | auto | Starting compound: 1 soft, 2 medium, 3 hard |
| `fuel` | auto | Starting litres |
| `save` | 0 | Forces lift-and-coast fuel saving (0 to 1) |

The four drivers today:

| Driver | Params |
|---|---|
| John F One | defaults |
| Spongebob | `grip=0.85, brake=0.75, push=1.3, attack=1.4, heat=15` |
| Dave | `grip=0.75` |
| Granny Doris | `grip=0.7, brake=0.6, heat=0` |

### Hard-coded constants worth knowing about

These are not params today but are the obvious next knobs:
- Pure pursuit lookahead `6 + 0.22 × v` and cross-track gain `1.5` (line 1257 onward).
- Throttle/brake gains `0.5` and `0.25` (line 1362).
- Follow gap `1.5 + 0.07 × v` (line 967), overtake offset 3.4 m and room 2.8 m (line 976 onward).
- Defend: 25 m range, 150 m corner lookahead, 6 s hold, 3 s cooldown (line 1011 onward).
- Learning thresholds 112% / 40% to 90%, steps 2.5% / 5% / 1% (line 1089 onward).
- Strategy: `stopRisk` 4 s, `maxStops` 3, undercut 1.5 s, cover 3 s, overcut 2.5 s (`strategist.hpp:55` and line 747 onward).
- Grip guard thresholds: rear 1.02 for traction, 1.1 for oversteer, front 1.15 for understeer (`rr_awareness.h:143`).
- KERS/DRS "throttle above 0.9" (line 1375).

## Debugging

Set the environment variable `RL_DEBUG=1` and each car prints its strategy decisions, stops, abandoned stops and practice pace fits to stderr. In the viewer, `out->debug[0..7]` carry target speed, line offset, racecraft shift, mode, defend side, the room either side and the speed cap; the status text shows `line`, `passing`, `defending` or the pit plan.

## Things that stood out while reading

These are observations, not requests for changes:
- KERS and DRS have no tactics: KERS spends energy wherever the throttle is flat, rather than saving it for an attack or defence.
- Defending only ever covers the inside; there is no "move back to the line for corner exit" or switch-back logic.
- `strat::plan` uses a `static` 128×4×81 cost table, which is fine while the host calls robots on one thread but would race if robots were ever run in parallel in one process.
- `bots/common/rr_weekend.h` duplicates logic racingline already has inline and isn't used anywhere.
