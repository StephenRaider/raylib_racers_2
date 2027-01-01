# Optimisation ledger
Pixel 8a (Tensor G3, Mali-G715), medium graphics, uncapped, ten-scene benchmark (`--benchmark 12`) or `--compare 3`. Targets (owner, 2027-01-01): 50-60 FPS in the
clear, 30-60 in rain, at night and in the heaviest scenes, never under 30; then looks go before speed. Baseline build: f9e6d8f; roll back with git.

FPS by build (temperatures differ, so small differences mean nothing):

| Scene | f9e6d8f | 2badfcd | c3aef46 | 9691a40 (held at 60) | e5eb831 | e5eb831, slowest 1% | dff425f | 9e1d427 (hotter: 34 to 36 C) |
|---|---|---|---|---|---|---|---|---|
| Clear day | 43.0 | 41.2 | 56.1 | 58.3 | 81.7 | 44.3 | 85.0 | 75.8 |
| Partly cloudy | 39.5 | 40.9 | 45.0 | 56.8 | 80.1 | 47.2 | 82.9 | 83.7 |
| Overcast | 38.4 | 42.1 | 42.5 | 57.4 | 64.3 | 44.0 | 74.1 | 86.8 |
| Damp | 19.6 | 35.0 | 37.1 | 53.0 | 60.0 | 40.6 | 48.9 | 54.6 |
| Rain | 15.9 | 33.5 | 33.2 | 51.3 | 69.6 | 42.4 | 52.0 | 58.2 |
| Heavy rain | 12.4 | 33.5 | 41.1 | 50.7 | 65.4 | 43.4 | 53.5 | 65.7 |
| Clear dusk | 14.8 | 36.5 | 37.6 | 53.2 | 71.2 | 43.5 | 61.0 | 65.6 |
| Rain, dusk | 12.9 | 32.8 | 33.8 | 47.4 | 59.8 | 35.7 | 65.8 | 51.1 |
| Clear night | 18.6 | 35.8 | 39.3 | 52.3 | 69.0 | 47.4 | 73.3 | 50.1 |
| Heavy rain, night | 16.2 | 33.0 | 34.9 | 47.4 | 50.3 | 37.7 | 57.2 | 47.4 |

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
| Skipping what hills hide, worked out beforehand (dff425f) | triangles: 25% fewer a frame, 224 to 163 scene draw calls | 13.35 ms with, 13.51 without, noise 0.66: no gain shown in that scene | no pixel differs (19.9 M compared) | kept: less work, same picture |
| Exhaust echo on half the spectrum (a7778fd) | the sound thread was 21% of processor samples | desktop: 1620 to 561 ms for 20 s of sound (1 s response), 660 to 452 (0.36 s) | sound differs by 0.00001 | kept |
| Several draws in one call (EXT_multi_draw_arrays) | draw calls | the phone does not have it | - | not possible |
| Performance hints, APerformanceHint (dff425f, `--hint 1`) | main thread woken or clocked too late | 60 s of capped play: 84.9% of frames on time without, 98.5% with; p95 33.5 to 16.9 ms (one run each). On 9e1d427 two runs with and two without: 99.2 to 99.8% on time either way, so the first difference was not the hints, or no longer matters | same | on, no claim |
| A buffer for each small batch, HUD circles with fewer corners (3982946) | some 15 batches a frame written over the same buffer; 26,000 to 15,000 HUD corners a frame | display 1.3 to 1.7 ms before, 0 ms within the noise (0.5 ms) after; on-time frames 84.9 to 99.4% without hints. The buffers were not in that build (raylib's config.h overruled the setting; mended after) | same | kept |
| 40 FPS on a 120 Hz screen when hot, 30 only after that (9e1d427) | heat | to be measured | smoother than 30 | to be measured |

## Twenty minutes
dff425f, without hints, on USB power (charging, which warms it): 57.7 FPS in the first third, 37.1 in the last, slowest half minute 29.9; battery 35.8 to 41.1 C. Android's
thermal status reached 3 after 13 minutes; the governor then aimed at 30 and swung between 30 and 60, which 9e1d427 is to cure.

9e1d427, hints on, USB power: 18.5 minutes before the cable was pulled, only the last minutes of the log kept: 57 to 60 FPS until status 3 (after 11.4 minutes), then 30, and 60 again after
some minutes of cooling; never under 29.9. It never aimed at 40: what the screen can do was asked before the first refresh had been measured (mended after). The graphics chip's clock falls
from 850 to 376 MHz at status 3.

Its own file, read later, has the whole run: 59.7 to 59.9 FPS for 8.4 minutes, 46 to 55 in the rain up to minute 10.7, 30 from minute 11.2, 48 to 60 between minutes 14.7 and 16.3, then 30.

527a907, cool phone (29.4 to 30.0 C, status 0), 6 s a scene, in the order of the table: 84.6 84.5 93.0 69.5 63.1 74.8 67.9 57.8 71.6 64.7 FPS. The sound started at the first try, so the
retry has only been tried on the desktop, with a made-up device that fails.

## Version 0.6 (20d8d76), and friends' phones
Pixel 8a, medium, picture 50% (1200 x 540, not the 65% above, so not to be compared with the table), status 1, 36.4 to 38.0 C, in the order of the table:
134 125 116 86 81 85 93 73 83 87 FPS, slowest 1% 81 71 69 56 56 55 63 50 58 60.

Nothing Phone (1) (Adreno 642L), 0.5.2 or older, medium, 65%: 26 26 26 17 17 18 18 15 18 16. Galaxy A23 5G (Adreno 619), 0.3, low, 50%: 14 14 14 6 6 7 7 6 6 6.
Report: https://claude.ai/artifact/Kjz3UzFP5RvMUNzWjSwf87

## What each part costs (the lab, 2027-01-01, Pixel 8a, MEDIUM, 65% picture)
Diagnosis only, nothing changed. Report: https://claude.ai/artifact/QomiAr5VbKkfvdon233Wpq. Raw: `docs/lab/main.csv` (1,161 turns, 5 weathers), `docs/lab/sections.csv` (690 turns, 18 places), `docs/lab/full_cool.csv` (cool phone, cut short). `python3 tools/lab_report.py FILE` sums up.
Two rounds each; "as it is" itself varies by about 5 %, so less than 6 % is not proven. Share of the frame saved (day / overcast / rain day / night / rain night):
edge smoothing 27 / 26 / 28 / 29 / 31 (elsewhere on the track 14-39), 2x costs the same as 4x; all lighting 22 / 26 / 44 / 41 / 48; all shadows 22 / 17 / 25 / 18 / 20 (reading 11-15, drawing 1-9); trees 33 / 28 (forest: none);
sky light with reflections 14 / - / 26 / 23 / 30; wet road 10 by day, 17 at night; lamps 17 dry, 11 wet; plain road and land 15; mipmaps on 7 (the tarmac loses its grain); after-effects 8-14; 22 cars 12-16, their shadow maps 0-5, contact shadows 8-13.
Picture 100 % costs +63 (day) to +77 % (rain night); at 5 % the frame is 6.5-8.3 ms (processor). Hot (41 C) the same view is about 45 % slower than at 37 C.

## Dust off the track (2027-01-01)

Reported by the owner on the Pixel 8a with 0.6: the frame rate collapses as soon as the car raises dust. Found in the code:
up to 700 puffs, two per wheel and *frame*, each drawn with the full lit road shader, at full size, multisampled, over one
another. Now they are soft clouds like the spray (half size on MEDIUM and LOW, at most 3 screens of them), one per wheel every
0.04 s, and a locked wheel on grass or gravel makes no tyre smoke on top. Also fixed: above 25 m of height the "has the car
jumped" check always said yes, so there was no dust and no skid mark at all there.

Compare with `--set dust=1` (every wheel raises dust all the time) and `--set dust=1 --set dustcheap=0` (the old way).
Measured on a phone: not yet.
