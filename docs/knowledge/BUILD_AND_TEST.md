---
name: Build and test
---
# Build and test

## Desktop RR2 and shared code
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
ctest --test-dir build          # 39 tests; all pass on 2ad8d6b
```
Linux needs X11/GL dev headers (see root README "Build"). `-DRR_BUILD_VIEWER=OFF` for headless. Cloud boxes cannot reach `dl.google.com` (Android NDK).
After editing shared code (`apps/trackview`, `apps/viewer2`, `src/core`) build desktop RR2 AND run ctest AND build the phone program for the desktop (below).

## Phone game on a desktop (needs GLES3, Mesa is fine)
```sh
cmake -S mobile -B build-mobile && cmake --build build-mobile -j && ./build-mobile/rr_mobile
cmake --build build-mobile --target handling_test && ./build-mobile/handling_test   # 20 s, handling figures
cmake --build build-mobile --target governor_test
```
Flags: `--shot out.png --frames N --size WxH`, `--drive`, `--cam`, `--weather`, `--time`, `--quality 0-2`, `--set key=value` (scale, msaa, detail, near, blur, ao, haze, reach, far, mips, edges, lite, trees,
carlod, dust...), `--benchmark 12`, `--benchmark 9 --cars 20` (a moving grid in four weathers: copies of the driven car, no physics). Full list: `mobile/README.md`. Headless pictures: use `xvfb-run`.

## Android APK
`gradle -p mobile/android assembleRelease` needs Android SDK, NDK 26, CMake 3.22, Python 3. CI: the "Android APK" workflow. The owner's laptop builds in `D:\rrgo` (tools `D:\rrgo_tools`),
installs over USB (adb) on the Pixel 8a; copies for testers in `D:\rrgo_share`; numbered optimisation APKs in `D:\rrgo_share\optimisation` (not in Git). Textures: ASTC (see `mobile/README.md`).
A change to a packed picture needs `mobile/tools/encode_textures.py` re-run. A change to land/track/cameras needs `--bake-hidden` (5 minutes) then `--check-hidden`.

## Measuring on a phone (rules in `DECISIONS.md`)
`adb shell setprop debug.rrgo "--bench --drive --autopilot --quality 1"` then restart the game; `adb shell "setprop debug.rrgo ''"` to undo. Exact commands for the laptop: `PHONE_LAB.md`. The in-game OPTIONS > BENCHMARK, the lab (`--lab full|places|warm|grid2|floor`; lists in `mobile/assets/lab`),
`--endurance 20`, `--compare`; `python3 mobile/tools/lab_report.py NAME.csv`. Look for "SHADER TROUBLE" in the CSV: a failed shader falls back and makes figures meaningless.
Phone below 37 C, same picture size, RESOLUTION on BALANCED, paired/interleaved runs. Results go to `/sdcard/Android/data/com.raylibracers.go/files/`.
Keep the phone awake on USB: `svc power stayon true`; undo `svc power stayon false`, `settings put system screen_off_timeout 600000`.

## Desktop screenshots/videos
Render on the owner's laptop (RTX 3060, ~3 min per video minute vs ~40 in the cloud) only when they ask; stills in the cloud; never pop windows up on their screen.
