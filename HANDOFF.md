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

- 2027-01-02: Installed and validated the personal `route-models` Codex skill outside the repository. No game changes or builds.
Android: practice game, 11 own cars, GRID-like menus, benchmark/lab/endurance tools, governor, modules A-F and I of the optimisation brief, dust fix, SAFE GRAPHICS, renderer audit (2027-01-02).
Desktop: see `docs/knowledge/STATUS.md`.

## 4. In progress
- APK 06 meets the target (MEDIUM, 20 cars, 30 FPS on average) in four moving scenes, **without** opponents' driving or physics. Figures: `mobile/docs/OPTIMISATION_PROGRESS.md`, "APK 06".
- The owner is reviewing the audit (`mobile/docs/audit/`): **no further major rendering implementation until they respond.** Small repairs they ask for are fine.

- **Simple shadow mesh, tested 2027-01-02 (APK 08):** one 999-triangle mesh for all cars, switch `carshadow=simple` / `--set carshadow=3`, off. 90 % fewer shadow triangles, no dependable gain on the
  Pixel (at best about 1 ms). Tables: `OPTIMISATION_PROGRESS.md`. Missing: its look in the game, weak phones, the owner's choice.
- **Codex's nine commits** (shadow studies, both meshes, `tools/shadowlab`) are merged here since 16:45 IST. Raw phone results: `mobile/docs/lab/shadow_test`.

## 5. Exact next steps
- **Weakest device so far: Redmi Pad SE (Adreno 610), LOW, 864 x 540, one car: 19 FPS dry, 10 to 13 damp, rain, dusk, night.** First find what limits it (pixels, triangles or processor): list `floor` and switches on that tablet. Proposal for a fourth, baked level: `OPTIMISATION_PROGRESS.md`, "Weak devices". Not approved yet.
- **Owner, 2027-01-02 16:46 IST: LOW is aimed at the Nothing Phone (1), not at that tablet;** painted (baked) shadows and light are the favoured way for LOW. Start of a trial: asked, unanswered. Missing: a LOW benchmark of 0.7.3 on that phone.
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
- Raw lab data files (CSV/logs, including the later APK 06 LOW/HIGH/one-car and LOW `grid2` runs from `72b6015`) are tracked in `mobile/docs/lab/` in this checkout. Results are summed up in `OPTIMISATION_PROGRESS.md`. Raw preset picture folders remain on the laptop; curated and some later lab pictures are tracked. See `docs/knowledge/ASSET_INDEX.md`.

## 8. Known regressions and unresolved problems
See `docs/knowledge/BUGS_AND_LIMITS.md`. Headlines: edge smoothing figures in older APKs are "no smoothing"; 20-car target met on average, but some frames in rain take over 33 ms; thermal throttle to 30 FPS after ~12 min; Adreno phones untested for all modules; Adreno 829 rain/spray missing on HIGH (SAFE GRAPHICS workaround).

## 9. Decisions awaiting the owner
See `docs/knowledge/DECISIONS.md`, "Awaiting the owner": merge approval; audit next step (decals / meshes / baked sun); HIGH target (60 vs 30 FPS); LOW wet-road trade; verdicts on cars' look, dust look, rain stage 1, buildings; low-end auto-LOW message; Velocita rename timing; trademark and car-pack origin before any sale.

## Session log (newest first; add a line each session)
- 2027-01-02, 16:45 IST: Codex's commits merged; Redmi Pad SE benchmark recorded.
- 2027-01-02, 16:25 IST: simple shadow mesh for all cars built as a switch and measured: no dependable gain.
- 2027-01-02, afternoon: 07 installed; work methods (`docs/knowledge/AGENT_METHODS.md`) and the phone lab's exact commands (`PHONE_LAB.md`) written down.
- 2027-01-02, saved the exact reviewed Thornbury 999- and 2,503-triangle meshes as GLBs, with the side-light results and instructions for Claude under `tools/shadowlab/`. Verified both GLB position and index arrays against the PC review scene.
- 2027-01-02, owner said the 999-triangle PC caster looks good enough. Slower 12-second full turn in `D:\rrgo_shots\shadow-approved-view\full-rotation-slow.mp4`. Proposed a switchable trial for opponents outside the close shadow pass, then a matched 20-car phone test. Production integration and measurements pending.
- 2027-01-02, revised the PC low caster to 999 triangles after owner markup. Filled the nose/tub, sidepod shoulder and engine-cover volumes. The 275° matched still and rotating comparison live in `D:\rrgo_shots\shadow-approved-view`. The rear gap is much smaller, with some front suspension detail still missing.
- 2027-01-02, added 18 triangles to the 945-triangle caster to restore Thornbury's large rear-wing and floor surfaces. The 963-triangle version and before/after captures are under `D:\rrgo_shots\shadow-panels`. Still a flat-road PC trial.
- 2027-01-02, Method A three-way PC comparison at `D:\rrgo_shots\shadow-three\shadow-proxy.html` and `shadow-comparison.mp4`. Full 51,102, medium 2,503, low 945 caster triangles. Larger gaps and squarer edges are visible on the low caster at low sun. Visual trial only.
- 2027-01-02, the owner rejected the Method B atlas look and requested Method A. PC proxy comparison at `D:\rrgo_shots\shadow-proxy-final\shadow-proxy.html` and `method-a-rotation.mp4`. Full Thornbury caster 51,102 triangles, proxy 2,503. Same angle and projection on both sides. Flat-road visual review pending.
- 2027-01-02, PC shadow rotation review clip at `D:\rrgo_shots\shadow32\shadow-rotation.mp4` (local capture script movie.py). One revolution at 22° elevation, 12 frames per atlas interval at 30 fps. Left full mesh, right blended atlas. Visual review pending.
- 2027-01-02, Method B PC viewer in `tools/shadowlab`, local `D:\rrgo_shots\shadow32\shadow32.html`. See “Method B PC visual trial” in `docs/knowledge/RESEARCH_AND_BENCHMARKS.md`. Low sun shows double edges halfway between directions. Await owner look review. No phone testing or production changes.
- 2027-01-02, owner prioritised shadows first. See “Car shadow geometry proposal” in `docs/knowledge/RESEARCH_AND_BENCHMARKS.md` for game sources, the existing 22-car box experiment and proposed distant proxy trial. No renderer changes or new benchmarks.
- 2027-01-02, Codex triangle check. APK 06 Pixel 8a standing day, 20 cars at 600 m, `mobile/docs/lab/bench_06/grid2_q{0,1}.csv`, round 1. Subtracting “no car shadow maps” from default shadow counts gives 438.8k LOW and 496.9k MEDIUM car-shadow triangles per frame. Subtracting “only the driven car” from default scene counts gives 491.4k for the 19 opponents on either tier. Existing counters only. No new run or game change.
- 2027-01-02, Codex recorded the three-page Mobile Racing Visual Optimization Guide in `docs/knowledge/RESEARCH_AND_BENCHMARKS.md` with existing paths and quick lab comparisons. Suggestions only. No implementation, preset changes or new tests.
- 2027-01-02, Codex audit: created `codex/current-state-audit` from local merge `5e46eb6`; latest game source remains `2ad8d6b`. Read the external context handoff as historical context, then checked docs, history, runtime paths, car assets, raw 06 data and local APK/build evidence. Full reconciliation and proposed next modules: `docs/knowledge/CURRENT_STATE_RECONCILIATION_2027-01-02.md`. No game code/assets, phone state or existing untracked files changed; no new build/phone measurement. 07 exists and its local build log succeeds, but performance and owner verdict remain unverified. Latest 06 LOW/HIGH/floor data is already tracked. No push/fetch performed; locally recorded origin is not proof of server head. Next: 07/06 matched baseline and wet-night CPU trace, then proposed player-inclusive car LOD and submission work, shadow decals/atlas, baked sun trial. This audit does not approve pending visual/architecture decisions.
- 2027-01-02, 12:32 IST: the owner pauses Claude's optimisation thread and tries Codex. **Known good state to return to: game code `2ad8d6b` (0.7.3), branch `claude/project-thread-hm3vje`.** Please commit in small steps on a branch of your own, so that a step can be taken back.
- 2027-01-02, midday: phone tests with APK 06 (20 cars moving, parts, the floor); spray repaired for a full grid, shorter view in rain (0.7.3).
- 2027-01-02: scope document (`GAME_SCOPE.md`) and six report copies (`reports/`) added. Earlier: knowledge base, AGENTS.md and HANDOFF.md created from project notes and repo docs. Claims taken from notes rather than code were not re-verified; correct them when you find them wrong.
