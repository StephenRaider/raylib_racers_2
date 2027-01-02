> Condensed copy of a private claude.ai report ("Raylib Racers GO performance report", 2027-01-01, version 0.6). Charts not included. Hand-written from the report.

# Performance report (0.6, Pixel 8a)

0.6 averages **96 FPS on the Pixel 8a, MEDIUM, 50% picture**; slowest scene (rain, dusk) averages 73 FPS; the slowest 1% of frames stayed at 50 FPS or more. Target (50-60 clear, 30-60 wet/dark, never under 30) met in short runs. Biggest cost: wet road, spray, floodlights (wet/dark scenes take 1.4-1.8x a clear day: rain adds ~5 ms to a 7.5 ms clear frame, night ~4.5 ms). Biggest limit: heat (after ~11 min on USB power an earlier build fell to 30 FPS; GPU clock 850 to 376 MHz). Weakest: slow phones.

## Devices (different versions/levels/picture sizes: shows how far apart, not a ranking)
| Phone | GPU | Version | Level, picture | Average | Clear day | Slowest | Verdict |
|---|---|---|---|---|---|---|---|
| Pixel 8a | Mali-G715 | 0.6 | MEDIUM, 50% | 96 | 134 | 73 (rain, dusk) | meets every target |
| Nothing Phone (1) | Adreno 642L | 0.5.2 or older | MEDIUM, 65% | 20 | 26 | 15 (rain, dusk) | too slow on MEDIUM; LOW not tried |
| Galaxy A23 5G | Adreno 619 | 0.3 | LOW, 50% | 8 | 14 | 6 (rain, night) | too weak, not targeted |
| Galaxy S23 Ultra | Adreno 740 | 0.3 | | no valid result | | | benchmark picture broken, fixed 0.3.1, not retested |
3DMark Wild Life Extreme: Pixel 8a 2,466; Nothing Phone (1) 692; S23 Ultra 3,645.

## Early single-setting tests (31 Dec, clear day, 23.2 ms = 43 FPS with everything on)
No edge smoothing 19.9 ms (saves 3.3); picture a quarter smaller 21.0 (2.2); simpler trees/ground close 21.2 (2.0); plain instead of sharp upscaling 22.1 (1.1); no motion blur 23.3 (none); 2x instead of 4x smoothing 23.6 (none). Driving display and buttons 1.3-1.7 ms then unmeasurable after rework; hidden-behind-hills culling removed 25% of triangles, no measurable time.
0.6 frame times: clear day 7.5 ms, night 12.0, rain 12.3, rain dusk 13.7.

## Shadows today
Distant scenery: drawn once for the circuit and reused; nearby: every 2nd frame or less; soft shadow under the car by formula; car's own sun shadow every frame; scenery under floodlights: not drawn (only cars cast shadows at night). Unbuilt ideas: stored car shadows per era; stored night lighting per track section; baked bounce light (look only).

## Achieved: 23 to 73 FPS average (about 3x); wet/dark scenes 3.5-6x
Cheaper wet road/spray/floodlights/car shadow + 65% picture: wet/dark 1.8-2.7x; LOD for trees/land/buildings 1.63 to 0.61 M triangles, clear day 41 to 56 FPS; track map as one ribbon (2,300 pieces) +2-18 FPS; five improvements together 14.7 to 13.0 ms; ASTC textures memory 1.2 to 0.78 GB; lighter exhaust echo ~1/3 CPU time (PC).

## Optimisation list (358 techniques, research backlog, read from 0.6 code): 117 in, 51 partly, 142 not done, 48 not applicable yet (no opponents). Excluding those 48: 38% done, 16% partial. 
Per area (in / partly / not done / n.a.): Geometry 13/2/10/1; Draw calls 5/4/5/1; Mobile GPUs 10/6/4/0; Lighting 6/2/9/1; Shadows 10/3/2/1; Reflections 5/1/9/1; Textures 7/5/10/0; Shaders 12/0/6/0; Post 8/3/4/1; Resolution & edges 4/3/6/0; Environment 10/2/7/0; Cars 1/1/8/5; Particles 7/1/7/0; CPU/threads 2/3/13/0; Memory 1/6/10/0; Physics 3/0/5/17; Racing AI 3/0/0/11; Loading 3/1/10/1; Audio 1/1/2/7; Android 6/4/7/1; Compiler 0/3/8/0.
Useful next (estimates): simpler cars at distance (each body ~35,000 triangles), saving compiled shaders, link-time optimisation, low-memory handling. The adaptive system reacts to frame time, heat and refresh rate (picture size, near detail, target FPS), not to free memory or car count. Open: battery drain, input delay, loading time.

## Not measured then
LOW on Nothing Phone (1) (decides support; aim steady 30); cost of 0.6's new cars and buildings (+10-15% at pits); each wet/night effect alone (later done in the cost report); 20 min of 0.6 on battery and USB; dust clouds off track (later fixed, see OPTIMISATION.md); HIGH on 0.6 (earlier build 33 FPS).
