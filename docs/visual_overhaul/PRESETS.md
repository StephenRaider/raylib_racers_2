# Weather and time-of-day presets

`rr_viewer2 --preset NAME`, or K in the viewer: it goes through the five looks (0 to 4), then the presets.
**Picture only.** The simulation has no weather: grip, tyres, lap times and what robots sense are the same in every preset.
The looks (`--look 0..4`) use the same shader programs as before and give the same picture (but for the fence order below).

| Preset | What |
|---|---|
| `clear` | high sun, clear sky |
| `partly_cloudy` | as look 4 |
| `overcast` | flat light |
| `damp` | wet road with a drier racing line, a little spray |
| `rain` | wet road, puddles, spray, light streaks, shorter view |
| `heavy_rain` | standing water, dense spray, a view of a few hundred metres |
| `dusk` | low warm sun, cool sky, lamps on |
| `night` | floodlit road, dark beyond the barriers |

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
| `grade.amount` `neutral` `vignette` `bloom` `bloom_threshold`, `blur.lens` `blur.haze` | post effects; blur in px at 1080 lines |
| `wet.wetness` `dry_line` `puddles` | 0..1 |
| `rain`, `spray` | 0..1: streaks and ripples; spray behind the cars |
| `lamps.key` | 1: the `sun` is the floodlights, follows the light map and only cars cast shadows (night). 0: a real sun (dusk) |
| `lamps.fill`, `lamps.power` | light from all masts together; strength of single lamps' glints and halos |

## How it works

- **Two sets of scene programs.** Rain and floodlight terms are inside `#ifdef WEATHER` in `gfx.cpp`; the second pair is compiled
  the first time a wet or lamp-lit preset is chosen. Dry daylight runs the plain pair.
- **Ground map** (`atmosphere.cpp`, up to 2048 x 2048 RGBA, made on first use): floodlight level, racing line (least-curvature
  path), where water stands (low side of banked road, edges of flat road, dips), road height.
- **Wetness** works on the sampled surface, whatever it is: darker where porous, smoother, puddles from noise plus the map.
  Reflections: the prefiltered sky, a box per nearby car in its team colour, a GGX lobe for up to 24 lamps and rear lights. No SSR, so
  walls, trees and hoardings are not mirrored, only dimmed for.
- **Spray**: at most 1400 puffs, drawn after the MSAA resolve at one sample a pixel, at most 12 screens of overdraw, thinner near
  the lens, sparser beyond 350 m, none beyond 1.1 km.
- **Floodlights**: the light map, one directional term with the cars' shadows, one fill term. A venue's own lamp posts
  (`poles`, kind 0) are lit; stretches more than 90 m from any get masts of six lamps every 45 m on alternate sides.
- **Fences** are drawn by `TrackScene::drawCutouts()` after the sky and the cars. Before, both painted over the mesh.

## Cost and known limits

Software GL, 640 x 360, Monza TV camera, GPU ms of the scene pass: look 4 before 310, after 307 (no change); rain 430, heavy rain 366,
night 408; spray and halos 4 to 5. Single runs on a busy machine: relative only, **not measured on a real GPU**.

- Walls, trees and boards are not mirrored in the road. Clear, overcast, dusk and night need the skies named in the files; without
  them the next in the list is used.
- Night grass reads yellow-green, and at dusk the road is dark beside it.
- The drying line is a computed least-curvature path, not where the cars actually drove.
