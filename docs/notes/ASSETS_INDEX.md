# D:\RR2 assets: asset index

Read-only inventory. Nothing was moved, renamed or modified.
Depth: the 2013 F1 pack was opened and inspected. Every other zip, 7z and EXR was **not opened**; its entry is from filename, size and the credits text file only.

## 1. 2013 F1 pack (`free-2013-f1-pack.zip`, 28.6 MB)

- **Source:** "[FREE!] 2013 F1 Pack" by Dave Love (SketchFab), https://skfb.ly/pCRIA
- **Licence:** CC BY 4.0. Attribution required. Commercial use and modification allowed.
- **Contents:** `source/2013 F1.glb` (23.7 MB) plus 16 PNG diffuse textures in `textures/`.
- **Format:** glTF 2.0 binary (.glb), one node, one mesh, 16 primitives/materials. Extension used: KHR_materials_specular.
- **Polys:** about 402k triangles, about 480k vertices. Heavy for real-time. Plan a decimated LOD if this goes in-game.
- **Textures:** 16 diffuse maps, Meshpart*_diff_N and Wheel1_diff_2. Mostly 1024×1024; Meshpart4 is 624×624, Meshpart69 is 512×512, Meshpart71 is 1024×256. One extra spec map is embedded (Meshpart43_spec). Materials are PBR metallic-roughness, but only diffuse maps are supplied, so roughness and metallic come from scalar values.
- **Wheels:** not separate objects. Wheel1 is one material slot inside the single mesh. Splitting wheels out will need a DCC tool.
- **UVs:** every primitive has TEXCOORD_0.
- **Animations / skins:** none.
- **Flag:** no issues found. Attribution is required in any shipped build.

## 2. Single-model downloads (CC BY unless noted)

Most have a matching `credits_*.txt` file with the author, source URL and licence. The rows below say which do not.

| File | Source / author | Licence | Notes |
|---|---|---|---|
| `albert_park_circuit_melbourne_2018_layout.glb` (124 MB) | Dave Love, SketchFab | CC BY 4.0 | Track layout. Credits file present. |
| `circuit-de-spa-francorchamps-1992-layout.zip` (37 MB) | Dave Love, SketchFab | CC BY 4.0 | Track layout. Credits file present. |
| `suzuka-circuit-2001-layout.zip` (133 MB) | Dave Love, SketchFab | CC BY 4.0 | Track layout. Credits file present. |
| `cartoon-race-track-oval.zip` (186 MB) | RCC Design, SketchFab | CC BY 4.0 | Credits file present. |
| `city-speedway-v2.zip` (16 MB) | unknown | **unclear** | `credits_city_speedway_v2.txt` is **empty (0 bytes)**. Author and licence need to be checked on the source page before use. |
| `drift-race-track-free.zip` (109 MB) | Nicholas-3D, SketchFab | **CC BY-ND 4.0** | No derivatives. Cannot modify the models, so no re-texturing or re-meshing for the game. |
| `karting-club-lider-outdoor-race-track-ready.zip` (201 MB) | Nikita Teploukhov, SketchFab | **CC BY-NC 4.0** | Non-commercial only. Blocks any sold or monetised build. |
| `a-forest-3-with-a-road-at-night-for-game.zip` (71 MB) | dasy444, SketchFab | CC BY 4.0 | Credits file present. |
| `landscape-forest-mountains.zip` (45 MB) | dasy444, SketchFab | CC BY 4.0 | Credits file present. |
| `the-landscape-is-a-forest-in-the-mountains.zip` (34 MB) | unknown | **no credits file** | Check source before use. |
| `ccity-building-set-1.zip` (19 MB) | Neberkenezer, SketchFab | CC BY 4.0 | Credits file present ("credits-city-building-set 1.txt"). |
| `city-at-night-low-poly-skyscrapers.zip` (12 MB) | unknown | **no credits file** | Check source before use. |
| `street-city-buildings-8.zip` (4 MB) | unknown | **no credits file** | Check source before use. |
| `concrete_road_barrier_2k.fbx.zip` (23 MB) | unknown | **no credits file** | Looks like a prop. Name suggests a 2K asset set. Check source. |
| `modular_chainlink_fence_2k.fbx.zip` (48 MB) | unknown | **no credits file** | Looks like a prop. Name suggests a 2K asset set. Check source. |

Track-layout models (Albert Park, Spa, Suzuka) and the 2013 F1 car are each credited separately. Keep the credit lines when they ship.

## 3. RealRacing3_Tracks/ (folder of 7z archives, about 1.7 GB total)

- **Files:** 31 .7z archives, one per track (Bathurst, Brands Hatch, Catalunya, COTA, Daytona, Dubai, Hockenheim, Hong Kong, Indianapolis, Interlagos (brazil), Leipzig, Laguna Seca, Le Mans, Limerock, Melbourne, Monaco, Monza, New York (2 versions), Nürburgring, Berlin, Red Bull Ring, Richmond, Sebring, Silverstone, Singapore, Spa, Suzuka, Yas Marina), plus `common.7z` (253 MB), `Menu.7z` and `Tutorial.7z`.
- **Source:** appears to be extracted from EA's mobile game *Real Racing 3*.
- **Licence:** **none provided.** No credits or readme. **Flag: treat as proprietary and personal-use only.** These are game assets from a commercial title. Do not ship them in a public or sold build. Confirm with the owner before using.

## 4. PBR materials (ground, road, metal, rubber)

These are texture sets, each a zip with `_2K-JPG` or `_1K-JPG` in the name. None has a credits file. Contents not opened.

- Ground037, Ground054, Ground062L, Ground068, Ground082S (2K JPG, 32–38 MB each)
- Road012A, Road012B, Road013A (2K JPG, 33–34 MB each)
- Concrete046 (2K JPG, 23 MB)
- Metal055A (2K JPG, 14 MB)
- Rubber004 (1K JPG, 8 MB)

**Flag:** the naming style matches ambientCG-style sets, which are usually CC0. This is a guess from the name only. **Confirm the source and licence before shipping.**

## 5. HDRIs (EXR)

- `kloofendal_48d_partly_cloudy_puresky_2k.exr` (20 MB)
- `mud_road_puresky_2k.exr` (19 MB)
- `overcast_soil_puresky_2k.exr` (18 MB)

Each has "puresky" and "2k" in the name, which matches the Poly Haven naming pattern. Poly Haven content is usually CC0. **Guess from naming. No readme present. Confirm the licence before shipping.**

## 6. Flags summary

1. **RealRacing3_Tracks/**: no licence, appears to be game-extracted. Personal use only until confirmed.
2. **karting-club-lider**: CC BY-NC. Blocks commercial use.
3. **drift-race-track-free**: CC BY-ND. No modification allowed.
4. **city-speedway-v2**: credits file empty.
5. **No credits file** for: the-landscape-is-a-forest, city-at-night-low-poly, street-city-buildings-8, concrete_road_barrier, modular_chainlink_fence, and all PBR and HDRI sets.
6. **2013 F1 pack**: about 402k triangles. Needs LOD or decimation before real-time use.
