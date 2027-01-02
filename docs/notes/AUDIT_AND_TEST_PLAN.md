# Android fork: M0 audit and first test plan (draft)

Status: draft write-up from a read-only look at `main` of raylib_racers_2 (commit 8cf03a5) and the research pack. Nothing has been built or run. Anything about GRID Autosport is taken from the pack's public sources (labels P/R/O/H/I/U); no GRID constants are used.

## 1. What the current physics is (src/core/car.cpp, car.hpp)
- Planar 3-DOF body (vx, vy, yaw rate) with 4 wheel contacts, integrated in `stepCar(CarState, CarParams, RRControl, autoGear, Surface, WearRates, dt)`.
- Lateral force per wheel: `-mu*Fz*sin(C*atan(B*alpha))`. B scales with load (loadSens), mu drops with load (muLoadDrop). Then a friction circle clamps (Fx, Fy). Limited-slip differential, brake bias, aero (drag, downforce, yaw loss), fuel mass, tyre temperature and wear, surface grip, damage.
- Control input is `RRControl` (steer, accel, brake, gear); steering is rate limited.
- Core is a separate library (`rr_core`) from the viewer (`rr_viewer`/`rr_gfx`), so it can be reused without the F1 game. Raylib 5.5 is fetched by CMake.
- Existing tests under `tests/` (tyres, limits, surfaces ...) and a headless runner under `apps/headless`.

## 2. Gaps for the fork
| Need | Current state | Work |
|---|---|---|
| Gentle post-peak grip loss with a correction window | sin(C atan(B a)) falls off, shape fixed by B, C | Add separate peak and residual grip plus shoulder width (seed table in pack) |
| Wheelspin and lock-up with real wheel dynamics | Longitudinal force from a torque and grip budget, no wheel angular state | Add wheel angular velocity and slip ratio per wheel |
| Phone-friendly car | F1-style, 605 kg, 650 kW, 19000 rpm | New "touring" profile (CarParams); keep F1 untouched |
| Assists (ABS, TC, yaw stability, corner-speed, auto throttle) | none | New modules between input and actuators, each switchable |
| Touch, tilt, gamepad | none (robot API only) | New input mapper producing a command each sim tick |
| Android build | none | raylib Android toolchain, own CMake target |
| Telemetry for tuning | `testlog` exists | Extend with per-wheel slip, assist flags |

## 3. Proposed architecture
InputSample -> InputMapper (deadzone, curve, filter) -> DriverCommand -> Assist layer (ABS, TC, yaw, corner, auto) -> actuators -> stepCar -> telemetry/feedback.
Fixed physics step (target 120 Hz, check convergence at other dt), input sampled once per tick, independent of render rate.

## 4. Milestones (from the pack) and gates
M0 audit (this) -> M1 test lab (one touring car, straight, circle, corner, telemetry, desktop) -> M2 handling with aids off (you A/B) -> M3 inputs (touch wheel, buttons, tilt, gamepad) -> M4 assists -> M5 second car and feedback -> M6 racing. Pixel 8a runs at M1 smoke build, M3, then each gate after.

## 5. First tests (desktop, no aids)
| ID | Test | Pass condition |
|---|---|---|
| T1 | Straight-line accel and braking | Matches design targets; no wheel lock at moderate braking |
| T2 | Steady-state circle, speed sweep | Smooth rise to a limit, then gentle falloff, not a cliff |
| T3 | Step steer at low/medium/high speed | No chatter; yaw settles |
| T4 | Overshoot then lift/countersteer | Small mistake recoverable, large one spins |
| T5 | Throttle ramp mid-corner | Wheelspin trades off lateral grip |
| T6 | Left/right symmetry, dt convergence (60/120/240 Hz) | Differences within tolerance |
| T7 | Finite outputs at all speeds, airborne, standstill | No NaN, no free energy |
Feel scoring: you rate each build (turn-in, limit warning, recovery, exit, 1-5) using the pack's score template.

## 6. Open items needing the owner
- Assist combination you use and what each does for you (screenshot of the menu).
- Main control mode: tilt, wheel, or buttons.
- Which GRID version you compare to (Android port vs others).
- Whether the fork is a new repo or a branch; not created yet.

## 7. Risks
- Tuning by feel needs several play rounds with you, on a real phone.
- Phone heat: judge frame time after 15 minutes, not the first minute.
- Tilt behaviour varies by device; per-device calibration needed.
- Real GRID values are unknown; fidelity is judged by your experience, not by matching numbers.
