---
name: Rejected approaches and why
---
# Rejected or refused approaches (do not re-propose without new evidence)

| Approach | Why rejected | Source |
|---|---|---|
| First phone renderer with its own simple drawing | Owner: "wth is this"; replaced by RR2's own renderer on GLES3 | 2026-12-31 |
| Tilt steering | Owner: no tilt; virtual wheel | scope |
| Copying GRID's look/menus too closely; reverse engineering GRID | Owner's rule: black-box/public sources only; "must not look too much like GRID's" | |
| Using ripped assets (Real Racing 3 packs `D:\RR2 assets`, Sketchfab F1 models, "ripped" uploads) in the game | Licence/legal. Sketchfab only as reference | |
| (Not rejected) One simple shadow mesh for all cars | Measured on the Pixel 8a 2027-01-02: 90 % fewer shadow triangles, no dependable gain (at best about 1 ms). Kept as a switch, off; weak phones not measured | OPTIMISATION_PROGRESS, APK 08 |
| Car shadow atlas per era, as 32 blended directions | The owner saw Codex's PC trial on 2027-01-02 and rejected its look (double edges between directions at low sun); simple meshes preferred | HANDOFF session log, RESEARCH_AND_BENCHMARKS "Method B" |
| SMAA | Adreno 540 study: 43 vs 60 FPS; FXAA-like FINE chosen | progress file |
| MSAA kept, motion blur off | MSAA off was first rejected (shimmer), later replaced by post edge smoothing (module A); motion blur off: no gain | OPTIMISATION |
| Mip levels everywhere incl. tarmac (mode 2) | Road's grain vanishes in motion | progress B |
| Smaller picture alone (3/4) | Only 0.8-1.0 ms; governor only when it pays | OPTIMISATION |
| EXT_multi_draw_arrays | Not on the Pixel | OPTIMISATION |
| Raylib's default half-precision shader | Jittering racing line on phones; patched in `patch_rlgl.cmake` | |
| Dust puffs each fully lit | 18 ms a frame; replaced by soft clouds (`--set dust=1`) | |
| Adding up per-feature savings | Not additive; measure builds as a whole | owner rule |
| Lower quality to get speed | Owner wants less work per frame (bake/share/reuse) not worse look | |
| Real companies' names inside the game (Veloce, Voltara, Lotus-like names, "F1") | Trademark risk; fictional names (`tools/carlab/brands.json`, Velocita) | |
| Renaming teams per season in the career | One name per team for the whole career | |
| Dense spray, flat overlay rain, dark blur behind UI, helicopter/top-down director shots, replays | Owner disliked / "no need" | visual overhaul |
| Fuel management in the phone career | "Probably no"; only era 1 refuelling | |
| Pure linear career | Not strictly linear: redo seasons, offers by results | |
| Running phone tests using other apps or data on the Pixel | Rule: only our game | |
