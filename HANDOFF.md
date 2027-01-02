# HANDOFF: live state. Update at the end of every session and after every push.

Last updated: 2027-01-02 (optimisation thread). Owner: `StephenRaider`. Agents used alternately: Claude Code and OpenAI Codex.
Read `AGENTS.md` first, `docs/knowledge/DECISIONS.md` and `REJECTED.md` before changing behaviour.

## 0. Which branch to work on
`claude/project-thread-hm3vje`. The docs branch `claude/project-thread-4d5tc7` (PR 15) is merged into it; pull before you push, other threads push here too.

## 1. Latest working commit and branch
- Android game: branch `claude/project-thread-hm3vje`, code at `2ad8d6b` (0.7.3, spray with a full grid) plus documentation commits after it.
- Docs-only branch `claude/project-thread-4d5tc7` (this knowledge base, from `f739a0b`): merge into the Android branch, not `main`.
- `main` is far behind (175 commits). Open PRs: #13 visual overhaul, #14 rain physics, #4 GC edition. Nothing may be merged without the owner.
- Another Claude thread ("Optimise Android game to 60 FPS") pushes to `hm3vje` while running phone tests: pull before you push; it owns `mobile/docs/OPTIMISATION_PROGRESS.md` entries for its own work.

## 2. Build status
- 0.7.3 (`2ad8d6b`): 39 of 39 desktop tests pass; the phone program builds and was looked at in pictures (rain, heavy rain, 1 and 20 cars).
- `06_repaired.apk` (0.7.2) measured on the Pixel 8a on 2027-01-02. `08_shadow_test.apk` (0.7.3 plus the shadow switch, off) is installed on the Pixel 8a and opens in the menu. 20 cars, moving, MEDIUM: 54 to 72 FPS.
- The cloud cannot build the APK (no NDK host); the owner's laptop does (`D:\rrgo`).

## 3. Completed work
Android: practice game, 11 own cars, GRID-like menus, benchmark/lab/endurance tools, governor, modules A-F and I of the optimisation brief, dust fix, SAFE GRAPHICS, renderer audit (2027-01-02).
Desktop: see `docs/knowledge/STATUS.md`.

## 4. In progress
- APK 06 meets the target (MEDIUM, 20 cars, 30 FPS on average) in four moving scenes, **without** opponents' driving or physics. Figures: `mobile/docs/OPTIMISATION_PROGRESS.md`, "APK 06".
- The owner is reviewing the audit (`mobile/docs/audit/`): **no further major rendering implementation until they respond.** Small repairs they ask for are fine.

- **Simple shadow mesh, tested 2027-01-02 (APK 08):** one 999-triangle mesh for all cars, switch `carshadow=simple` / `--set carshadow=3`, off. 90 % fewer shadow triangles, no dependable gain on the
  Pixel (at best about 1 ms). Tables: `OPTIMISATION_PROGRESS.md`. Missing: its look in the game, weak phones, the owner's choice.
- **Codex's nine commits are only on the laptop:** `D:\rrgo`, branch `codex/current-state-audit` (1e45933), as patches in `D:\rrgo\codex_patches`; both shadow meshes and `tools/shadowlab` are in them. To be
  brought here; `HANDOFF.md` will conflict. The APK's branch there is `claude/shadow-test`. Raw results: `D:\rrgo\shadow_test`.

## 5. Exact next steps
1. Get the owner's verdict on 07: spray with a grid (`--benchmark 9 --cars 20`), shorter view in rain.
2. Trace the main thread in rain at night with 20 cars (16 ms on the Pixel, more than the pixels cost there): spray puffs, draw calls, uniforms.
3. Present the next step to the owner: for rain and night, work per car on the processor (fewer calls, car meshes) now ranks first; decals and baked sun for the day.
4. Fold any decisions from the owner into `docs/knowledge/DECISIONS.md`.
5. Stale README statements (ABI 11, "only Mercedes bundled") can be corrected in passing.

## 6. Relevant files
`mobile/src/view.cpp` (kTiers, presets), `mobile/src/lab.cpp`, `mobile/assets/lab/*.txt` (lists: `edges`, `mips`, `light`, `grid`, `grid2`, `floor`, `presets_*`, `steps_*`, `dust`, `shots`), `mobile/src/benchmark.cpp`, `mobile/src/governor.hpp`,
`apps/viewer2/renderer2.cpp` (`setPost`, `fitTargets`), `apps/trackview/*`, `mobile/tools/lab_report.py`, `mobile/tools/collect_assets.py`, `mobile/tools/encode_textures.py`, `tools/carlab/*`, `mobile/patch_*.cmake`.

## 7. APK and benchmark locations
- APKs (owner's laptop only, not in Git): `D:\rrgo_share\optimisation\00_baseline.apk` (8b6d71b) ... `05_grid.apk` (0.7.1), `06_repaired.apk` (0.7.2), `07_spray.apk` (0.7.3), `08_shadow_test.apk`; friends' build `D:\rrgo_share\RaylibRacersGO.apk`. Source build dir `D:\rrgo`, tools `D:\rrgo_tools`.
- Benchmarks in Git: `mobile/docs/lab/` (raw), `mobile/docs/OPTIMISATION.md`, `mobile/docs/OPTIMISATION_PROGRESS.md`, audit in `mobile/docs/audit/`. On the phone: `/sdcard/Android/data/com.raylibracers.go/files/` (`lab/`, `benchmark.txt`, `endurance.txt`).
- Raw lab data files (CSV/logs, 2027-01-02 snapshot, including the first 0.7.2 phone runs `bench_06`) are now in `mobile/docs/lab/` (see its README). Raw pictures (~100 MB) stay on the laptop in `D:\rrgo`; everything else is indexed in `docs/knowledge/ASSET_INDEX.md`. Newer runs after this snapshot are still only on the laptop until the optimisation thread pushes them. `bench_06` is summed up in `OPTIMISATION_PROGRESS.md`; its last runs (LOW, HIGH, one car, `grid2` on LOW) are only on the laptop, commit 72b6015.

## 8. Known regressions and unresolved problems
See `docs/knowledge/BUGS_AND_LIMITS.md`. Headlines: edge smoothing figures in older APKs are "no smoothing"; 20-car target met on average, but some frames in rain take over 33 ms; thermal throttle to 30 FPS after ~12 min; Adreno phones untested for all modules; Adreno 829 rain/spray missing on HIGH (SAFE GRAPHICS workaround).

## 9. Decisions awaiting the owner
See `docs/knowledge/DECISIONS.md`, "Awaiting the owner": merge approval; audit next step (decals / meshes / baked sun); HIGH target (60 vs 30 FPS); LOW wet-road trade; verdicts on cars' look, dust look, rain stage 1, buildings; low-end auto-LOW message; Velocita rename timing; trademark and car-pack origin before any sale.

## Session log (newest first; add a line each session)
- 2027-01-02, 16:25 IST: simple shadow mesh for all cars built as a switch and measured: no dependable gain.
- 2027-01-02, afternoon: 07 installed; work methods (`docs/knowledge/AGENT_METHODS.md`) and the phone lab's exact commands (`PHONE_LAB.md`) written down.
- 2027-01-02, 12:32 IST: the owner pauses Claude's optimisation thread and tries Codex. **Known good state to return to: game code `2ad8d6b` (0.7.3), branch `claude/project-thread-hm3vje`.** Please commit in small steps on a branch of your own, so that a step can be taken back.
- 2027-01-02, midday: phone tests with APK 06 (20 cars moving, parts, the floor); spray repaired for a full grid, shorter view in rain (0.7.3).
- 2027-01-02: scope document (`GAME_SCOPE.md`) and six report copies (`reports/`) added. Earlier: knowledge base, AGENTS.md and HANDOFF.md created from project notes and repo docs. Claims taken from notes rather than code were not re-verified; correct them when you find them wrong.
