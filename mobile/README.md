# Raylib Racers GO (Android practice game)

A practice game for phones, drawn by RR2's own renderer (`apps/viewer2`, `apps/trackview`) on OpenGL ES 3. One track (the Ardennes Ring), the
11 cars of 2013, four cameras (dynamic follow, follow, T-cam, nose), a steering-wheel and a button control scheme, adjustable driver aids, and
weather, time of day and tyre choices. No race mode: just drive.

## Run on a desktop (for testing)
    cmake -S mobile -B build-mobile && cmake --build build-mobile -j
    ./build-mobile/rr_mobile
This needs OpenGL ES 3 on the desktop (Mesa has it). The mouse works as a finger.
Test flags: `--shot out.png --frames N --size WxH` saves a screenshot. `--screen N --item N` opens a menu; `--drive` starts on the track, with
`--intro` for the start sequence (`--phase-ms` skips into it) and `--pause` for the pause menu. Conditions: `--cam 0-3 --weather 0-5 --time 0-2
--tyre 1-5 --car 0-10 --control 0/1 --preset 0-4 --quality 0-2 --start-s METRES --speed M_PER_S`. `--autopilot --laps N` drives laps without
drawing, `--touch "x0,y0,x1,y1,t0,t1;..."` plays fingers.

## Android
The "Android APK" GitHub Action (`.github/workflows/android-apk.yml`) builds `raylib-racers-go-apk` (debug-signed), then starts an emulator build of
it. Locally: `gradle -p mobile/android assembleRelease` with the Android SDK, NDK 26, CMake 3.22 and Python 3.
The cars are our own fictional teams (`mobile/cars`, made by `tools/carlab`); RR2's 2013 cars do not go into the APK. The series' name is `kSeries` in `src/view.hpp`.

`tools/collect_assets.py` decides which of the repository's files go into the APK.

## Textures
`mobile/textures` has the game's pictures packed into ASTC blocks (4x4, a few 5x5) with their mip levels: a quarter or less of the memory. `index.json`
says what each was made from. The boards and spectators, the sky and what the game draws itself are not packed (why: `tools/encode_textures.py`). The package for arm64 has only these; `-PrrTextures=png` builds one with the PNGs and JPGs instead (what the emulator's
x86_64 build gets), `-PrrTextures=both` one that takes whichever the chip can read. A chip without ASTC says so on the screen at the start of an `astc` build.
Whoever changes one of the pictures gets a warning from `collect_assets.py`, and that picture goes into the package as it is, until
`xvfb-run python3 mobile/tools/encode_textures.py ASTCENC build-mobile/rr_mobile` has packed them again (Arm's
[astcenc](https://github.com/ARM-software/astc-encoder), Apache 2.0; needs numpy and Pillow). The road, land, wall and car pictures are drawn with the nearest
of their mip levels, one finer than asked for; on MEDIUM and HIGH the road keeps its full picture, for the grain (`gMips` in `gfx.hpp`); `--set mips=0` is how it was up to 0.6.

## What the hills hide
`mobile/assets/hidden/spa.hid` says, for every 20 m of track, how high things may stand in each square of the country and still be out of sight behind the
land (`apps/trackview/hidden.hpp`); the game leaves them out. Changed the land (track file, venue file's land, `buildTerrain`) or the cameras' reach? Re-bake, about
5 minutes: `./build-mobile/rr_mobile --bake-hidden $PWD/mobile/assets/hidden/spa.hid`, then `--check-hidden 48 [--no-trees]` with `RR_DATA` set to a collected folder: it
compares pictures with and without, and must find no pixel that differs. With an old or missing file all is drawn (`RRGO: hidden:` in the log says which).

## Layout
- `src/view.cpp` RR2's renderer set up for a phone: quality levels, automatic resolution, weather and time mixes, the menu's studio
- `src/drive.cpp` a session: start sequence, controls, racing line, HUD
- `src/sim.cpp` the car on the road, without picture or sound: RR2's physics, the aids, the arcade layer (`shape`), KERS and DRS, faults, laps
- `src/feel.cpp` all figures that make one car unlike another (handling, slides, tyres): another year is another entry
- `src/tyres.cpp` the four tyres' heat and wear; `src/tyre_sound.cpp` their sound and the phone's vibration
- `src/assist.cpp` driver aids; `src/menu.cpp` the menus; `src/ui.cpp` drawing helpers; `src/settings.cpp` saved settings
- `docs/GRID_MOBILE_UI_REFERENCE.md` what was seen of GRID Autosport mobile in public videos, used as the layout reference
- `RR_ES3` in the shared renderer marks what differs on phones; the desktop game does not define it.

## Handling in figures
`cmake --build build-mobile --target handling_test && ./build-mobile/handling_test` (20 s, run from the repository) measures turn-in, cornering, slides and how
they are caught, braking, tyre heat and wear, stints, laps by the test driver and more, and says what is out of bounds. `handling_test . PRESET TYRE PACE LAPS
[WEATHER TIME EFFECT]` prints one stint lap by lap (pace 1.2 is a quick, clean driver). It cannot say how the car feels.

## Measuring on a phone
With a phone on USB, `adb shell setprop debug.rrgo "--bench --drive --autopilot --quality 1 --set msaa=1"` and a fresh start of the game drive laps
without the 60 FPS cap and write `RRGO bench:` lines to the log every 5 s. `--set` changes one value of the graphics level: scale, msaa, detail,
near, blur, ao, haze, reach, far, mips. `adb shell setprop debug.rrgo ""` goes back to normal.

OPTIONS, BENCHMARK in the game takes the test driver through ten kinds of weather and light, 12 s each, with the picture at its full size, and lists frame
rate, battery temperature and Android's thermal status (also in the log as `RRGO benchmark:` and in the app's `benchmark.txt`). `--benchmark 12` starts it at once, `--cars 20` puts 19 more cars in front (pictures of cars, no physics) and drives four scenes only, `--shots` keeps a picture of every scene (`shot_1.png` to `shot_10.png` in the app's own folder).

The benchmark, `--bench` and `--compare` run uncapped, without waiting for the screen.

`--endurance 20` is the long run: the test driver laps in the clear, in rain and at night by turns for 20 minutes, with the governor and the frame rate
as in play. Every 30 s one `RRGO endurance:` line (also in the app's `endurance.txt`): frame rate, p95 and p99 frame time, frames over 33.3 ms, picture
size, thermal headroom (1 = hard throttling) and status, battery temperature; a summary at the end. `--pace 0/1/2/3` (up to 60, always even, 30, raylib's old limiter),
`--hint 0/1` (Android's performance hints) and `--picture 0-3` (RESOLUTION) go with it and with normal play.
`--level 0-14` with `--bench` or `--shot` holds one of the governor's levels.

## The lab: what costs what
`--lab full` (or `places`, or `warm` for 20 minutes without rests; lists in `assets/lab`) drives the car to a spot, stops everything there and draws the same picture again and again, with one thing
changed at a time. Round 0 makes the shaders and a picture of every test; then every test gets a turn in each of the rounds, in another order each time, with "as it is" after every sixth;
the last round times each render pass with the graphics chip's own clock (EXT_disjoint_timer_query), where it has one. It rests when the phone gets hot. On a phone: `adb shell setprop debug.rrgo "--lab full --quality 1"`;
results in `/sdcard/Android/data/com.raylibracers.go/files/lab` (`NAME.csv`, one row a turn, and `shots/`); a list of one's own goes into the same folder as `NAME.txt`. `python3 mobile/tools/lab_report.py NAME.csv` sums up.
The words are in `labSet()` (`src/lab.cpp`); those after `shader=` are edits of the scene shader (`kLabEdits` in `gfx.cpp`), compiled as programs of their own, so that what is left out costs nothing at all.
Nothing moves, so it does not say what moving costs: physics, gathering trees, the spray's own sums. `--compare`, `--bench` and `--endurance` do.
`--profiler`, or a build with `-PrrProfile`, has a LAB button on the track: figures of the last second, and the switches by hand (`lab/by_hand.csv` keeps a line a second).

## Frame rate and picture size
`src/governor.hpp` decides (only sums; `cmake --build build-mobile --target governor_test` tries it on made-up phones), `src/pacer.cpp` gives each frame its
time on the screen. By default the game draws up to 60 and lets the rate be uneven between 60 and what the phone can do: the picture only gets smaller below
52 FPS in the clear or 40 in the wet and the dark. OPTIONS, FRAME RATE - EVEN holds 60, 40 (120 Hz screens) or 30 instead.

`--compare 3` is the fair way to find what a setting costs: one start, the same piece of road again and again, and every three
seconds another setting (list in `benchmark.cpp`), four rounds, so that heat weighs on all alike. The log then has one
`RRGO compare:` line for each, in ms a frame. With `--prof` the log also gets, every 8 s, the processor time, draws and
triangles of each part of a frame. Use it rather than one start for each setting.
