# Weather and time-of-day presets

`rr_viewer2 --preset NAME`, or K in the viewer: it goes through the five looks (0 to 4), then the presets.
**Picture only.** A race with weather of its own (`--weather`) drives the picture itself, from the overcast preset through rain to heavy rain (at dusk and at night only the road, rain and spray change). Otherwise a preset changes nothing but the look: grip, tyres, lap times and what robots sense are the same in every preset.
The looks (`--look 0..4`) use the same shader programs as before and give the same picture (but for the fence order below, and the rectangular tarmac repairs, which are gone:
under a car one read as a broken shadow).

| Preset | What |
|---|---|
| `clear` | high sun, clear sky, crisp dark shadows, little haze |
| `partly_cloudy` | as look 4 |
| `overcast` | flat light |
| `damp` | wet road with a drier racing line, a little spray |
| `rain` | wet road, puddles, spray, light streaks, shorter view |
| `heavy_rain` | standing water, dense spray, a view of a few hundred metres |
| `dusk` | low warm sun (16 degrees), long shadows, lamps on |
| `night` | dark floodlit tarmac, darker on the racing line, lit stands and pit building, light strips on the roofs, warm lamps behind the barriers, black sky |

`assets/presets/tracks.json` can name the preset a track starts in when neither `--look` nor `--preset` is given:
`{"kuala_speedway": "night"}` (the track's name as in `assets/venues`). It ships empty, so the default picture is unchanged.

## The files

`assets/presets/<name>.json`; every key is optional. A new file is a new preset.

| Key | Meaning |
|---|---|
| `sky` | skies in `assets/sky`, the first one present is used |
| `sky_intensity`, `exposure`, `shadow_deepen` | sky light, camera, how much darker shade is under a sun |
| `sun.intensity` | times the sky's own sun; with `sun.color`, the irradiance itself |
| `sun.elevation`, `sun.azimuth` | degrees; azimuth from the middle of the sky picture. Only used with `sun.color` |
| `sun.disc` | draw the sun in the sky |
| `fog.density` (1/m), `fog.color`, `fog.mist` | colour: default the sky's horizon; mist 0..1 veils the sky itself |
| `grade.saturation` `grade.contrast` | the whole picture; 1 and 0 leave it alone |
| `grade.amount` `neutral` `vignette` `bloom` `bloom_threshold`, `blur.lens` `blur.haze` | post effects; blur in px at 1080 lines |
| `wet.wetness` `dry_line` `puddles` | 0..1 |
| `rain`, `spray` | 0..1: streaks and ripples; spray behind the cars |
| `lamps.key` | 1: the `sun` is the floodlights, follows the light map and only cars cast shadows (night). 0: a real sun (dusk) |
| `lamps.fill`, `lamps.power` | light from all masts together; strength of single lamps' glints and halos |

## How it works

- **Two sets of scene programs.** Rain and floodlight terms are inside `#ifdef WEATHER` in `gfx.cpp`; the second pair is compiled
  the first time a wet or lamp-lit preset is chosen. Dry daylight runs the plain pair.
  **After any change to the scene shader, start the viewer once with `--preset rain`.** If the second pair does not compile the
  viewer only prints `weather shader failed to compile: rain and floodlights are off` and draws night and rain with the plain pair.
  No test catches it, and it has happened: a merge renamed a uniform, and night looked like an underexposed day.
- **Ground map** (`atmosphere.cpp`, up to 2048 x 2048 RGBA, made on first use): floodlight level, racing line (least-curvature
  path), where water stands (low side of banked road, edges of flat road, dips), road height.
- **Wetness** works on the sampled surface, whatever it is: darker where porous, smoother, puddles from noise plus the map.
  On tarmac the film lies in streaks along the road and is thin in the two wheel tracks; that contrast is what reads as wet.
  Reflections: the prefiltered sky, a box per nearby car in its team colour, a GGX lobe for up to 24 lamps and rear lights (a rear light
  only when seen from behind). No SSR: an invented, uneven skyline darkens the low sky, real walls and trees are not mirrored.
- **Fog** in the weather programs is thin nearby and closes in with distance.
- **Spray**: streaky jets from every tyre, a plume that rises behind the car, and mist left hanging; at most 4200 balls of water.
  `kSoftFS` follows the view ray through each ball in three steps of a noise that hangs in the world, so neighbours join into
  one cloud with billows; `lightSpray()` works out how much sky and sun reaches each. At one sample a pixel after the MSAA
  resolve, at most 8 screens of overdraw, thinner near the lens, sparser beyond 350 m, none beyond 1.1 km. Tyre smoke is drawn the same way.
- **Falling rain** (`drawRain`): up to 2700 drops at real places in three depths before the camera, hidden by what stands in front,
  leaning with the camera's own speed. Not an overlay on the picture.
- **Floodlights**: the light map with a pool under each mast (`poolLight`), a fan of car shadows, a sheen of the lamps on dry road, one directional term with the cars' shadows, one fill term. A venue's own lamp posts
  (`poles`, kind 0) are lit; stretches more than 90 m from any get masts of six lamps every 45 m on alternate sides
  (109 at Monza, 145 at Spa, 115 at Sepang).
- **Fences** are drawn by `TrackScene::drawCutouts()` after the sky and the cars. Before, both painted over the mesh.

## Cost and known limits

RTX 3060 Laptop GPU, 1920 x 1080, 11 cars, look 4, 20 s, started at 60 C (2026-12-31, commit b4135df): average fps / 1% low
heavy rain at Spa from the follow camera 124 / 70, rain at Spa from the TV camera 144 / 79, night at Sepang 168 / 92, overcast at Spa 212 / 84.
On a hot, throttled laptop the build before it (more spray overdraw) ran at 55 to 67 fps in rain and at night, 1% low about 30.

Software GL, 640 x 360, Monza TV camera, GPU ms of the scene pass: look 4 278 and 396 (two runs), rain 408, heavy
rain 339, night 339 (and 1019 once, with another render running); spray and halos 4 to 5.
Software runs on a busy machine: relative only. 16 texture units in the weather programs, no
full-screen pass.

- Walls, trees and boards are not mirrored in the road. Clear, overcast, dusk and night need the skies named in the files; without
  them the next in the list is used.
- At dusk the road is brownish in the sun; where trees shade it, it is much darker.
- Seen from the front, dense spray hides the cars behind; the road's reflection of a car is a soft box, not its shape.
- The drying line is a computed least-curvature path, not where the cars actually drove.
