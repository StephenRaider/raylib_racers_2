# Mobile performance campaign: shared brief
Owner's goal (2027-01-01): sustained smooth 60 FPS (16.67 ms) on Google Pixel 8a (Tensor G3, Mali-G715), with scalable 30/90/120 profiles later, while keeping
the look, lighting and vehicle simulation. Evidence decides; nothing is kept without a measurement on the phone. Sources and licences are recorded.
Order of preference: invisible gains, then cheap look-alikes, then dynamic quality, then small compromises; big features go last.
Never change vehicle dynamics. No GRID / Real Racing assets or code, no GPL code.

Code: /home/user/rr2, branch claude/project-thread-hm3vje, commit c3aef46. The Android game is `mobile/`; it uses RR2's renderer:
`apps/trackview/gfx.cpp` (renderer and shaders), `track_scene.cpp` (track, land, trees, buildings), `apps/viewer2/renderer2.cpp` (frame),
`car_render.cpp` (cars), `src/core` (simulation). OpenGL ES 3.0 through raylib 5.5; `RR_ES3` = the phone build; shaders get `PHONE` 1..3 (3 low)
and `LEAN` (medium, low). Medium is what the Pixel 8a runs: picture 65% of 1080p, 4x MSAA by EXT_multisampled_render_to_texture, R11G11B10F.
One car on one track (Spa), practice only: no opponents, no AI.

Measured on the Pixel 8a, 2badfcd, cool, medium, uncapped, dry day (ms a frame): as is 23.2; no MSAA 19.9; MSAA 2x 23.55; picture at 3/4 21.0;
no motion blur 23.3; trees and ground nearer 21.2; plain stretch in place of the sharpening upscaler 22.1; RGBA16F in place of R11G11B10F 22.6 (no loss!).
Ten scenes: 33 to 42 FPS. Earlier logs show the main thread busy 18 to 33 ms, so it may well be bound by the processor (or by the driver waiting).
Since then (c3aef46, not measured yet): levels of detail; 1.63 M triangles a frame became 0.61 M at the busiest spot.
Triangles left there: scene 368k, trees 118k, car 44k, car shadow 42k, near shadows 42k. About 90 draws. Instance uploads 1.5 to 2 MB in frames where the visible tiles change.
