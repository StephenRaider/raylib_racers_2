> Condensed copy of a private claude.ai report ("Where the frame time goes on the Pixel 8a", 2027-01-01, version 0.6, MEDIUM, profiling build). Charts and pictures not included; raw data `mobile/docs/lab/main.csv`, `sections.csv`, `full_cool.csv`. Written by hand from the report: tables are complete, prose shortened.

# Where the frame time goes on the Pixel 8a (0.6, MEDIUM, 65% picture)

**Summary.** The graphics chip is the limit in every scene tested. 4x MSAA takes 27-31% of the frame in all five weathers at the main spot (14-39% elsewhere). Shadows about 20-25%. On a rainy night wet road + floodlights take about 26%. A full grid of 22 cars adds only 12-16% to drawing. Heat made the same view ~45% slower (12 ms at 37 C vs 17.6 ms median in the long run; 41.5 C, "severe" level on USB power).

Method: car frozen, same picture drawn again with one change; each turn compared with unchanged turns before and after; 1,851 timed turns in 23 scenes, two rounds each; unchanged pictures varied ~5%, so **treat anything under 6% as uncertain**. Nothing moved: physics, tree gathering, spray updates and stutter are not in these figures. The GPU pass timers overlap (Arm: rough guide only); all agree that drawing the 3D scene is >80% of the work and shadow-map drawing ~5% or less at the main spot. Pictures came from the desktop test computer with the same renderer.

## Four groups (share = how much faster the frame gets when only that is removed; they overlap)
| | Important to the look | Limited effect on the look |
|---|---|---|
| Expensive | Edge smoothing 27-31%; shadows 18-25%; sky light with reflections 14-30%; wet road 10-17%; floodlights 11-17%; road and land detail 15% (day); trees up to 33% depending on place | Lamp highlights beyond the two strongest up to 10%; dark patch under many cars 8-13%; ambient occlusion 8-10% if on (off on MEDIUM) |
| Inexpensive | Reflections alone 5-11%; bloom 4-5%; normal maps 4-7%; motion blur 2-5%; the car itself 2-8% | Signs, kerbs, small things, painted marks, skid marks, falling rain, spray, lamp halos, vignette: each too small to tell from noise |
("Important/limited" is the assistant's judgement from comparison pictures.)

## Lighting
- By day the lighting sums are cheap: removing all lighting saves 22%, removing only shadows also 22%.
- At night and in wet it is the sums: all lighting 41% (dry night) / 48% (rainy night) vs 18-20% for shadows alone.
- Floodlights on surfaces 17% dry night, 11% rain (upper bound of baking them). Lamps: MEDIUM looks at up to 6; 2 lamps saves 7-10%, 12+ costs 5-11% extra.
- Sky light is the largest night part: 23% dry, 30% rain (this switch also removes reflections and lamp fill).

## Shadows (share of frame)
| Removed | Dry day | Rainy day | Dry night | Rainy night |
|---|---|---|---|---|
| All shadows | 22% | 25% | 18% | 20% |
| Only reading the shadow maps | 11% | 15% | 12% | 12% |
| Only drawing the shadow maps | 7% | 9% | 1% | 3% |
| The car's shadow map | 5% | 8% | 7% | 10% |
Reading shadows per pixel costs more than drawing them. The car's shadow as full mesh / simpler copy / plain box: no difference above noise ("the shape of the car is not what costs"). Car map 512 vs 2048: no clear difference. 4096 scenery map costs 13% by day; 1024 saved 9% by day, nothing in rain (unproven).

## Scenery by day
| Removed | Saves | Triangles removed |
|---|---|---|
| Trees | 33% | 191,000 of 545,000 |
| Ground and far land | 21% | 133,000 |
| Stands and structures | 8% | 26,000 |
| Spectators | 5% (unsure) | 17,000 |
| Barriers and fences | 4% (unsure) | 18,000 |
| Buildings | 4% (unsure) | 2,000 |
Halving the distance where trees/details draw in full saves 10%; thinning far trees saves nothing.

## Textures
Plain road/land without layered detail saves 15%. Mipmaps on saves ~7% (tarmac loses its grain). Smooth filtering without mipmaps is 22% slower than today. Anisotropy 2x free on top of mipmaps; 8x uses up the gain. Half-size textures save 6%. After-effects together 8-14% (bloom 4-5% stands out).

## Picture size
Drawn at 65% of screen width and height and enlarged; above that cost climbs steeply. At a 5% picture the frame still takes 6.5-8.3 ms (CPU/object-count floor, >100 FPS).

## How parts combine
Edge smoothing multiplies everything (share stays 27-31% whether pixels are cheap or dear). Wet road 17% + floodlights 11% = 26%: simply additive. All weather code + edge smoothing = 55% of a rainy night frame. Built up from nothing by day: bare road and land 13%, all objects +21%, textures +11%, lighting +4%, shadows +12%, edge smoothing +26%, after-effects +14%.

## Places, cameras, more cars
22 cars are affordable to draw: 12% by day, 16% at night (objects 114 with 2 cars to 563; triangles 0.6 to 1.5 M). Stored cast shadows would gain 0-5% even with 22 cars; plain boxes in the shadow map gain nothing. The dark patch under cars (each pixel checks up to 12 cars) costs 8-13%. The CPU has more to do with many cars: even a tiny picture takes 11.8 ms with 11 cars in rain; opponents' driving/physics not measured.

| Place (warm phone) | Frame | Edge smoothing | Shadows | Trees |
|---|---|---|---|---|
| Climb, day | 21.2 ms | 19% | 24% | 31% |
| Forest, day | 20.9 | 19% | 23% | none |
| Fast bend, day | 19.2 | 18% | 25% | none |
| Chicane, day | 26.0 | 39% | 25% | 4% (unsure) |
| Start, night | 23.6 | 14% | 6% | 2% (unsure) |
| Forest, night | 25.6 | 27% | 15% | 5% (unsure) |
| T-cam, day | 22.6 | 23% | 26% | 13% |
| Nose camera, day | 21.0 | 23% | 26% | 29% |
| T-cam, rainy night | 28.0 | 24% | 10% | 13% |
Every place takes 19-28 ms: no single corner is the problem. Trees are not always expensive (in the forest removing them saved nothing: the land behind costs as much per pixel). Start line by day: rounds disagreed, unusable.

## Options listed then (none built at that time; "at most" = feature removed entirely)
| Option | At most | Look | Risk |
|---|---|---|---|
| A. Post filter instead of MSAA (FXAA/SMAA type) | 14-39% minus the filter's cost | slightly softer; wires/leaves may shimmer | Low |
| B. Same, spend gain on larger picture | none | ~80% instead of 65% at similar frame time (estimate) | Low |
| C. Simpler surfaces for land/trees away from the track | part of 15% | flatter meadows if not hidden | Medium |
| D. Floodlight stored by track section (owner's idea) | 11-17% at night | nearly same; wet-road highlights stay live | Medium: new data per track |
| E. Mipmaps, tarmac grain kept | 7% | less distant flicker | Low |
| F. Cheaper shadow reading | 11-15% | slightly harder edges or shorter range | Medium |
| G. Cheaper dark patch under cars | 8-13% with opponents | almost nothing | Low |
| H. Stored car shadows by era/sun direction (owner's idea) | 5-10% alone, 0-5% with opponents | less exact contact on roll/kerb | Medium |
Assistant's recommendation: A and B first (switch), then G and E, D if nights stay slow, drop H.

## What others do (public sources)
Arm: 4x MSAA typically 1-2% on its chips (measured ~28% here: tiny triangles and cut-out leaves work against it), [Arm multisampling](https://arm-software.github.io/vulkan-sdk/multisampling.html). Meta: 10-19% extra for 4x MSAA on Quest ([source](https://developers.meta.com/horizon/documentation/native/android/mobile-msaa-analysis/)). Google: baked lighting + simple fake shadows for moving objects ([source](https://developer.android.com/games/optimize/lighting-for-mobile-games-with-unity)); mipmaps, careful anisotropy ([source](https://developer.android.com/agi/sys-trace/texture-memory-bw)). Codemasters GRID Autosport tablets: live shadows for cars only, flat pictures for trees and crowds ([Intel article](https://intel.com/content/dam/develop/external/us/en/documents/codemasters-idz-grid-autosport-taking-the-pole-position.pdf)). Insomniac reused last frame's shadow map, ~70% of static objects not redrawn ([talk](https://advances.realtimerendering.com/s2012/insomniac/Acton-CSM_Scrolling(Siggraph2012).pdf)).

Not tested: texture formats other than ASTC; cool phone for every scene. Not in the game: headlights, lens drops, heat shimmer, live reflection cubemaps, cloud objects, grass geometry. Unproven explanation: small triangles and cut-out leaves make edge smoothing expensive (2x costs the same as 4x); turning off leaves' soft cut-out alone would test it.
