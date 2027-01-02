---
name: Priorities and outstanding tasks
---
# Current priorities (as of 2027-01-02; the owner may reorder)

## P0: Android performance campaign (`mobile/docs/OPTIMISATION_PROGRESS.md`)
Owner said NO further major implementation until they have reviewed the renderer audit. Allowed now: measuring, repairing bugs, small switchable modules the owner already approved.
1. DONE 2027-01-02: APK 06 measured with 20 cars, standing and moving, and the floor (tables in the progress file). Left over: `07_spray.apk` against 06 in rain, same run (`--benchmark 9 --cars 20 --quality 1`).
2. Find what the main thread does in rain at night with 20 cars (16 ms, more than the pixels cost there). Suspects, not proven: spray puffs, draw calls, uniforms.
   Then bring the owner the choice: fewer calls per car and proper car meshes (rank 3, 4; first for rain and night), decals with the era shadow atlas (rank 2), baked sun (rank 5).
3. G (night and wet road baking; larger downloads OK), remaining H (body parts + driver in one draw; physics and driving of a real grid), other distant scenery (D), hills rebake.
4. The same lists on Nothing Phone (1) and S23 Ultra (Adreno).
Targets: see DECISIONS.md. Floor: 30 FPS on LOW on phones half as fast as the Pixel 8a.

## P1: after the owner reviews the audit
- Opponents (AI grid) in the phone game; full-grid figures.
- Handling and physics discussion with the owner; models for eras; arcade tyre heat/wear (noticeable); DRS/KERS auto aids.
- Menu mock-ups shown to the owner BEFORE building.
- Velocita rename on tyres and trackside boards (queued after 2027-01-02).

## P2: career / content (design phase; scope PDF not in Git)
Formula Apex career: eras, 11 teams, liveries per season, own cars for each era (tests order: 2013 feel, then 2010, 2014, 2022 test cars, one weekend, engineer radio, short career). Tracks later.

## P3: desktop RR2 (`docs/TODO.md`)
Air/track temperature split, engine temperature model, brake model review, track revamps with real elevation, Circuit Raylib turn 1, rain stages 2-3, PR 13/14/4 review and merge (owner's decision).

## Housekeeping
- Keep `HANDOFF.md` current at the end of every work session and every push.
- Mark README.md stale statements (see BUGS_AND_LIMITS).
- Before any sale: trademark search; origin of the 2013 car pack; licences of all open-source code/models (CREDITS.md).
