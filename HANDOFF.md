# HANDOFF: live state. Update at the end of every session and after every push.

Last updated: 2027-01-02 (by the agent that created the knowledge base). Owner: `StephenRaider`. Agents used alternately: Claude Code and OpenAI Codex.
Read `AGENTS.md` first, `docs/knowledge/DECISIONS.md` and `REJECTED.md` before changing behaviour.

## 0. Which branch to work on
Start from `claude/project-thread-hm3vje` if it already has this file; otherwise from `claude/project-thread-4d5tc7` (PR 15, hm3vje + docs). The optimisation thread should `git merge origin/claude/project-thread-4d5tc7` into hm3vje, then keep this file updated on hm3vje. After that merge PR 15 has nothing left to add and can be closed.

## 1. Latest working commit and branch
- Android game: branch `claude/project-thread-hm3vje`, code at `f739a0b` ("0.7.2: edge smoothing repaired; --benchmark with --cars ...") plus documentation commits after it.
- Docs-only branch `claude/project-thread-4d5tc7` (this knowledge base, from `f739a0b`): merge into the Android branch, not `main`.
- `main` is far behind (175 commits). Open PRs: #13 visual overhaul, #14 rain physics, #4 GC edition. Nothing may be merged without the owner.
- Another Claude thread ("Optimise Android game to 60 FPS") pushes to `hm3vje` while running phone tests: pull before you push; it owns `mobile/docs/OPTIMISATION_PROGRESS.md` entries for its own work.

## 2. Build status
- Reported at `fe42e0d` (audit): 39 of 39 desktop tests pass; the phone program builds for the desktop. Not re-run by the docs author.
- APK: `05_grid.apk` (0.7.1) built, never run on a phone. No APK of 0.7.2 yet.
- The cloud cannot build the APK (no NDK host); the owner's laptop does (`D:\rrgo`).

## 3. Completed work
Android: practice game, 11 own cars, GRID-like menus, benchmark/lab/endurance tools, governor, modules A-F and I of the optimisation brief, dust fix, SAFE GRAPHICS, renderer audit (2027-01-02).
Desktop: see `docs/knowledge/STATUS.md`.

## 4. In progress
- Optimisation campaign, waiting on phone measurements of the repaired edge smoothing and of module H with 20 cars (`mobile/docs/OPTIMISATION_PROGRESS.md`, Next steps).
- The owner is reviewing the audit: **no further major rendering implementation until they respond.**

## 5. Exact next steps
1. Ask the owner for an APK `06` from `f739a0b` (or later) and a connected Pixel 8a; run: `--lab` list `grid` at `--quality 1,0,2`, BENCHMARK with `00_baseline` vs `06`, then `--set mips=0`. Record every result in `mobile/docs/OPTIMISATION.md` and raw files in `mobile/docs/lab/`.
2. Measure what FINE edge smoothing costs; decide A's settings from that only.
3. Prepare the comparison for audit ranks 2/3/5 (decals, car meshes, baked sun): minimum-cost experiment to find the ceiling; present to the owner.
4. Fold any decisions from the owner into `docs/knowledge/DECISIONS.md`.
5. Stale README statements (ABI 11, "only Mercedes bundled") can be corrected in passing.

## 6. Relevant files
`mobile/src/view.cpp` (kTiers, presets), `mobile/src/lab.cpp`, `mobile/assets/lab/*.txt` (lists: `edges`, `mips`, `light`, `grid`, `presets_*`, `steps_*`, `dust`, `shots`), `mobile/src/benchmark.cpp`, `mobile/src/governor.hpp`,
`apps/viewer2/renderer2.cpp` (`setPost`, `fitTargets`), `apps/trackview/*`, `mobile/tools/lab_report.py`, `mobile/tools/collect_assets.py`, `mobile/tools/encode_textures.py`, `tools/carlab/*`, `mobile/patch_*.cmake`.

## 7. APK and benchmark locations
- APKs (owner's laptop only, not in Git): `D:\rrgo_share\optimisation\00_baseline.apk` (8b6d71b) ... `05_grid.apk` (0.7.1); friends' build `D:\rrgo_share\RaylibRacersGO.apk`. Source build dir `D:\rrgo`, tools `D:\rrgo_tools`.
- Benchmarks in Git: `mobile/docs/lab/` (raw), `mobile/docs/OPTIMISATION.md`, `mobile/docs/OPTIMISATION_PROGRESS.md`, audit in `mobile/docs/audit/`. On the phone: `/sdcard/Android/data/com.raylibracers.go/files/` (`lab/`, `benchmark.txt`, `endurance.txt`).
- Raw lab data files (CSV/logs, 2027-01-02 snapshot, including the first 0.7.2 phone runs `bench_06`) are now in `mobile/docs/lab/` (see its README). Raw pictures (~100 MB) stay on the laptop in `D:\rrgo`; everything else is indexed in `docs/knowledge/ASSET_INDEX.md`. Newer runs after this snapshot are still only on the laptop until the optimisation thread pushes them. `bench_06` results still need analysing.

## 8. Known regressions and unresolved problems
See `docs/knowledge/BUGS_AND_LIMITS.md`. Headlines: edge smoothing figures in older APKs are "no smoothing"; 20-car 30 FPS target unmet/unmeasured; thermal throttle to 30 FPS after ~12 min; Adreno phones untested for all modules; Adreno 829 rain/spray missing on HIGH (SAFE GRAPHICS workaround).

## 9. Decisions awaiting the owner
See `docs/knowledge/DECISIONS.md`, "Awaiting the owner": merge approval; audit next step (decals / meshes / baked sun); HIGH target (60 vs 30 FPS); LOW wet-road trade; verdicts on cars' look, dust look, rain stage 1, buildings; low-end auto-LOW message; Velocita rename timing; trademark and car-pack origin before any sale.

## Session log (newest first; add a line each session)
- 2027-01-02: scope document (`GAME_SCOPE.md`) and six report copies (`reports/`) added. Earlier: knowledge base, AGENTS.md and HANDOFF.md created from project notes and repo docs. Claims taken from notes rather than code were not re-verified; correct them when you find them wrong.
