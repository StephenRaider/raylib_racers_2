---
name: Asset generation and modelling workflows
---
# Workflows

## Own cars and liveries (`tools/carlab`, README there is authoritative)
`tools/carlab/dna/*.json` describe each team's car; `build.py` generates meshes/UV/textures into `mobile/cars` (glTF via `glb.py`), checks sponsors (`brands.json`) and team lineage (`lineage.json`).
`--template` prints the labelled UV template for livery painting (upright flanks and top in the same place on every car). "finish" in a car's dna sets metallic/chrome.
Reuse parts between teams (`parts.py`). Proportions must match real era cars; verify by a *blind test* (all cars in one paint/wheels, shuffled, owner picks ours) and T-cam comparisons beside a real car.
Pictures the owner reviews: before / now / real / same spot. Reference pictures for cars from Sketchfab are downloaded by the owner (their login) into `D:\RR2_reference`, never shipped.

## Tracks and scenery
`tools/trackgen.py`, `tracetrack.py`, `import_*.py` (trees, buildings, ground), `bake_trees.py`, `make_venue_atlas.py`; `.trk` (control points with height/bank) and `.venue` (style switches like `style buildings 2`). Hidden-map bake: `rr_mobile --bake-hidden <file>` then `--check-hidden`.
`docs/visual_overhaul/ASSET_MANIFEST.md`, `VENUES.md`, `PRESETS.md`, `QA.md` document asset sources and checks. Track references: `tools/track_refs`.

## Textures for the phone
`mobile/tools/encode_textures.py` packs ASTC; `collect_assets.py` selects APK content. Liveries: `tools/make_liveries.py`, `unwrap_livery.py`; GC liveries in the owner's project folder (`gc/liveries`).

## Drivers, sound, screenshots
`tools/make_driver.py` (driver model, credit tomkart). Engine sound synth (`engine_sounds/`, owner's project folder; V8 in the game via exhaust response). Screenshots: `--shot`; videos by the owner's laptop.
