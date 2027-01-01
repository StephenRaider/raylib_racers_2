# Credits

Third-party assets in this repository, by folder. Everything here is CC0 (public domain)
or CC BY 4.0; CC BY items need the attribution below wherever the game is shown or shipped.

## assets/materials (PBR textures)

From [ambientCG](https://ambientcg.com), CC0 1.0. Resized to 1024 px and repacked
(ambient occlusion, roughness and metalness in one `orm.jpg`) by `tools/import_assets.py`.

| Folder | Source material |
|---|---|
| `asphalt_worn` | [Road012B](https://ambientcg.com/view?id=Road012B) |
| `concrete` | [Concrete046](https://ambientcg.com/view?id=Concrete046) |
| `metal` | [Metal055A](https://ambientcg.com/view?id=Metal055A) |
| `rubber` | [Rubber004](https://ambientcg.com/view?id=Rubber004) |

The ground comes from [Poly Haven](https://polyhaven.com), CC0 1.0, repacked at 1024 px with its slow brightness
drifts evened out by `tools/import_ground.py`:

| Folder | Source material |
|---|---|
| `tarmac` | [Gravel Floor 03](https://polyhaven.com/a/gravel_floor_03) by Charlotte Baglioni |
| `gravel_trap` | [Gravel Floor 02](https://polyhaven.com/a/gravel_floor_02) by Jenelle van Heerden and Dimitrios Savva |
| `earth` | [Grass Ground](https://polyhaven.com/a/grass_ground) by Charlotte Baglioni |
| `turf` | drawn by `tools/import_ground.py`, no outside source |

The walls and roofs of the weathered buildings come from Poly Haven too, CC0 1.0, repacked by `tools/import_buildings.py`:

| Folder | Source material |
|---|---|
| `wall_brick` | [Brick Wall 006](https://polyhaven.com/a/brick_wall_006) |
| `wall_plaster` | [Painted Plaster Wall](https://polyhaven.com/a/painted_plaster_wall) |
| `wall_clad` | [Exterior Wall Cladding 03](https://polyhaven.com/a/exterior_wall_cladding_03) |
| `wall_stone` | [Castle Wall Slates](https://polyhaven.com/a/castle_wall_slates) |
| `wall_ribbed` | [Corrugated Iron 02](https://polyhaven.com/a/corrugated_iron_02) |
| `roof_tiles` | [Clay Roof Tiles 02](https://polyhaven.com/a/clay_roof_tiles_02) |

`chainlink` (the catch fences) is the wire texture of Poly Haven's
[Modular Chainlink Fence](https://polyhaven.com/a/modular_chainlink_fence), CC0 1.0,
with its alpha mask packed in.

## assets/sky (HDRI skies)

From [Poly Haven](https://polyhaven.com), CC0 1.0. Converted to
RGBE PNG with the sun taken out (the renderer draws it), the ground below the horizon
replaced by lit grass, and prefiltered for reflections, by `tools/import_assets.py`.

| File | Source HDRI |
|---|---|
| `kloofendal_partly_cloudy` | [Kloofendal 48d Partly Cloudy (Pure Sky)](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky) |
| `mud_road` | [Mud Road (Pure Sky)](https://polyhaven.com/a/mud_road_puresky) |
| `overcast_soil` | [Overcast Soil (Pure Sky)](https://polyhaven.com/a/overcast_soil_puresky) |
| `clear_day` | [Kloofendal 43d Clear (Pure Sky)](https://polyhaven.com/a/kloofendal_43d_clear_puresky) |
| `evening` | [Evening Road 01 (Pure Sky)](https://polyhaven.com/a/evening_road_01_puresky) |
| `dusk` | [Qwantani Dusk 2 (Pure Sky)](https://polyhaven.com/a/qwantani_dusk_2_puresky) |
| `night` | [Qwantani Moon Noon (Pure Sky)](https://polyhaven.com/a/qwantani_moon_noon_puresky) |
| `overcast_day` | [Kloofendal Overcast (Pure Sky)](https://polyhaven.com/a/kloofendal_overcast_puresky) |

## assets/cars/f1_2013_01 .. 11

The eleven cars of "[FREE!] 2013 F1 Pack" (https://skfb.ly/pCRIA) by Dave Love, licensed
CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). Changes: the pack's single model
split into one folder per car (body and wheels, metres, RR layout; see each `car.json`), the rear
wing's DRS flap cut out and hinged (`tools/rig_drs.py`), and the paint re-mapped as a livery sheet
(`tools/unwrap_livery.py`). Only `f1_2013_02` carries the wheels; the others use its.

## assets/cars/driver

The driver is made from "Race Car Driver - Low Poly" by tomkart
(https://sketchfab.com/3d-models/race-car-driver-low-poly-0fedfae53537473ba2ee3d9b722e0c66), licensed CC BY 4.0
(https://creativecommons.org/licenses/by/4.0/). Changes: cropped to the upper body, seated, curves smoothed, all brand
marks painted over, and recoloured for each team (`tools/make_driver.py`).

## tools/track_refs/spa_profile.json

The road heights of the Ardennes Ring come from "Circuit de Spa-Francorchamps 1992 layout"
(https://skfb.ly/pLQ7P) by Dave Love, licensed under Creative Commons Attribution 4.0
(http://creativecommons.org/licenses/by/4.0/). Only the height of its road along the lap was read off
(metres above the lowest point, every 10 m); none of its geometry or textures is in the repository.

The layout of the structures beside the track (where grandstands, tyre walls, fences, marshal posts and buildings
stand, how thick the forest is) was designed with the real circuits in mind; the 3D scenes of Real Racing 3
were looked at as a reference only, and nothing from them is in the repository.

## assets/sound

`exhaust_f1v10.wav` is `smooth_35.wav` from [engine-sim](https://github.com/ange-yaghi/engine-sim)
by Ange Yaghi (AngeTheGreat), MIT licence (copy in `assets/sound/ENGINE_SIM_LICENSE.txt`): the exhaust
impulse response of its F1 V10 engine. The V8 sound runs its firing pulses through it.

## Surface sounds

The kerb rumble, grass and gravel sounds are generated in code (`apps/viewer/surface_sound.cpp`) from noise
and oscillators. There are no audio files, so nothing to credit.

## assets/scenery

`species` (the trees of `rr_viewer2` and `rr_trackview`): baked from Poly Haven plants, CC0 1.0, see
[assets/scenery/species/CREDITS.md](assets/scenery/species/CREDITS.md). `trees` (only the legacy `rr_viewer`): Low Poly Forest
Tree Pack, CC BY 4.0, see [assets/scenery/CREDITS.md](assets/scenery/CREDITS.md).

## assets/fonts

DejaVu fonts, see [assets/fonts/DEJAVU_LICENSE.txt](assets/fonts/DEJAVU_LICENSE.txt).

## Shaders

The phone version of the GGX highlight in `apps/trackview/gfx.cpp` (`D_GGX`) follows the half-precision form in
[Filament](https://github.com/google/filament)'s `surface_brdf.fs`, Copyright The Android Open Source Project, Apache License 2.0.

## mobile/textures

The pictures above (materials, cars, trees) packed into ASTC blocks for the phone game by `mobile/tools/encode_textures.py`; the
same authors and licences apply. Packed with Arm's [astcenc](https://github.com/ARM-software/astc-encoder) 5.3.0 (Apache 2.0), which is not in the repository.
