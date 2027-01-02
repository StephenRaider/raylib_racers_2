> Exported copy of a private claude.ai report, written 2027-01-02. Pictures and charts are not included. Figures are as reported then; newer state: mobile/docs/OPTIMISATION_PROGRESS.md.

# LOW, MEDIUM and HIGH on the phone: what each costs and gives

2027-01-02 · owner · Raylib Racers GO 0.6, Pixel 8a

**MEDIUM is well balanced. HIGH takes about twice as long per frame for differences that are hard to see. LOW saves a quarter, but it still draws every pixel with MEDIUM’s full lighting.** Nothing has been changed in the game.

- **HIGH** spends most of its extra time on a larger picture (90% instead of 65%). Ambient occlusion and the 64-bit light target take another 15% of a HIGH frame by day and hardly show in the pictures.
- **LOW** uses the same scene shaders as MEDIUM. Two of its cuts, 2x edge smoothing and the smaller car shadow map, save next to nothing on the Pixel.
- **Best next steps:** make HIGH cheaper where nobody will notice, and give LOW mipmaps and simpler lighting of its own.
- **Limits:** one phone, a standing test car, two rounds or fewer. Moving gameplay and all Adreno phones are untested.

## The three levels compared

_[chart: steps_medium.csv, Pixel 8a, 2 January 2027. Each level's settings switched on inside MEDIUM. HIGH is without its full-size spray and its redrawn far shadows, so the real HIGH is a little slower still. — not exported; raw data in mobile/docs/lab]_

This is the fair comparison, because heat weighs on all three alike. At the **same picture size** (65%), LOW’s settings save 17–20% and HIGH’s cost 25–33%. So HIGH is not only slower because of its sharper picture.

### All 12 scenes

Middle frame time and slowest 1% (P99), in ms. **Don’t compare the columns with each other:** MEDIUM ran first on a phone at 37 °C, HIGH at 40 °C and LOW last at 41 °C, already slowed down by the heat. That is why LOW looks slower than MEDIUM here. Compare the rows within a column.

| Scene | LOW (41 °C) | MEDIUM (37 °C) | HIGH (40 °C) | LOW at 65% | HIGH at 65% |
|---|---|---|---|---|---|
| Clear day | 14.7 / 20.5 | 11.0 / 15.9 | 33.2 / 38.1 | 16.4 | 23.6 |
| Overcast day | 16.9 / 23.9 | 12.8 / 16.5 | 47.5 / 52.5 | 17.9 | 30.3 |
| Dusk | 20.5 / 26.7 | 13.3 / 16.2 | 44.9 / 51.6 | 21.9 | 30.7 |
| Night | 20.7 / 25.3 | 15.5 / 20.7 | 49.9 / 54.2 | 21.9 | 28.7 |
| Rain, day | 24.7 / 26.1 | 19.2 / 23.1 | 58.3 / 65.7 | 26.4 | 38.6 |
| Rain, night | 23.7 / 25.5 | 20.3 / 21.4 | 70.2 / 72.4 | 25.3 | 41.1 |
| Forest (dense trees) | 16.0 / 20.1 | 13.4 / 16.8 | 33.0 / 37.5 | 17.1 | 24.3 |
| Start line (stands, pits) | 16.8 / 21.8 | 10.7 / 12.9 | 29.5 / 30.8 | 17.6 | 21.2 |
| T-cam | 16.5 / 21.3 | 15.6 / 19.0 | 39.9 / 46.3 | 18.5 | 26.4 |
| Nose camera | 15.6 / 26.4 | 14.3 / 19.2 | 40.5 / 49.0 | 17.2 | 25.5 |
| 22 cars, day | 22.4 / 29.7 | 23.5 / 26.3 | 62.6 / 70.8 | 24.2 | 38.1 |
| 22 cars, rain at night | 39.6 / 48.0 | 44.3 / 51.4 | 127.2 / 131.1 | 42.9 | 68.6 |

### What else differs

|  | LOW | MEDIUM | HIGH |
|---|---|---|---|
| Draw calls, clear day | 103 | 105 | 105 |
| Triangles, clear day | 505,000 | 606,000 | 631,000 |
| Draw calls, 22 cars | 772 | 774 | 780 |
| Triangles, 22 cars | 2.3 million | 2.4 million | 2.5 million |
| Memory, one car | 869 MB | 884 MB | 1,003 MB |
| Memory, 22 cars | 1,671 MB | 1,586 MB | 1,766 MB |

The graphics chip is the limit on all three: a larger picture alone makes nearly every scene slower. Draw calls hardly differ, so the levels do little to relieve the processor. LOW does not save memory with a full field.

## What each setting costs

### From MEDIUM up to HIGH

_[chart: steps_medium.csv, Pixel 8a, 2 January 2027, two rounds — not exported; raw data in mobile/docs/lab]_

As shares of a MEDIUM frame (day / rain at night): picture 48 / 46%, ambient occlusion 12 / 8%, scene shader 9 / 6%, 64-bit light 6 / 4%.

### From MEDIUM down to LOW

_[chart: steps_medium.csv, Pixel 8a, 2 January 2027, two rounds. Below zero = slower, within the noise. — not exported; raw data in mobile/docs/lab]_

As shares: near detail 12 / 9%, picture 7 / 9%, motion blur 4 / 3%, lamps 0 / 4%.

### On HIGH itself, taken away one at a time

| Taken away from HIGH | Clear day (35 ms) | Forest (37 ms) | Rain at night (57 ms) |
|---|---|---|---|
| Picture 90% to 65% | 10.8 ms, 31% | 11.7 ms, 32% | 25.6 ms, 42% |
| 4x edge smoothing | 7.6 ms, 21% | 4.4 ms, 12% | 9.4 ms, 16% |
| Ambient occlusion | 3.9 ms, 11% | 6.0 ms, 16% | 4.7 ms, 8% |
| Distance blur | none | none | 5.7 ms, 9% |
| HIGH scene shader | 2.4 ms, 7% | 3.7 ms, 10% | 2.8 ms, 5% |
| 64-bit light target | 1.3 ms, 4% | 3.6 ms, 10% | 2.5 ms, 4% |
| Motion blur | 1.2 ms, 3% | none clear | 1.6 ms, 3% |
| Lamps 12 to 6, near detail 100% to 85% | none clear | 3% or less | none clear |

Each share is taken against the untouched frames measured just before and after, so it can differ slightly from dividing by the figure in the heading.

### On LOW itself, changed one at a time

The phone was hot here too, so trust the shares more than the milliseconds.

| Changed on LOW | Clear day (17 ms) | Forest (17 ms) | Rain at night (25 ms) |
|---|---|---|---|
| Edge smoothing off | saves 5.0 ms, 31% | saves 3.2 ms, 19% | saves 9.3 ms, 38% |
| Mipmaps on | saves 1.4 ms, 9% | saves 4.7 ms, 28% | saves 4.3 ms, 18% |
| Edge smoothing 4x instead of 2x | no clear change | no clear change | no clear change |
| Motion blur on | costs 1.7 ms, 11% | costs 0.9 ms, 5% | costs 0.5 ms, 2% |
| Near detail as on MEDIUM | costs 1.2 ms, 7% | costs 0.8 ms, 5% | no clear change |
| Ambient occlusion on | costs 2.5 ms, 15% | costs 2.3 ms, 14% | costs 2.3 ms, 10% |
| Picture 60% to 65% | costs 1.0 ms, 6% | costs 1.4 ms, 9% | costs 1.5 ms, 6% |
| 6 lamps instead of 3 | no clear change | no clear change | costs 1.0 ms, 4% |
| Larger car shadow map, farther trees | 3% or less | no clear change | 3% or less |

Mipmaps are the surprise: LOW gains far more from them than the 7% measured on MEDIUM. I don’t know why yet.

### Settings that make each other worse

- **Picture size multiplies everything.** Going from 65% to 90% costs 5.4 ms by day on MEDIUM, but 8.0 ms once HIGH’s effects are on. In rain at night it is 9.5 against 18.3 ms.
- **HIGH’s other effects roughly add up:** 3.8 ms one by one and 3.2 ms together by day; 5.1 and 5.2 ms in rain at night.

## What you can see

All pictures were taken on the Pixel 8a from the same spot, each level at its own picture size.

[picture: LOW, MEDIUM and HIGH side by side: clear day, rain at night, start line, 22 cars]

[picture: LOW, MEDIUM and HIGH side by side: dusk, night, rain by day, forest, T-cam]

[picture: LOW, MEDIUM and HIGH enlarged twice: trees, car shadow, spray and wet road, stand]

**Highly noticeable**

- Motion blur, missing on LOW: barriers and road stay sharp, so the car feels slower.
- Tree detail on LOW: crowns turn into large, lumpy blobs.
- Lamps in the rain at night: LOW shows fewer reflections on the wet road.

**Subtle but meaningful**

- Car shadow: coarse and blurry on LOW. MEDIUM’s is sharper than HIGH’s and shows more of the wing.
- Spray: thinner on LOW, fullest on HIGH.
- Picture size: HIGH has slightly crisper edges and lettering.
- Wet road: finer streaks on HIGH.

**Hardly visible**

- Ambient occlusion and the 64-bit light target. Nothing in these pictures points to them.
- Far trees at 55% instead of 100%.
- On a clear day, distance blur: it never runs, see the settings table.

These are still pictures, so they can’t show shimmer, flicker or aliasing in motion. I judged whole levels, not each setting on its own.

## What is worth its time

Costs are measured on the Pixel; the visual side is my judgement from the pictures above.

|  | Cheap (under about 5%) | Expensive |
|---|---|---|
| **Clearly visible** | Motion blur, lamps 3 to 6, car shadow map 1024, 4x instead of 2x edge smoothing | Near detail from 30% to 85% (9–12%), edge smoothing as a whole (12–21% of HIGH) |
| **Hardly visible** | Far trees, near shadow map 2048, lamps 6 to 12 by day, near detail 85% to 100% | Picture 65% to 90% (31–42% of HIGH), ambient occlusion (8–16%), 64-bit light (4–10%), distance blur in rain at night (9%) |

### Where the levels waste something

- **LOW cuts without gaining.** 2x edge smoothing, the 512 car shadow map and the shorter far trees save 2% or less.
- **LOW keeps the expensive part.** Its road, grass and car lighting are MEDIUM’s. In the earlier report all lighting together took 22% of a MEDIUM frame by day and 48% in rain at night.
- **MEDIUM’s car shadow looks better than HIGH’s** and takes 4 samples instead of 25.
- **MEDIUM could take little from HIGH cheaply:** only near detail at 100% (about 2–3%).
- **No level uses mipmaps** on road, land, walls and car surfaces, although the files contain them. Turning them on saved 7% on MEDIUM, but the tarmac lost its grain. Google’s guide says [mipmaps improve performance](https://developer.android.com/games/optimize/textures?hl=en).
- **Changing the level without RESTART GAME gives a mix:** size and effects change at once, shaders, edge smoothing, lamps and shadow maps only after the restart.
- **The PICTURE setting overrides the level.** HIGH with BALANCED has MEDIUM’s picture size, and LOW with SHARP is larger than MEDIUM.
- **Worth a switch of their own:** edge smoothing, motion blur, ambient occlusion, spray quality and tree detail.

### Does each level suit its phone?

| Phone | Measured | Expected, not measured | Test needed |
|---|---|---|---|
| **Pixel 8a** (Mali-G715) | With one car on a cool phone, MEDIUM runs above 60 FPS in the dry and about 50 in the rain. HIGH gives 23–45 | HIGH suits 30 FPS at most, as it is | 10 to 15 minutes of real driving |
| **Nothing Phone (1)** (Adreno 642L) | MEDIUM in an older version: 15–26 FPS | LOW would reach 30 only in the dry, if it saves the same quarter | LOW benchmark, then one setting at a time |
| **S23 Ultra** (Adreno 740) | Nothing usable yet | MEDIUM should fit; HIGH is open | All three levels, cool and warm |
| **A23 5G** (Adreno 619) | LOW at 50% picture in version 0.3: 6–14 FPS | No level fits; cuts of this size to LOW aren’t enough | None for now |

The Mali shares must not be carried over to Adreno. Edge smoothing is the clearest example: on a Qualcomm headset chip, [Meta measured](https://developers.meta.com/horizon/documentation/native/android/mobile-msaa-analysis/) 4x adding about half a millisecond to rendering. Here, 2x and 4x cost the same on Mali. A friend’s Vivo (Adreno 829) averaged 46 FPS on HIGH at 77% picture, but it drew no rain or spray, so its wet figures flatter it.

## Recommendations, best value first

Nothing here is approved or built, except that you already chose number 1 as a switch. Shares are of the level’s own frame. “At most” is what removing the feature saved; the replacement will cost some of it.

|  | Change | Level | Gain on the Pixel | What you lose | Effort |
|---|---|---|---|---|---|
| 1 | New edge smoothing instead of MSAA | All | At most 12–21% on HIGH, 27–31% on MEDIUM, 19–38% on LOW | Perhaps softer fine lines; compare first | Medium |
| 2 | Ambient occlusion off, or much cheaper | HIGH | 8–16% | Hardly visible | Small |
| 3 | 32-bit light like MEDIUM | HIGH | 4–10% | Check dusk and night skies for bands | Small |
| 4 | Picture 90% to about 78% | HIGH | Roughly half of 31–42%, estimated | Slightly less crisp | Small |
| 5 | MEDIUM’s car shadow filter and no distance blur | HIGH | Part of 5–10%, plus 9% in rain at night | Shadow gets sharper, distance stays sharp | Small |
| 6 | Mipmaps on | LOW | 9–28% | The tarmac loses its grain; needs a fix or your OK | Small |
| 7 | Simpler lighting for road, land and far objects | LOW | Unknown; on MEDIUM all lighting is 22–48% | Flatter surfaces, duller wet road | Large |
| 8 | Motion blur and more tree detail back | LOW | Costs up to 11% and 7% | Nothing; paid for by 6 and 7 | Small |
| 9 | 4x edge smoothing and the 1024 car shadow map back, if 1 isn’t used | LOW | Nearly free on the Pixel | Nothing; test on Adreno first | Small |
| 10 | Apply the whole level at once, or insist on the restart | All | None | Nothing | Small |

**My proposal:** do 1 first, then 2 to 5 together. They should bring HIGH much closer to MEDIUM’s speed while keeping most of its look. Then 6 to 9 give LOW a better picture at about the same speed. MEDIUM stays as it is.

**For you to decide:**

1. Should HIGH aim at 60 FPS on phones like the S23 Ultra, or at 30 FPS with the best possible picture?
2. Would you accept a flatter wet road on LOW in exchange for better trees and motion blur?

## Every setting, as the code has it

### Different between the levels

| Setting | LOW | MEDIUM | HIGH |
|---|---|---|---|
| Picture size (Pixel 8a) | 60%, 1440 x 648 | 65%, 1560 x 702 | 90%, 2160 x 972 |
| Edge smoothing (MSAA) | 2x | 4x | 4x |
| Light target | 32-bit | 32-bit | 64-bit |
| Scene shaders | Lean | Lean, same as LOW | Full |
| Near shadow map | 1024 | 2048 | 2048 |
| Car shadow map | 512 | 1024 | 1024 |
| Near / car shadow samples | 4 / 4 | 4 / 4 | 9 / 25 |
| Far shadows | Whole track, drawn once | Same as LOW | Follow the camera, redrawn |
| Ambient occlusion | Off | Off | On, 14 samples at half size |
| Motion blur | Off | On, 14 samples | On, 14 samples |
| Distance blur | Off | Off | On, but not on a clear day |
| Lamps lighting the scene | 3 | 6 | 12 |
| Near detail distance | 30% | 85% | 100% |
| Far tree distance | 55%, 1,760 m | 100%, 3,200 m | 100%, 3,200 m |
| Spray, rain, smoke | Half size | Half size | Full size (smoke alone: half) |
| Spray layers allowed | 1.5 screens | 3 screens | 8 screens |
| Wet road | One noise pattern | Same as LOW | Three, plus moving drop ripples |
| Anisotropic filtering | Up to 4x | Up to 4x | Up to 16x |
| Full cars kept loaded | 1 | 3 | 3 |

### There, but with little or no effect

- **Distance blur on a clear day:** its strength at HIGH’s picture size stays under the limit at which it starts.
- **Anisotropic filtering:** it only reaches liveries, boards and leaves. Road, land, walls and car surfaces have no mipmaps in use, and [it needs them](https://developer.android.com/games/optimize/textures?hl=en).
- **Near shadow map size at night:** scenery casts no shadows then.

### The same on all three

- **Textures:** same files and sizes, mostly 1024 x 1024 in ASTC 4x4; 23 are 2048.
- **Shadows:** 110 m near reach, redrawn every second frame; contact shadows under the cars.
- **Light and sky:** bloom (6 steps), sky, clouds, fog, colour grading, vignette, sky light.
- **Reflections:** same method; HIGH adds a second sky-light lookup on rough surfaces.
- **Upscaling:** same method and sharpening. Under heat or low frame rates, every level shrinks its picture and near detail.
- **Car models, physics and dust limit** (3 screens).

## How sure this is

- **Reliable:** each setting’s cost on MEDIUM, measured twice on a cool phone and always next to the untouched picture. Differences under about 6% are only indications.
- **Less reliable:** the costs on HIGH. The phone was at 39 to 40 °C and slowed down, so trust the shares more than the milliseconds.
- **Graphics chip times** overlap and add up to more than the frame, so I left them out. [Arm’s forum calls these timers rough](https://community.arm.com/support-forums/f/graphics-gaming-and-vr-forum/6869/gl_ext_disjoint_timer_query-for-performance).
- **Not comparable with these figures:** older results such as HIGH at 33 FPS, MEDIUM at 50% picture with 96 FPS, and the friends’ phones. Version, picture size or heat differed.

**Not tested, because you asked for the highest-value tests only:**

- Moving gameplay, so no real 1% and 0.1% lows. P99 above is from a standing view.
- A second round of the 12 scenes.
- Long runs for heat, memory bandwidth and chip utilisation.
- Any Adreno phone with these lists. I couldn’t open Qualcomm’s documentation, so nothing here relies on it.

Raw data and pictures are in the repository under `mobile/docs/lab/presets`. The costs of lighting, mipmaps and edge smoothing on MEDIUM come from [the earlier report](https://claude.ai/artifact/QomiAr5VbKkfvdon233Wpq).
