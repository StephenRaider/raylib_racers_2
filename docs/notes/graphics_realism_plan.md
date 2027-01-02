# Cheap photo-realism options for the RR2 viewer

Status: discussion only, nothing changed. "Checked" = read in the code. "Estimate" = general knowledge, not measured.

## What the renderer already has (checked)

The renderer is `gfx::Renderer` in `apps/trackview/gfx.cpp`. `apps/viewer2/renderer2.cpp` only places cameras and calls it.

- **Lighting:** metallic-roughness PBR with a clear-coat layer for car paint. Sun plus sky: SH9 diffuse irradiance and a prefiltered specular atlas from the HDR sky. Specular occlusion, a translucent-leaf term, and procedural tarmac variation (de-tiling, age patches, roughness drift).
- **Shadows:** 2 cascades (4096 near, 2048 far, the far one redrawn every 3rd frame), texel-snapped, hardware PCF. Blob contact shadows under the 8 nearest cars.
- **Sky and fog:** three HDRIs (partly cloudy, mud_road, overcast_soil). Exponential fog tinted by the sky's horizon colour, plus a small sun-scatter term. Overcast already works well because the sky is a real HDRI.
- **Targets:** 4x MSAA into an RGBA16F target, resolved to a colour texture. Alpha-to-coverage on foliage and fences. 16x anisotropic filtering on textures.
- **Post:** ONE full-screen pass (`kTonemapFS`): exposure, ACES fit, gamma 2.2, and a vignette.
- **Scene:** terrain with 3-layer blend and a baked far colour map, trees, props, kerbs, barriers, a grandstand.
- **Cars:** the 2013 car models with liveries.

## What is missing (checked)

- **No bloom, blur, DoF, SSAO, grain, colour grading or lens effects.** The tonemap shader is the only post pass.
- **The depth buffer is not available to post.** `endScene()` blits colour only, and depth is a renderbuffer. DoF, SSAO and depth-aware fog all need a small change: resolve depth to a texture.
- **No velocity buffer.** Per-pixel motion blur is not available without one.
- **No effects:** `stepEffects()` is an empty stub. No tyre smoke, spray or sparks, no skid marks, no heat haze.
- **No wet-road path.** The roughness and albedo hooks exist, so it is a small addition.
- **Reflections:** the car uses sky reflections only. There is no local probe, so the cars do not reflect the track or the other cars.
- **The tonemapper has no highlight rolloff to white and no saturation control.**

## Ranked options

Gain is the visual gain. Frame-rate numbers are estimates, not measured.

| # | Option | Gain | Effort | FPS cost (estimate) | Sim/bot risk |
|---|--------|------|--------|---------------------|--------------|
| 1 | **Post stack in the tonemap shader:** filmic grade (slight S-curve, lifted blacks, desaturate highlights), film grain, stronger vignette, optional chromatic aberration at the edges | High for the effort. Takes off the clean CG look | 0.5 day, one shader | under 0.2 ms | None |
| 2 | **Bloom:** threshold on the HDR target, a few downsample/upsample mips, add before tone mapping | High. Sun glints on paint, bright overcast sky, light halation | 1 day: needs a few small FBOs | 0.3–0.6 ms | None |
| 3 | **Camera-dependent motion blur** (TV, follow, nose cams): a radial/directional blur of the background around the focused car, strength from car speed and shutter, car kept sharp. This is a fake with no velocity buffer | High on speed feel | 1 day | 0.3–0.5 ms | None |
| 4 | **Depth resolve, then DoF on the TV and T-cam shots:** the TV cam already has a narrow FOV (6–60 deg) and a known subject distance, which gives a natural focus distance. Gather blur with a CoC from depth | High on the TV cam, little elsewhere | 1.5 days, mostly the depth resolve | 0.5–1 ms | None, if depth is resolved in `endScene()` only |
| 5 | **SSAO (or GTAO):** needs depth and normals | Medium, since sun and sky lighting are already good. Helps under cars, kerbs and barrier bases | 2 days: no normal buffer, so reconstruct from depth | 0.7–1.5 ms | None |
| 6 | **Sky and fog tuning:** more overcast variants, a height-fog term, a softer sun-scatter tint, a low haze over the far hills | Medium. Cheap and very visible with overcast | 0.5 day | none | None |
| 7 | **Wet-look tarmac and rubbered racing line:** roughness and albedo darkening along the line, a "damp" option for the overcast mood | Medium–high for realism, a lot for the mood | 1–2 days: mask from track geometry, no new buffers | none | None |
| 8 | **Particles:** tyre smoke, kerb dust, sparks, rain spray behind cars, driven from sim state read-only | High, makes the cars feel real | 2–3 days: a particle system plus an emitter reading `rr::Car` | 0.2–0.5 ms | Low if read-only. Must not touch sim RNG |
| 9 | **Skid-mark decals** on the road | Medium | 2 days | low | Low if read-only |
| 10 | **Heat haze** behind the cars | Low on an overcast day | 1 day, needs depth + offset texture | 0.3 ms | None |
| 11 | **Car reflection probe:** cube-map capture from above the focused car | Low–medium, high cost | 3+ days | 1+ ms | None |
| 12 | **Lens dirt / flares / rain on lens** | Low, and a bit gimmicky. Rain on the lens only makes sense with a wet mode | 1 day | low | None |

Everything above lives in `gfx::Renderer` and the viewer. None of it needs a change in `src/`, `bots/` or the sim, as long as effects only read car state. The sim and bots never include `gfx.hpp`.

## Recommended cheap first batch

1. **Filmic grade, grain and stronger vignette** (#1). This is the best value per hour.
2. **Bloom** (#2).
3. **Motion blur for TV, follow and nose cams** (#3), tuned per camera. Off in orbit/overview/top.
4. **Sky and fog tuning**, with a few more overcast skies (#6).

About 3 days of work, under 1.5 ms by estimate, no change to the sim or the bot code. Second batch: depth resolve plus DoF on the TV cam (#4), then wet-look (#7), then tyre smoke (#8).

## Notes on the blur request

- The overcast look is the cheapest win. The soft, shadowless light hides the CG artefacts.
- **DoF only makes sense on the TV cam.** The T-cam and nose cams are wide-angle with a small sensor, so everything there is in focus. For the follow cam, motion blur on the background reads better than DoF.
- Real motion blur from a velocity buffer is more than a "cheap" change. The radial/directional fake is a good enough start.
- Keep each effect a runtime toggle (the F10 quality setting already exists in `ViewOptions.quality`) so a weak GPU can drop them.

## Questions that change the plan

1. What GPU or frame rate do you want to target? That decides whether SSAO and DoF are in the first batch.
2. Is a wet or rain mode something you want? It moves #7 and #8 up and makes lens-rain worth doing.
