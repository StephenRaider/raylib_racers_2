# Franz qualifying 16th: exact setup

Build: Linux, g++ 13.3, CMake Release, -DRR_BUILD_VIEWER=OFF, repo at origin/claude/project-thread-qdihav (79e9ae1) = the user's local checkout.
Local bots copied from D:\Raylib Racers 2\bots as staged at 2026-10-10 ~20:05 UTC (CRLF stripped):
franzhermann.cpp md5 68d70a985029a1cd7ba18d24a9cf0980 (device mtime 2026-10-10 06:57 UTC), copy here as franzhermann_used.cpp (+ strategist.hpp).
PR #5 comparison: origin/claude/project-thread-ik4sje (9124228) with the same three local bots.

No --dev, --spec, --tires, --fuel or --params on any car. Default seed (no --seed). Robots pick tyres and fuel.

Grid args (grid.sh):
--car johnfwan --name johnfwan_1 --car racingline --name racingline_2 --car johnfwank --name johnfwank_3 --car spongebob --name spongebob_4 --car racingline --name racingline_5 --car johnfwan --name johnfwan_6 --car racingline --name racingline_7 --car johnfwank --name johnfwank_8 --car spongebob --name spongebob_9 --car racingline --name racingline_10 --car johnfwan --name johnfwan_11 --car racingline --name racingline_12 --car johnfwank --name johnfwank_13 --car spongebob --name spongebob_14 --car racingline --name racingline_15 --car johnfwan --name johnfwan_16 --car racingline --name racingline_17 --car spongebob --name spongebob_18 --car racingline --name racingline_19 --car franzhermann --name Franz

## The 16th-place run (Q15.txt; Q15p5.txt is the same on the PR #5 build)
./rr_race --track highmoor --laps 1 $GRID --practice 15 --qualifying

Minimal repro, same result (Franz practice 1:22.420, quali 1:21.628, johnfwan 1:21.408):
./rr_race --track highmoor --laps 1 --car franzhermann --name Franz --car johnfwan --practice 15 --qualifying
Deterministic: identical every run. Franz's quali time is the same with --tires soft (1:21.628; medium gives 1:23.940), so he qualifies on softs.

## Run A: ./rr_race --track highmoor --laps 37 $GRID --practice 5 --qualifying --json A.json
## Run B: ./rr_race --track highmoor --laps 37 $GRID --practice 5 --json B.json   (no quali: entry order, Franz 20th)
P5A/P5B: the same two commands on the PR #5 build.

Telemetry: none for practice/qualifying. weekend.cpp clears telemetryDir for those sessions, so --telemetry only records the race.
Debug: RL_DEBUG=1 prints each session's notes (compound pace fit per bot) to stderr.
Caveat: Windows/MSVC builds may round differently from this Linux build.
