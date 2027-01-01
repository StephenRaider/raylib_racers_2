# Optimisation ledger
Pixel 8a (Tensor G3, Mali-G715), medium graphics, uncapped, ten-scene benchmark (`--benchmark 12`) or `--compare 3`. Targets (owner, 2027-01-01): 50-60 FPS in the
clear, 30-60 in rain, at night and in the heaviest scenes, never under 30; then looks go before speed. Baseline build: f9e6d8f; roll back with git.

FPS by build (temperatures differ, so small differences mean nothing):

| Scene | f9e6d8f | 2badfcd | c3aef46 | 9691a40 (held at 60) | e5eb831 | e5eb831, slowest 1% |
|---|---|---|---|---|---|---|
| Clear day | 43.0 | 41.2 | 56.1 | 58.3 | 81.7 | 44.3 |
| Partly cloudy | 39.5 | 40.9 | 45.0 | 56.8 | 80.1 | 47.2 |
| Overcast | 38.4 | 42.1 | 42.5 | 57.4 | 64.3 | 44.0 |
| Damp | 19.6 | 35.0 | 37.1 | 53.0 | 60.0 | 40.6 |
| Rain | 15.9 | 33.5 | 33.2 | 51.3 | 69.6 | 42.4 |
| Heavy rain | 12.4 | 33.5 | 41.1 | 50.7 | 65.4 | 43.4 |
| Clear dusk | 14.8 | 36.5 | 37.6 | 53.2 | 71.2 | 43.5 |
| Rain, dusk | 12.9 | 32.8 | 33.8 | 47.4 | 59.8 | 35.7 |
| Clear night | 18.6 | 35.8 | 39.3 | 52.3 | 69.0 | 47.4 |
| Heavy rain, night | 16.2 | 33.0 | 34.9 | 47.4 | 50.3 | 37.7 |

| What | Bottleneck | Measured | Looks | Decision |
|---|---|---|---|---|
| Cheaper wet road, spray, floodlights, 4-tap car shadow (651a626) | pixels in wet and dark scenes | with 2badfcd: wet and dark scenes 1.8 to 2.7 times as fast (phone also cooler) | near identical | kept |
| Picture 65%, edge-directed upscaler (2badfcd) | pixels | upscaler costs 1.2 ms over a plain stretch | crisper edges | kept |
| 32-bit light, R11F_G11F_B10F (2badfcd) | bandwidth | 0.7 ms slower than RGBA16F (noise is about as large) | same | measure again |
| Levels of detail for trees, land, buildings (c3aef46) | triangles: 1.63 M to 0.61 M a frame | clear day 41 to 56 FPS | trees were blotchy near the road, redrawn in e5eb831 | kept, revised |
| Track map as one ribbon (9691a40) | 2300 draw calls a frame, not counted by --prof | every scene faster by 2 to 18 FPS, most in wet scenes; the benchmark was held at 60 | same | kept |
| MSAA off | tile work | 2.4 to 3.3 ms | shimmer | rejected for now: looks first |
| Motion blur off | - | nothing | - | rejected |
| Together in e5eb831, measured as one build: | | 14.65 to 12.97 ms in the comparison scene | | |
| - shadow, blending and rain passes: no blending for solid things, one far shadow map for the whole circuit, near shadow every second frame, rain in one pass | pixels, triangles | part of the above | same | kept |
| - near trees fuller, 24-byte instances gathered only when needed | vertex data, processor | part of the above (trees 5.6 to 3.6 ms) | better | kept |
| - a shader per kind of material, half precision (D_GGX from Filament, Apache 2.0, see CREDITS.md) | pixels | part of the above | same | kept |
| - ASTC textures | bandwidth, memory | memory 1.2 GB to 0.78 GB | same | kept |
| - window without its own MSAA, soft edges drawn on the HUD | tile work | part of the above | same | kept |
| Smaller picture (3/4 of its size) | pixels | only 0.8 to 1.0 ms | softer | only when it helps: the governor goes back up when two steps gain under 3% |
| Skipping what hills hide, worked out beforehand (dff425f) | triangles: 25% fewer a frame, 224 to 163 scene draw calls | to be measured | no pixel differs (19.9 M compared) | kept |
| Exhaust echo on half the spectrum (a7778fd) | the sound thread was 21% of processor samples | desktop: 1620 to 561 ms for 20 s of sound (1 s response), 660 to 452 (0.36 s) | sound differs by 0.00001 | kept |
| Several draws in one call (EXT_multi_draw_arrays) | draw calls | the phone does not have it | - | not possible |
