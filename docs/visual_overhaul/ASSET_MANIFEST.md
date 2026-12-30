# Asset manifest (overhaul)
No new external assets added in milestone 1. Entries go here: path | source URL | author | licence | attribution | resolution | modifications | purpose.
Existing assets are credited in `CREDITS.md` and `assets/scenery/CREDITS.md`.

## Ground (assets/materials), made by `tools/import_ground.py`
path | source URL | author | licence | attribution | resolution | modifications | purpose
---|---|---|---|---|---|---|---
`tarmac/` | https://polyhaven.com/a/gravel_floor_03 | Charlotte Baglioni | CC0 1.0 | not required | 1024 px, about 2 m | slow brightness drifts evened out; AO, roughness and zero metalness repacked as `orm.jpg` | aggregate of track, run-off and painted lines
`gravel_trap/` | https://polyhaven.com/a/gravel_floor_02 | Jenelle van Heerden, Dimitrios Savva | CC0 1.0 | not required | 1024 px, 2 m | same | gravel traps
`earth/` | https://polyhaven.com/a/grass_ground | Charlotte Baglioni | CC0 1.0 | not required | 1024 px, 2.5 m | same | worn ground, forest floor
`turf/` | none: drawn blade by blade by the script | this project | project's own | none | 1024 px, 2 m | none | grass

Removed (no longer used): `asphalt`, `grass`, `gravel`, `dirt` (ambientCG). `asphalt_worn` stays for the paddock slab and venue kit.
