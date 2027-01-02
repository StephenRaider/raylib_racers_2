# 3D showroom menu and viewer UI revamp: plan

Plan only, nothing built yet. Order: showroom scene first with today's menus on top, UI restyle second.
Effort is relative: **S** = one focused session, **M** = two or three, **L** = more.

## What already exists to reuse

- **PBR renderer** (`apps/trackview/gfx.hpp`): clear-coat materials, cascaded sun shadows, HDRI sky with
  mirror reflections for paint, ACES tone mapping and exposure. A showroom is a small scene for this, no new renderer.
- **Car drawing** (`apps/viewer2/car_render.hpp`): loads any `assets/cars/f1_2013_NN` folder, paint finish
  per car, shared meshes between cars of the same model, and `setDrsOpen()` already exists "for a viewer without a race".
- **Orbit camera maths** in `renderer2.cpp` (`CAM_ORBIT`, mouse drag and wheel zoom) and the sky and exposure
  controls (`adjustLighting`).
- **All menu logic** (`menu.hpp`/`menu.cpp`: `MenuState`, `updateMenu`, `MenuHit` click areas) and the widget
  set in `hud_menu.cpp` (card, button, stepper, segmented, dropdown). None of this needs to change for step 1.
- **The menu is already drawn over a live 3D frame** (`main.cpp:1514`: `renderer->draw(race, ...)` then
  `hud->drawMenu`). The showroom swaps what is drawn behind it.
- **Screenshot mode with `--page`** (setup, grid, stats, champ, runs) gives a quick visual check of every page.

## Gaps found

- Only the Mercedes (`f1_2013_02`) is in the repo. The other 10 cars (about 50 MB) are on your machine;
  the renderer falls back to the Mercedes for every team.
- `CarRender::update` needs a track and track scene to place the wheels. The showroom needs a simple
  "parked on a flat floor" pose instead.
- The menu pages fill the whole screen with opaque cards (see `rr2_menu.jpg`), so a car behind them would
  be hidden. Layout has to change for the showroom to be seen at all.
- RR2 has no car choice today: the livery and stats rows are hidden, and a team's model is `livery % 11`.
- Changing the track in the menu rebuilds the whole 3D track scene (`buildScene` in `applyMenu`). With a
  showroom that build can wait until Start, so the menu gets faster.

## Steps, in order

| # | Step | Effort |
|---|------|--------|
| 1 | **Showroom scene**: new `apps/viewer2/showroom.cpp` with a turntable floor (glossy dark concrete or metal), a studio-like HDRI and key light, the car parked on it. `Renderer` gets a `drawShowroom()` that `main.cpp` calls while in the menu. Track scene builds only on Start. | M |
| 2 | **Camera rig**: one camera pose per page (setup 3/4 front, grid side-on, teams rear 3/4, testing low front, season high and wide), eased glides between them, slow turntable spin when idle, mouse drag to orbit. | S |
| 3 | **Menus on top**: drop the dark full-screen gradient and move each page into a side column or a bottom sheet so the car stays in the middle. Setup and testing first, then grid, teams, season, runs. Click areas keep their ids, so `updateMenu` is untouched. | M to L |
| 4 | **Car selection on the 2013 cars**: bundle the other 10 cars, add a Car/Team row (testing car, and the selected grid row's team), left/right swaps the car on the turntable. Preload all 11 (sharing meshes) or load on demand. DRS flap opens on one camera angle as a flourish. | M |
| 5 | **Showroom polish**: floor reflection of the car (cheap: draw the car mirrored and faded under a semi-glossy floor; costly: true planar reflection pass), light strips, vignette. | S to M |
| 6 | **UI theme pass**: one shared style file (colours, radii, spacing, font sizes) used by `hud.cpp`, `hud_menu.cpp`, `hud_results.cpp`, `hud_test.cpp`; pick the new look once. | S |
| 7 | **Timing tower and car panel restyle**: 2013 TV-graphics feel, team colour chips, position-change arrows, KERS and DRS chips matching the new theme. | S to M |
| 8 | **Motion**: slide-ins between pages, ticking numbers, highlight easing. Needs a small tween helper in `Hud`. | M |

## UI revamp: cheap versus costly

**Cheap**
- Colours, corner radii, spacing and font swap: they are a handful of constants (`kText`, `kAccent`, panel colours) and one font loader.
- Restyling the timing tower and car panel: each is one function in `hud.cpp`.
- Translucent panels over the 3D scene: plain alpha, already used everywhere.

**Costly**
- Re-laying out the menu pages: about 1,000 lines of hand-placed rectangles in `hud_menu.cpp`, plus results and testing screens.
- Frosted-glass (blurred) panels: needs the 3D frame rendered to a texture and a blur shader pass.
- Proper UI scaling for 1440p and 4K: sizes are fixed pixels today (for example the 360 px Start button), so every page needs a scale factor.
- Animated transitions everywhere: touches every widget call.
- New screens (a real garage page, team info cards with stats).

## Risks

- **Repo size**: 10 more cars add about 50 MB. Git LFS, or keep them as a separate download with the existing Mercedes fallback.
- **Close-up quality**: the showroom puts the car 3 to 5 m from the camera, so texture resolution and the
  missing separate paint material show more than in a race. Chrome Mercedes and McLaren need the paint split out first.
- **RR1 shares this code**: `rr_viewer` builds from the same `hud*.cpp` files. The restyle should sit behind
  `menu.rr2` / `RR2_RENDERER`, or RR1's look changes too.
- **Load time and memory** if all 11 cars are preloaded; load on demand is the fallback.
- **Parallel work on the viewer**: the track thread is still editing `apps/viewer`, so this should start after
  its current changes land, or own different files, to avoid merge conflicts.
- **Mouse hits**: moving layouts can leave a click area out of step with what is drawn; the `--page` screenshots catch that.
