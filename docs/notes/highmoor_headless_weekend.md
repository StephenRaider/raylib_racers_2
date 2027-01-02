# Headless Highmoor weekend, 20 cars, Franz from the back (2026-10-10)

Build: your local checkout (`claude/project-thread-qdihav` = main + HUD commits) plus your local Franz, John F Wan and John F Wan K sources copied from `D:\Raylib Racers 2\bots`. Same runs repeated on the PR #5 branch for comparison.
Field: Franz, 4x johnfwan, 3x johnfwank, 8x racingline (John F One), 4x spongebob. Highmoor, 37 laps, seed 1. Runs are deterministic (a repeat of run A matched it exactly).

## Results

| Run | Build | Weekend | Franz grid | Franz result | DNFs |
|---|---|---|---|---|---|
| A | yours | 5 practice laps + qualifying | 1st (by 0.004 s) | DNF lap 20, pit exit pile-up | 7 |
| B | yours | 5 practice laps, Franz starts 20th | 20th | 4th | 4 |
| P5A | PR #5 | 5 practice laps + qualifying | 1st (by 0.30 s) | won | 3 |
| P5B | PR #5 | 5 practice laps, Franz starts 20th | 20th | DNF lap 30, pit exit | 3 |

## Qualifying with 15 practice laps (the viewer default)

| | Practice best | Quali | Quali pos |
|---|---|---|---|
| Franz (yours) | 1:22.420 (fastest) | 1:21.628 | 16th |
| johnfwank (pole) | 1:23.584 | 1:21.362 | 1st |
| johnfwan | 1:23.000 | 1:21.408 | 4th |
| Franz (PR #5) | 1:22.076 (fastest) | 1:21.040 | 16th |

Franz gains about 0.8 s from practice to qualifying; the others gain 1.5 to 2.2 s. His learnt soft pace is 0.57 s better than Wan's (82.33 vs 82.90, empty tank), so the loss is in his qualifying lap itself. `kers=0/2` changes nothing; `grip=1.0` makes practice 0.9 s faster but qualifying only 0.06 s faster.

## DNFs

All but two of the 17 retirements across the four runs are at s = 375 to 450 m (pit exit is at 300 to 360 m) on laps 19 to 22 and 30, right after most of the field pits together on laps 18 to 20 (identical bots wear their tyres identically).

Telemetry of run A, lap 19 (t = 1613 to 1620 s): spongebob #6 leaves the pit lane at s = 302 at 19 m/s and moves straight across from the pit side (track_pos -1.7) to the racing line (-0.4 to +0.5) while still at 20 to 30 m/s. racingline #12 arrives at 87 m/s, brakes fully from s = 306 and hits it at s ~ 360 (damage 0 -> 3374). Johnfwan_1 (also just out of the pits) and johnfwank #10 then run into the stopped pair at s ~ 410 to 420.
Half of run A's DNFs (Franz, johnfwan_11, racingline_12) never crashed: they were "stopped" behind the wreck, released, stopped again within seconds and removed by the incident rule (a second incident within the rejoin window retires the car, `src/core/neutral.cpp:128`).
