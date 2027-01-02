# Tyre mechanics sanity check (src/core/car.cpp)

## Verdict
The architecture is sound and the headline pattern (fronts hotter, rears wearing about twice as fast) is **explained by the model's own inputs, not by a sign, unit or stability bug**. One real asymmetry bug was found and fixed. Two things need calibration against data; they were left alone on purpose.

## Baseline (racingline bot, 6 laps, medium tyres, 500 Hz)
| Track | mean temp FL / FR / RL / RR (C) | wear front / rear |
|---|---|---|
| Hungaroring | 101 / 97 / 94 / 92 | 0.152 / 0.281 |
| Zandvoort | 105 / 96 / 97 / 92 | 0.181 / 0.291 |
| Sepang | 103 / 98 / 97 / 93 | 0.170 / 0.345 |
| Monza | 96 / 84 / 96 / 90 | 0.165 / 0.366 |
| Oval | 88 / 129 / 92 / 108 | 0.199 / 0.172 |

Fronts are hotter on braking circuits, but still inside the medium window (95-115 C), so the temperature wear multiplier is 1.0 almost everywhere: hot fronts are not wearing faster, and they should not.

## Energy accounting per tyre, Hungaroring, 6 laps (kJ)
| Tyre | sliding heat | rolling heat | brake path (disc > rim > tyre) |
|---|---|---|---|
| FL | 1168 | 592 | 1920 |
| FR | 899 | 557 | 1980 |
| RL | 1468 | 750 | 1085 |
| RR | 1315 | 722 | 1122 |

Wear work (kJ): front lateral 2102 + longitudinal 1102; rear lateral 1725 + longitudinal 5165 (of which 4750 is the constant 3% slip term on driving force, 415 the over-the-limit term).

## Findings
### Confirmed bug (fixed)
- **Lock-up / over-the-limit wear and heat applied to the rear axle only.** The extra longitudinal slip term used `wheelSpin`, which is the rear's overload. A locked front axle was charged 3% slip, a locked rear 33%. Full braking from 83 to 28 m/s wore the rear 4.5x more than the front (0.0032 vs 0.0007) although both axles were locked and the front does more of the braking. Now each axle uses its own `gripUse - 1`. Rear behaviour is bit-for-bit unchanged; front wear in the same test is 0.0051. Race results with the racingline bot change by under 1% (the front is almost never past its limit in normal driving).

### Likely modelling weaknesses (not changed, need calibration)
1. **Rear wear is about 70% a single constant.** Driving wear is 3% slip x tractive force x speed, whatever the load. Real slip power is closer to quadratic in force: about 1% slip at 40% of the grip limit, 3% at 80%, 10% at the limit. This is why a car cruising on a straight wears its rear 20x faster than its front. A defensible fix is to take the slip from the model's own lateral curve; it would cut rear wear and shift every strategy calibrated on it, so it is a calibration decision for you.
2. **Brake heat is what puts the tyres in their window.** With `brakeToRim = 0` the tyres sit at 57-82 C, below the 95-115 C window, and the rears become the hotter axle. About 11% of disc energy reaches the front tyre (52% of a front tyre's heat at Hungaroring). Direction is realistic (fronts do get brake heat), the magnitude is a tuning knob (`brakeToRim`, `rimToTyre`). Halving `brakeToRim` drops all tyres about 14 C and keeps the front-rear order.
3. Heat and wear take different shares of the same slip work: wear takes all of it, heat 0.85 x 0.3 of the longitudinal part. Acceptable as independent coefficients, but the comment "the same work that wears the tyre" is misleading and the low share is what leaves the rears cooler.
4. Front lock-up energy is still underestimated (the proxy is capped at 33% slip, a locked wheel slides at 100%).

### Acceptable simplifications
- Separate temperature and wear states, each reducing grip, with temperature feeding wear through `tempWear`: sound, and no double counting. Forces use per-wheel temperature x axle wear x compound once; `axleGrip()` is display-only.
- Lumped tyre temperature, no wheel-speed state (slip is inferred from force), shared slip angle per axle.
- Tyre heat capacity 4.5 kJ/K and cooling 30-90 W/K: time constant about 50 s at speed, plausible.

### Checked and fine
- Units and signs: all work terms use absolute values; shares sum to 1 per axle; no negative wear.
- Grip feedback: lower grip lowers the force, which raises slip for the same demand and so raises heat and wear. No double counting.
- Disc energy: about 57 MJ of disc heat over 6 laps, the same order as the kinetic energy a lap of this layout sheds (rough check, not exact).
- Integration step: steady-turn temperatures agree within 0.1 C and wear within 1% from 1 ms to 10 ms steps. Explicit Euler stays stable (fastest rate 0.07 /s).
- Cooling: hot tyres decay exponentially to the air; coasting at 50 m/s from 110 C gives about 62 C after 60 s.
- Front vs rear parameters (frontGrip 0.96, rearGrip 1.04, frontStiffness 0.85, 60% brake bias) are deliberate and documented; the front works at larger slip angles, giving it slightly more lateral work (2102 vs 1725 kJ), while the rear gets all the driving work.

## Change made
`src/core/car.cpp`: per-axle over-the-limit term in the wear / heat block. `tests/tyres/main.cpp` (new, ctest `tyres`): locked braking wears both axles with front >= rear, outside tyres run hotter in a turn, step-size independence, cooling monotonic toward the air, rim heat does not exceed the disc. The new test fails on the old code and passes now; all 33 ctest tests pass.
