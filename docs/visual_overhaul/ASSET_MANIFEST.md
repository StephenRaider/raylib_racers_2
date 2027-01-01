# Asset manifest

Every third-party file under `assets/`: where it came from, who made it, its licence, and what was done to it. `CREDITS.md` is the
short version for players. Everything is CC0 1.0 unless the licence column says otherwise; CC BY needs its attribution wherever the
game is shown. "PH" is `https://polyhaven.com/a/`, "aCG" is `https://ambientcg.com/view?id=`.

## Skies: `assets/sky/<key>.png`, `<key>_spec.png`, `<key>.json`

2k HDRIs, stored 2048 x 1024 RGBE PNG; `_spec` is a 512 x 512 atlas of GGX-blurred copies. Sun taken out, lit ground put below the
horizon, spherical harmonics in the json: `tools/import_assets.py --skies CACHE_DIR`, which downloads them and checks the md5.
Radiances keep each HDRI's own scale (night is as bright as overcast): set the level with a preset's `sky_intensity`.

| Key | Source | Author | Extra changes | Purpose |
|---|---|---|---|---|
| `kloofendal_partly_cloudy` | PH`kloofendal_48d_partly_cloudy_puresky` | Greg Zaal, Jarod Guest | | looks 0, 3, 4 |
| `mud_road` | PH`mud_road_puresky` | Sergey Rudavin, Jarod Guest | | look 1 |
| `overcast_soil` | PH`overcast_soil_puresky` | Sergej Majboroda, Jarod Guest | | look 2 |
| `clear_day` | PH`kloofendal_43d_clear_puresky` | Greg Zaal | | cloudless noon |
| `evening` | PH`evening_road_01_puresky` | Sergej Majboroda, Jarod Guest | its veiled sun gets a warm irradiance (14 degrees up) | low sun |
| `dusk` | PH`qwantani_dusk_2_puresky` | Greg Zaal, Jarod Guest | saturation 0.85, level 3.77; no sun (it is down) | twilight races |
| `night` | PH`qwantani_moon_noon_puresky` | Greg Zaal, Jarod Guest | moon glare rolled off, saturation 0.75, level 2.02, faint moonlight | floodlit races |
| `overcast_day` | PH`kloofendal_overcast_puresky` | Greg Zaal | saturation 0.45; no sun | rain, grey days |

## Trees: `assets/scenery/species/`

`atlas.png` (2048 x 2048 RGBA) and `<species>.txt` meshes, baked from the 1k versions of these models by `tools/bake_trees.py`:
photographed without light, colours scaled to natural leaf albedos, new low-polygon meshes. Purpose: all trees and bushes of
`rr_viewer2` and `rr_trackview`.

| Species | Source | Author |
|---|---|---|
| `oak` `lime` `poplar` `cypress` `laurel` `hedge` | leaves of PH`tree_small_02` on original crowns | Rico Cilliers |
| `raintree` | PH`jacaranda_tree` | Rico Cilliers, Rob Tuytel |
| `holmoak` | PH`island_tree_02` | Rob Tuytel, Rico Cilliers |
| `scrub` | PH`searsia_burchellii` | James Ray Cock, Jenelle van Heerden |
| `fir` | PH`fir_tree_01` | Rob Tuytel, Rico Cilliers |
| `spruce` | PH`fir_sapling_medium` | Rob Tuytel, Rico Cilliers |
| `pine` | PH`pine_tree_01` | Rob Tuytel, Rico Cilliers |
| `palm` | original (made in `tools/bake_trees.py`) | this project |

`assets/scenery/trees/*` (legacy `rr_viewer` only): "Low Poly Forest Tree Pack" by 99.Miles, **CC BY 4.0**,
https://sketchfab.com/3d-models/low-poly-forest-tree-pack-5ff5a51e74324845a4e4905f182dfb2b ; split into meshes 1 m tall, atlas
resized to 1024 with its opacity as alpha (`tools/import_trees.py`).

## Materials: `assets/materials/<key>/albedo.jpg, normal.jpg, orm.jpg`

ambientCG, resized to 1024, occlusion, roughness and metalness packed into `orm.jpg` (`tools/import_assets.py`).

| Key | Source | Purpose |
|---|---|---|
| `asphalt_worn` | aCG`Road012B` | pit lane, aprons |
| `concrete` | aCG`Concrete046` | walls |
| `metal` | aCG`Metal055A` | armco, posts |
| `rubber` | aCG`Rubber004` | tyre walls |
| `chainlink` (`albedo.png`, 1024) | PH`modular_chainlink_fence`, James Ray Cock and Amal Kumar; alpha packed in | catch fences |

## Buildings (assets/materials), made by `tools/import_buildings.py`

`wall_brick`, `wall_plaster`, `wall_clad`, `wall_stone`, `wall_ribbed`, `roof_tiles`: Poly Haven `brick_wall_006`, `painted_plaster_wall`,
`exterior_wall_cladding_03`, `castle_wall_slates`, `corrugated_iron_02`, `clay_roof_tiles_02` (CC0 1.0), 1024 px. Loaded only by circuits whose venue file says `style buildings 2`.

## Ground (assets/materials), made by `tools/import_ground.py`
path | source URL | author | licence | attribution | resolution | modifications | purpose
---|---|---|---|---|---|---|---
`tarmac/` | https://polyhaven.com/a/gravel_floor_03 | Charlotte Baglioni | CC0 1.0 | not required | 1024 px, about 2 m | slow brightness drifts evened out; AO, roughness and zero metalness repacked as `orm.jpg` | aggregate of track, run-off and painted lines
`gravel_trap/` | https://polyhaven.com/a/gravel_floor_02 | Jenelle van Heerden, Dimitrios Savva | CC0 1.0 | not required | 1024 px, 2 m | same | gravel traps
`earth/` | https://polyhaven.com/a/grass_ground | Charlotte Baglioni | CC0 1.0 | not required | 1024 px, 2.5 m | same | worn ground, forest floor
`turf/` | none: drawn blade by blade by the script | this project | project's own | none | 1024 px, 2 m | none | grass

Removed (no longer used): `asphalt`, `grass`, `gravel`, `dirt` (ambientCG). `asphalt_worn` stays for the paddock slab and venue kit.

## Cars, sound, fonts

| Path | Source | Author | Licence | Changes | Purpose |
|---|---|---|---|---|---|
| `assets/cars/f1_2013_01..11/*` | "[FREE!] 2013 F1 Pack", https://skfb.ly/pCRIA | Dave Love | **CC BY 4.0** | split per car, RR axes, DRS flap hinged, livery sheet unwrapped | cars |
| `assets/cars/driver/*` | "Race Car Driver - Low Poly", https://sketchfab.com/3d-models/race-car-driver-low-poly-0fedfae53537473ba2ee3d9b722e0c66 | tomkart | **CC BY 4.0** | upper body only, seated, curves smoothed, brand marks painted over, textures turned into a team-colour mask (`tools/make_driver.py`) | driver |
| `assets/cars/f1_gearari/*` | `Gearari-FBX.fbx` (named in its `car.json`) | not recorded in the repository | **not recorded: the project owner should confirm** | see its README | car |
| `assets/sound/exhaust_f1v10.wav` | `smooth_35.wav`, https://github.com/ange-yaghi/engine-sim | Ange Yaghi | **MIT** (copy beside it) | renamed | engine sound |
| `assets/fonts/DejaVu*.ttf` | https://dejavu-fonts.github.io | DejaVu fonts team | **Bitstream Vera / DejaVu** (copy beside them) | none | HUD |
| `assets/fonts/BarlowSemiCondensed-*.ttf` | https://github.com/google/fonts/tree/main/ofl/barlowsemicondensed | The Barlow Project Authors (Jeremy Tribby) | **SIL OFL 1.1** (`BARLOW_OFL.txt` beside them) | none | HUD of the follow views |

## Original work

`assets/venues/*` and `assets/venues/kit/*` (`tools/make_venue_atlas.py`; invented brands, lettered with SIL OFL fonts from Google
Fonts that are not shipped), `assets/scenery/species/mixes.json`.
