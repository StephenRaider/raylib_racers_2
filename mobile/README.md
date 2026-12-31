# Raylib Racers GO (Android practice game)

A phone-first practice game built on the Raylib Racers 2 car and track code. One track (the Ardennes Ring), the 11 2013 cars, four cameras
(dynamic follow, follow, T-cam, nose), a steering-wheel and a button control scheme, switchable driver aids, and weather, time of day and tyre choices.
No race mode yet: just drive.

## Run on a desktop (for testing)
    cmake -S mobile -B build-mobile && cmake --build build-mobile -j
    ./build-mobile/rr_mobile
Mouse works as a finger. Keys: A/D or arrows steer, W/S gas and brake, C camera, R reset to track, P pause.
Test flags: `--screen drive --autopilot --headless --fixed --laps 2 --nosave` runs a lap test without drawing; `--shot out.png --frames N`
saves a screenshot (`--cam`, `--weather`, `--time`, `--car`, `--preset`, `--tab`, `--size WxH`).

## Android
The APK is built by the "Android APK" GitHub Action (`.github/workflows/android-apk.yml`): download `raylib-racers-go-apk` from the run, unzip,
and install `app-release.apk` (debug-signed). Locally: `gradle -p mobile/android assembleRelease` with the Android SDK, NDK 26 and CMake 3.22.

## Layout
- `src/world.cpp` track, kerbs, walls, trees and sky as meshes; `src/gfx.cpp` the one lit shader (sun, fog, wet shine, headlights)
- `src/drive.cpp` session: physics step, controls (wheel / buttons / pedals), cameras, HUD; `src/assist.cpp` ABS, traction, stability, steering help, corner braking, racing line
- `src/menu.cpp` tabs: Drive, Car, Conditions, Controls, Assists
- Handling is the Raylib Racers 2 car model (`src/core/car.cpp`) with a 2013 F1 spec; engine power can be lowered to 60% or 80%.
