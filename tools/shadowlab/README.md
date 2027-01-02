# Thornbury shadow casters for the next renderer experiment

The owner reviewed the 999-triangle version in the PC rotation and said it looked good enough to try. Both saved meshes match the positions and indices used in that visual review.

| Asset | Triangles | Vertices | Use |
|---|---:|---:|---|
| [thornbury-2013-shadow-999.glb](artifacts/thornbury-2013-shadow-999.glb) | 999 | 798 | First candidate for opponents outside the close shadow pass |
| [thornbury-2013-shadow-2503.glb](artifacts/thornbury-2013-shadow-2503.glb) | 2,503 | 1,457 | Optional intermediate comparison |
| [Side-light comparison](artifacts/thornbury-side-light.png) | | | Full car, previous 963-triangle caster, revised 999-triangle caster |

The meshes are in the Thornbury car's local coordinates, in metres, with +Y up and +Z toward the nose. The origin is on the ground at the wheelbase midpoint. Each GLB is a single triangle mesh with the body, four wheels and closed rear flap in one pose. It has no textures, normals or animation. The 999-triangle model uses single-sided sheets as geometry, so draw it with face culling disabled for the shadow pass and restore the old state afterwards. Use the same car-to-world transform as the existing body caster. The assets are for the experiment and live outside the shipped car folders.

## What the PC review established

- The full reference in this scene used 51,102 geometry triangles. That includes the original Thornbury body, wheels and closed flap.
- The 999-triangle version has 36 more triangles than the 963-triangle version. The extra nose/tub, sidepod shoulder and engine-cover surfaces connect the rear shadow and narrow the front gap at 275° azimuth and 22° elevation. The front outline and fine suspension detail still differ.
- The comparison uses a stationary car over flat tarmac and the same exact sun direction and filtering for each caster. The 12-second full turn is on the laptop at `D:/rrgo_shots/shadow-approved-view/full-rotation-slow.mp4`. There are no production renderer timings or phone results for this asset yet.

## Suggested experiments

1. Add a test switch in `CarRender::drawShadow` for Thornbury opponents that use the near map outside the close cascade. Leave the normal visible car, close player and rival shadows, receiver shader, map sizes and contact lighting as they are. Keep the existing caster for other models. Confirm how many cars actually take the new path. For an isolated 20-car lab scene, use Thornbury copies to exercise it across the grid.
2. Compare matching PC views on banked road, kerbs, near walls and beside other cars. Check the transition into and out of the close cascade under moving cameras and low sun. The contact shading remains part of the existing renderer.
3. Use matched runs from one APK on the same phone. Record actual caster triangles and draw calls per pass, supported GPU shadow-pass timers, and median and P99 frame time. Start with standing `grid2`, then a moving 20-car comparison on MEDIUM in clear day and heavy rain at night. Repeat on Adreno when available. Older Pixel measurements showed that geometry counts alone did not predict a large frame-time gain.

To regenerate the prototype viewer and both GLBs, run `python tools/shadowlab/build.py D:/rrgo_shots/shadow-handoff "C:/Program Files/Blender Foundation/Blender 3.6/blender.exe"` with numpy, trimesh and Pillow. Use the checked-in assets for the first comparison. Blender decimation can produce small topology differences between runs.
