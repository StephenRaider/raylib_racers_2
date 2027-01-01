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
Measured (Pixel 8a, MEDIUM, 40.6 C, `docs/lab/presets/dust.csv`): the old dust cost 18.3 ms of a 39.5 ms frame, the new 1.2 ms of 22.7 ms.

## LOW, MEDIUM and HIGH compared (2027-01-02, Pixel 8a)

Investigation only, no level changed. Report: https://claude.ai/artifact/QWy6otKVr3vvJawAJKPaZy. Raw and pictures: `docs/lab/presets`.
In one run on MEDIUM (36-37 C), day / rain night / forest: LOW's settings 8.3 / 15.7 / 10.9 ms, MEDIUM 11.1 / 20.4 / 14.5, most of HIGH's 22.4 / 43.9 / 28.1.
The table below compares rows, not levels: LOW ran at 41 C, MEDIUM at 37, HIGH at 40. Times in ms, one round, car standing.

| Scene | Level | Picture | Median ms | Mean ms | FPS (mean) | p95 ms | p99 ms | Main thread CPU ms | Draws scene+shadow+other | Thousand triangles | Battery C | Heat |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| day | LOW | 1440x648 | 14.7 | 15.3 | 65 | 18.1 | 20.5 | 9.8 | 87+16+0 | 505 | 40.7 | 3-3 |
| day | LOW (65%) | 1560x702 | 16.4 | 16.7 | 60 | 19.3 | 21.7 | 10.9 | 87+16+0 | 505 | 40.7 | 3-3 |
| day | LOW (90%) | 2160x972 | 23.0 | 23.3 | 43 | 26.0 | 27.7 | 13.2 | 87+16+0 | 505 | 40.7 | 3-3 |
| day | MEDIUM | 1560x702 | 11.0 | 11.2 | 89 | 14.0 | 15.9 | 8.0 | 89+16+0 | 606 | 36.7 | 1-1 |
| day | MEDIUM (90%) | 2160x972 | 16.4 | 16.3 | 61 | 17.8 | 19.1 | 10.4 | 89+16+0 | 606 | 36.7 | 1-1 |
| day | HIGH | 2160x972 | 33.2 | 34.2 | 29 | 37.0 | 38.1 | 15.4 | 89+16+0 | 631 | 40.0 | 3-3 |
| day | HIGH (65%) | 1560x702 | 23.6 | 23.8 | 42 | 28.0 | 32.2 | 13.5 | 89+16+0 | 631 | 40.0 | 3-3 |
| overcast | LOW | 1440x648 | 16.9 | 17.3 | 58 | 21.2 | 23.9 | 11.3 | 87+15+0 | 500 | 40.7 | 3-3 |
| overcast | LOW (65%) | 1560x702 | 17.9 | 18.7 | 53 | 22.6 | 23.6 | 11.8 | 87+16+0 | 500 | 40.7 | 3-3 |
| overcast | LOW (90%) | 2160x972 | 25.2 | 25.7 | 39 | 29.4 | 30.1 | 13.8 | 87+16+0 | 500 | 40.7 | 3-3 |
| overcast | MEDIUM | 1560x702 | 12.8 | 12.4 | 81 | 14.4 | 16.5 | 8.8 | 89+16+0 | 601 | 36.4 | 1-1 |
| overcast | MEDIUM (90%) | 2160x972 | 17.5 | 17.5 | 57 | 18.6 | 20.5 | 11.6 | 89+15+0 | 601 | 36.5 | 1-1 |
| overcast | HIGH | 2160x972 | 47.5 | 46.9 | 21 | 51.7 | 52.5 | 23.9 | 89+16+0 | 626 | 40.0 | 3-3 |
| overcast | HIGH (65%) | 1560x702 | 30.3 | 31.1 | 32 | 36.4 | 36.7 | 16.0 | 89+16+0 | 627 | 40.0 | 3-3 |
| dusk | LOW | 1440x648 | 20.5 | 20.5 | 49 | 24.6 | 26.7 | 13.5 | 91+17+0 | 516 | 40.7 | 3-3 |
| dusk | LOW (65%) | 1560x702 | 21.9 | 22.0 | 45 | 25.4 | 26.4 | 12.9 | 91+16+0 | 516 | 40.7 | 3-3 |
| dusk | LOW (90%) | 2160x972 | 29.6 | 30.2 | 33 | 33.5 | 37.6 | 16.0 | 91+16+0 | 516 | 40.7 | 3-3 |
| dusk | MEDIUM | 1560x702 | 13.3 | 13.7 | 73 | 14.9 | 16.2 | 9.9 | 93+16+0 | 619 | 36.4 | 1-1 |
| dusk | MEDIUM (90%) | 2160x972 | 19.6 | 19.7 | 51 | 21.2 | 23.6 | 12.2 | 93+16+0 | 619 | 36.4 | 1-1 |
| dusk | HIGH | 2160x972 | 44.9 | 46.4 | 22 | 49.6 | 51.6 | 24.1 | 93+17+0 | 645 | 39.7 | 3-3 |
| dusk | HIGH (65%) | 1560x702 | 30.7 | 30.8 | 32 | 34.3 | 35.1 | 16.9 | 93+17+0 | 645 | 39.6 | 3-3 |
| night | LOW | 1440x648 | 20.7 | 20.7 | 48 | 23.6 | 25.3 | 12.5 | 91+9+0 | 490 | 40.8 | 3-3 |
| night | LOW (65%) | 1560x702 | 21.9 | 21.9 | 46 | 24.8 | 25.0 | 13.1 | 91+9+0 | 490 | 40.8 | 3-3 |
| night | LOW (90%) | 2160x972 | 30.5 | 30.7 | 33 | 33.6 | 34.2 | 15.1 | 91+9+0 | 490 | 40.8 | 3-3 |
| night | MEDIUM | 1560x702 | 15.5 | 15.4 | 65 | 16.7 | 20.7 | 9.4 | 93+9+0 | 593 | 36.4 | 1-1 |
| night | MEDIUM (90%) | 2160x972 | 22.3 | 22.4 | 45 | 23.8 | 24.1 | 13.6 | 93+9+0 | 593 | 36.4 | 1-1 |
| night | HIGH | 2160x972 | 49.9 | 50.4 | 20 | 53.8 | 54.2 | 25.9 | 93+9+0 | 618 | 39.6 | 3-3 |
| night | HIGH (65%) | 1560x702 | 28.7 | 29.2 | 34 | 33.0 | 33.7 | 15.7 | 93+9+0 | 618 | 39.6 | 3-3 |
| rain_day | LOW | 1440x648 | 24.7 | 24.4 | 41 | 25.6 | 26.1 | 14.4 | 86+15+0 | 499 | 40.9 | 3-3 |
| rain_day | LOW (65%) | 1560x702 | 26.4 | 25.8 | 39 | 27.2 | 27.7 | 15.0 | 86+15+0 | 499 | 40.9 | 3-3 |
| rain_day | LOW (90%) | 2160x972 | 35.2 | 35.2 | 28 | 37.6 | 39.0 | 17.4 | 86+15+0 | 499 | 40.9 | 3-3 |
| rain_day | MEDIUM | 1560x702 | 19.2 | 19.1 | 52 | 20.4 | 23.1 | 12.5 | 89+16+0 | 599 | 36.4 | 2-2 |
| rain_day | MEDIUM (90%) | 2160x972 | 27.6 | 27.6 | 36 | 28.7 | 31.2 | 15.2 | 89+16+0 | 599 | 36.4 | 2-2 |
| rain_day | HIGH | 2160x972 | 58.3 | 59.8 | 17 | 64.5 | 65.7 | 26.2 | 89+16+0 | 625 | 39.6 | 3-3 |
| rain_day | HIGH (65%) | 1560x702 | 38.6 | 38.6 | 26 | 42.3 | 43.4 | 17.0 | 89+16+0 | 625 | 39.6 | 3-3 |
| rain_night | LOW | 1440x648 | 23.7 | 23.9 | 42 | 24.9 | 25.5 | 15.3 | 90+9+0 | 489 | 40.9 | 3-3 |
| rain_night | LOW (65%) | 1560x702 | 25.3 | 24.9 | 40 | 27.0 | 27.7 | 14.8 | 90+9+0 | 489 | 40.9 | 3-3 |
| rain_night | LOW (90%) | 2160x972 | 33.5 | 33.6 | 30 | 35.6 | 36.2 | 16.6 | 90+9+0 | 489 | 40.9 | 3-3 |
| rain_night | MEDIUM | 1560x702 | 20.3 | 20.4 | 49 | 21.0 | 21.4 | 13.6 | 93+9+0 | 591 | 36.4 | 2-2 |
| rain_night | MEDIUM (90%) | 2160x972 | 29.6 | 29.6 | 34 | 30.5 | 31.0 | 14.7 | 93+9+0 | 591 | 36.4 | 2-2 |
| rain_night | HIGH | 2160x972 | 70.2 | 69.9 | 14 | 72.4 | 72.4 | 34.6 | 93+9+0 | 617 | 39.8 | 3-3 |
| rain_night | HIGH (65%) | 1560x702 | 41.1 | 41.1 | 24 | 42.7 | 42.9 | 22.1 | 93+9+0 | 617 | 39.8 | 3-3 |
| forest_day | LOW | 1440x648 | 16.0 | 15.4 | 65 | 17.2 | 20.1 | 10.0 | 75+17+0 | 296 | 40.9 | 3-3 |
| forest_day | LOW (65%) | 1560x702 | 17.1 | 16.9 | 59 | 18.2 | 18.9 | 11.1 | 75+17+0 | 296 | 40.9 | 3-3 |
| forest_day | LOW (90%) | 2160x972 | 19.8 | 19.9 | 50 | 22.1 | 25.8 | 12.0 | 75+17+0 | 296 | 40.9 | 3-3 |
| forest_day | MEDIUM | 1560x702 | 13.4 | 13.4 | 75 | 15.0 | 16.8 | 9.1 | 82+16+0 | 405 | 36.4 | 2-2 |
| forest_day | MEDIUM (90%) | 2160x972 | 17.4 | 17.5 | 57 | 18.5 | 21.7 | 11.1 | 82+16+0 | 406 | 36.4 | 2-2 |
| forest_day | HIGH | 2160x972 | 33.0 | 33.4 | 30 | 36.9 | 37.5 | 17.7 | 82+16+0 | 427 | 39.8 | 3-3 |
| forest_day | HIGH (65%) | 1560x702 | 24.3 | 24.2 | 41 | 27.8 | 31.7 | 14.1 | 82+16+0 | 427 | 39.8 | 3-3 |
| start_day | LOW | 1440x648 | 16.8 | 16.2 | 62 | 19.9 | 21.8 | 10.3 | 63+20+0 | 274 | 40.9 | 3-3 |
| start_day | LOW (65%) | 1560x702 | 17.6 | 17.1 | 58 | 20.0 | 22.4 | 10.7 | 63+20+0 | 274 | 40.9 | 3-3 |
| start_day | LOW (90%) | 2160x972 | 21.4 | 21.2 | 47 | 23.5 | 23.9 | 12.3 | 63+19+0 | 274 | 40.9 | 3-3 |
| start_day | MEDIUM | 1560x702 | 10.7 | 10.6 | 95 | 11.8 | 12.9 | 8.0 | 71+20+0 | 306 | 36.4 | 2-2 |
| start_day | MEDIUM (90%) | 2160x972 | 13.6 | 13.6 | 73 | 15.3 | 17.0 | 9.2 | 71+20+0 | 306 | 36.4 | 2-2 |
| start_day | HIGH | 2160x972 | 29.5 | 29.0 | 35 | 30.0 | 30.8 | 15.0 | 71+20+0 | 308 | 39.8 | 3-3 |
| start_day | HIGH (65%) | 1560x702 | 21.2 | 20.9 | 48 | 22.6 | 24.7 | 12.6 | 71+20+0 | 307 | 39.8 | 3-3 |
| tcam_day | LOW | 1440x648 | 16.5 | 16.7 | 60 | 20.0 | 21.3 | 9.5 | 87+23+0 | 543 | 40.9 | 3-3 |
| tcam_day | LOW (65%) | 1560x702 | 18.5 | 18.6 | 54 | 21.5 | 23.1 | 10.2 | 87+23+0 | 543 | 40.9 | 3-3 |
| tcam_day | LOW (90%) | 2160x972 | 24.0 | 24.7 | 40 | 29.3 | 29.7 | 13.2 | 87+23+0 | 543 | 40.9 | 3-3 |
| tcam_day | MEDIUM | 1560x702 | 15.6 | 16.0 | 62 | 18.2 | 19.0 | 10.5 | 89+23+0 | 652 | 36.4 | 2-2 |
| tcam_day | MEDIUM (90%) | 2160x972 | 21.7 | 21.9 | 46 | 23.5 | 24.4 | 13.2 | 89+23+0 | 652 | 36.4 | 2-2 |
| tcam_day | HIGH | 2160x972 | 39.9 | 40.3 | 25 | 45.2 | 46.3 | 25.0 | 89+23+0 | 679 | 39.8 | 3-3 |
| tcam_day | HIGH (65%) | 1560x702 | 26.4 | 27.4 | 37 | 33.1 | 33.8 | 15.4 | 89+23+0 | 679 | 39.8 | 3-3 |
| nose_day | LOW | 1440x648 | 15.6 | 16.4 | 61 | 22.5 | 26.4 | 11.0 | 87+23+0 | 546 | 40.9 | 3-3 |
| nose_day | LOW (65%) | 1560x702 | 17.2 | 17.7 | 57 | 20.6 | 26.6 | 11.9 | 87+23+0 | 546 | 40.9 | 3-3 |
| nose_day | LOW (90%) | 2160x972 | 23.9 | 24.7 | 40 | 28.6 | 33.9 | 13.5 | 87+23+0 | 546 | 40.9 | 3-3 |
| nose_day | MEDIUM | 1560x702 | 14.3 | 14.7 | 68 | 16.9 | 19.2 | 9.9 | 89+23+0 | 657 | 36.4 | 2-2 |
| nose_day | MEDIUM (90%) | 2160x972 | 19.9 | 20.4 | 49 | 22.3 | 22.6 | 12.7 | 89+23+0 | 657 | 36.4 | 2-2 |
| nose_day | HIGH | 2160x972 | 40.5 | 40.4 | 25 | 46.0 | 49.0 | 16.9 | 89+23+0 | 685 | 40.8 | 3-3 |
| nose_day | HIGH (65%) | 1560x702 | 25.5 | 26.3 | 38 | 30.0 | 32.6 | 13.6 | 89+23+0 | 685 | 40.8 | 3-3 |
| cars22_day | LOW | 1440x648 | 22.4 | 23.1 | 43 | 27.5 | 29.7 | 16.3 | 561+211+0 | 2338 | 40.9 | 3-3 |
| cars22_day | LOW (65%) | 1560x702 | 24.2 | 25.0 | 40 | 28.8 | 35.2 | 17.4 | 561+211+0 | 2338 | 40.9 | 3-3 |
| cars22_day | LOW (90%) | 2160x972 | 41.9 | 42.5 | 24 | 46.7 | 49.8 | 23.9 | 567+211+0 | 2374 | 40.9 | 3-3 |
| cars22_day | MEDIUM | 1560x702 | 23.5 | 23.5 | 43 | 25.8 | 26.3 | 14.7 | 563+211+0 | 2439 | 36.7 | 2-2 |
| cars22_day | MEDIUM (90%) | 2160x972 | 34.5 | 40.0 | 25 | 36.3 | 193.3 | 16.7 | 569+211+0 | 2476 | 37.0 | 2-2 |
| cars22_day | HIGH | 2160x972 | 62.6 | 62.0 | 16 | 70.8 | 70.8 | 25.8 | 569+211+0 | 2501 | 40.2 | 3-3 |
| cars22_day | HIGH (65%) | 1560x702 | 38.1 | 39.2 | 26 | 44.2 | 48.3 | 23.4 | 563+211+0 | 2464 | 40.2 | 3-3 |
| cars22_rain_night | LOW | 1440x648 | 39.6 | 40.2 | 25 | 46.1 | 48.0 | 26.5 | 585+198+0 | 2303 | 40.9 | 3-3 |
| cars22_rain_night | LOW (65%) | 1560x702 | 42.9 | 43.7 | 23 | 49.1 | 50.1 | 25.8 | 585+198+0 | 2303 | 40.9 | 3-3 |
| cars22_rain_night | LOW (90%) | 2160x972 | 63.6 | 64.0 | 16 | 67.6 | 67.6 | 28.3 | 591+198+0 | 2340 | 40.9 | 3-3 |
| cars22_rain_night | MEDIUM | 1560x702 | 44.3 | 45.2 | 22 | 49.2 | 51.4 | 25.8 | 588+198+0 | 2405 | 37.5 | 3-3 |
| cars22_rain_night | MEDIUM (90%) | 2160x972 | 66.4 | 66.5 | 15 | 68.7 | 68.7 | 28.6 | 594+198+0 | 2442 | 37.5 | 3-3 |
| cars22_rain_night | HIGH | 2160x972 | 127.2 | 126.7 | 8 | 131.1 | 131.1 | 44.3 | 594+198+0 | 2468 | 40.2 | 3-3 |
| cars22_rain_night | HIGH (65%) | 1560x702 | 68.6 | 69.2 | 14 | 76.9 | 76.9 | 31.2 | 588+198+0 | 2431 | 40.2 | 3-3 |

On LOW itself (`steps_low.csv`, hot phone, share of the frame, day / forest / rain night): edge smoothing off saves 31 / 19 / 38 %, mipmaps on 9 / 28 / 18 % (only 7 % on MEDIUM, reason unknown), 4x instead of 2x nothing.
The "all of ..." and "most of ..." test names contain a comma: read these files with `tools/lab_report.py`, not a plain CSV reader.
