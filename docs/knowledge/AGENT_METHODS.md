---
name: How the phone game is worked on, step by step
---
# Work methods: from a wish to a measured build

For any agent. What to run on the owner's laptop and phone is in [PHONE_LAB.md](PHONE_LAB.md); rules are in [DECISIONS.md](DECISIONS.md).

## The loop for one change
1. Pull the branch, read `HANDOFF.md`. Find the code; say in a sentence what is wrong and why, from evidence (a log line, a count, a picture), not from a guess.
2. Change one thing. Give it a switch back where it touches looks or speed: a field in `Renderer::Budget` or `kTiers` (`mobile/src/view.cpp`, `tuneTier()` makes it a `--set`), or a word in `labSet()` (`mobile/src/lab.cpp`).
3. Build the phone program for the desktop, take before and after pictures of the same spot, and look at them yourself at full size. A change meant to be invisible: compare the pixels.
4. Shared code touched (`src/core`, `apps/trackview`, `apps/viewer2`)? Build desktop RR2 and run `ctest` (39 tests, under a minute). What only phones should do goes into `#if defined(RR_ES3)`.
5. Raise `versionCode` and `versionName` in `mobile/android/app/build.gradle` for every APK. Commit, push, build the APK under the next number (`07_...`), keep the old ones.
6. Measure on the phone, old and new in the same run. Write figures, device, commit, temperature into `mobile/docs/OPTIMISATION_PROGRESS.md`, raw files into `mobile/docs/lab/`.
7. Bring `HANDOFF.md` and the matching `docs/knowledge` file up to date in the same push.

## Pictures without a screen (Linux; on Windows leave out `xvfb-run`)
```sh
python3 mobile/tools/collect_assets.py /path/to/collected   # a folder like the APK's contents (add png if the machine can't read ASTC)
RR_DATA=/path/to/collected xvfb-run -a ./build-mobile/rr_mobile --size 1560x702 --drive --autopilot \
  --quality 1 --weather 0 --time 0 --start-s 600 --speed 60 --frames 6 --cam 0 --shot $PWD/new.png
```
- `--weather` 0 clear, 1 cloudy, 2 overcast, 3 damp, 4 rain, 5 heavy rain. `--time` 0 day, 1 dusk, 2 night. `--cam` 0 dynamic follow, 1 follow, 2 T-cam, 3 nose. `--quality` 0 LOW, 1 MEDIUM, 2 HIGH.
- Good spots: `--start-s 600` (straight with trees and boards), 3000 (forest), 0 (start).
- The program changes into `RR_DATA`, so give full paths. At 2400x1080 it is exactly the phone's picture; car and tree detail depend on the picture's height, so count and judge at that size.
- Without a graphics card a picture takes half a minute to several minutes, 20 cars longest. Use few frames and a small size first. Spray, smoke and dust need about 40 frames.
- Pictures with many cars: write a lab list with one place, e.g. `place heavy weather=5 time=0 s=600 cars=20 frames=45 :`, put it in `assets/lab/NAME.txt` of the data folder, run `--lab NAME`; pictures land in `lab/shots` of the folder you started from.
- FPS from such a machine mean nothing. Counts (triangles, calls) are right: the code is the same.

## Finding faults
- `Shader trouble` in the log, `SHADER TROUBLE` in a lab CSV: a program did not compile and another took its place. Figures with it are worthless.
- A setting seems to do nothing? Log its value where it is used, not where it is set. (Edge smoothing was "on" for five builds and never ran: `setPost()` overwrote it each frame.)
- Two pictures that should differ and don't are a finding. So are two timings.
- Real OpenGL calls, triangles, uploads: the counters in `mobile/docs/audit/tools` (a patch and an `LD_PRELOAD` library; not part of the game).

## Measuring honestly
- Alternate old and new (A B B A) or use the lab, which takes turns by itself; never compare one evening's run with another's. A hot phone is up to 45 % slower.
- Use medians; the first scene of a benchmark holds a 2 to 3 s stall. Differences under about 1 ms, or under the spread between two equal runs, are "not sure".
- Standing tests (lab) tell what a part costs; moving tests (`--benchmark`, `--endurance`) tell what the player gets. Only the second finds grain, flicker, stalls.
- Savings don't add up. Nothing measured on the Pixel (Mali) holds for Snapdragon phones (Adreno).
- Say measured, counted or estimated with every figure. If a test failed, say so.

## Working with the owner
- Lead with the result in plain words; figures in a small table; pictures before/after for anything visible. They look at the phone themselves and notice details: take such remarks as bug reports and reproduce them.
- Ask once when a choice is theirs (`DECISIONS.md`, "Awaiting the owner"); otherwise do what can be undone and say what you did.
- Show pictures or mock-ups before menus and interface work.
- After a test always leave a normal, playable build on the phone and say that it is free.
