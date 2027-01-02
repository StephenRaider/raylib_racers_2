---
name: Research, references, optimisation findings, raw data
---
# Research and benchmarks

Reports were first published as private claude.ai pages; copies are now in `docs/knowledge/reports/` (charts and pictures omitted; raw data in `mobile/docs/lab`) and the audit in `mobile/docs/audit/`. The scope document is `GAME_SCOPE.md`.

## Where the optimisation knowledge is (read before touching performance)
| What | Where |
|---|---|
| Ledger of every optimisation tried: bottleneck, measured, look, decision; FPS by build | `mobile/docs/OPTIMISATION.md` |
| Module A-I state, APK list, test tables, next steps | `mobile/docs/OPTIMISATION_PROGRESS.md` |
| Renderer audit 2027-01-02 (counts, status matrix, corrections, ranked plan) | `mobile/docs/audit/RENDERER_AUDIT_2027-01-02.md`, counters in `mobile/docs/audit/tools` |
| Raw lab data (CSV, logs, shots): decomposition of cost, presets, dust, compare runs | `mobile/docs/lab/` (`full_cool.csv`, `main.csv`, `sections.csv`, `presets/*`, `compare_*.txt`) |
| Methods: lab, bench, endurance, governor | `mobile/README.md` ("Measuring on a phone", "The lab", "Frame rate and picture size") |
| Later APK 06 raw files | LOW, HIGH, one car and LOW `grid2` runs from `72b6015` are already tracked in this checkout under `mobile/docs/lab/bench_06` |
| Handoff reconciled against code and local artifacts | `CURRENT_STATE_RECONCILIATION_2027-01-02.md`: current source, baseline limitations, car/shadow/baking status and recommended modules |
| Report copies | `docs/knowledge/reports/` (cost decomposition, presets, performance, rain plan, career plan, team book) |
| Screenshots, own-car pictures, liveries | the owner's Claude project folder; not in Git |

## Key findings so far (each with its source file)
- Pixel 8a cost decomposition (MEDIUM, 65% picture, 2027-01-01): see OPTIMISATION.md "What each part costs". Trees 33% of a MEDIUM day frame in the old measurements; cars are 68% of triangles with 20 cars; light is solved per pixel every frame.
- Presets (2027-01-02): LOW and MEDIUM run the same scene shaders (LEAN); HIGH roughly doubles MEDIUM's frame time (90% picture, ambient occlusion, 64-bit light); LOW saves 23-25% over MEDIUM. HIGH's distance blur never starts on a clear day (bug-like, see BUGS).
- Dust off track cost 18.3 ms/frame with ~700 lit puffs; now 1.2 ms (`17ccca0`).
- Step results per module in the progress file (A: FINE for 4x MSAA; B mips; C HIGH waste; D trees; E plain light).
- FPS by build on the Pixel 8a: 47-87 FPS uncapped in all ten scenes at `9e1d427`, 0.78 GB; hot after 11-13 min on USB power, then 30 FPS.
- **20 cars moving, APK 06, 2027-01-02** (mean FPS: clear day / rain day / clear night / heavy rain night): LOW 60/58/80/61, MEDIUM 51/48/64/45, HIGH 50/42/68/37; one car MEDIUM 120/79/78/73. The floor and the cost of each part: progress file.
- 22 cars MEDIUM before module H: 43 FPS day, 22 rain night (standing, no opponents' driving/physics).
- Friends' phones (anonymous): Adreno 619 LOW 8 FPS (not targeted); Adreno 642L MEDIUM 26 FPS dry, 15-18 wet/dusk/night (0.5.2 or older); Adreno 740 (S23 Ultra) had a blank 3D picture in 0.3 (fixed 0.3.1); Adreno 829 HIGH 46 FPS, rain/spray invisible (suspected depth-texture issue; SAFE GRAPHICS turns off the tile multisample shortcut). 3DMark Wild Life Extreme: Nothing Phone (1) 692, Pixel 8a 2466, S23 Ultra 3645, S25 Ultra 5900.
- Adreno phones: nothing of the optimisation modules has been measured on them.

## External references
- FXAA idea (our own implementation); SMAA omitted: Adreno 540 study, 43 vs 60 FPS (Técnico Lisboa abstract linked in OPTIMISATION_PROGRESS.md).
- D_GGX from Filament (Apache 2.0, in `CREDITS.md`); raylib 5.5; Arm astc-encoder (Apache 2.0). Driver model "Race Car Driver - Low Poly" by tomkart (CC BY 4.0, credit needed).
- GRID Autosport mobile UI: public videos only, `mobile/docs/GRID_MOBILE_UI_REFERENCE.md`. Handling tuned by feel; never reverse engineered.
- Car models for reference only (Sketchfab, creator "Dave Love"/@Tyler_Dave): licences unreliable (Assetto Corsa/ripped textures); nothing downloaded into the repo.
- Rain physics plan and stages: see `STATUS.md` (PR 14); broadcast TV/director research is summarised in `docs/visual_overhaul/MASTER_PLAN.md`.
