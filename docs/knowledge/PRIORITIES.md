---
name: Priorities and outstanding tasks
---
# Current priorities (as of 2027-01-02; the owner may reorder)

## P0: Android performance campaign (`mobile/docs/OPTIMISATION_PROGRESS.md`)
Owner said NO further major implementation until they have reviewed the renderer audit. Allowed now: measuring, repairing bugs, small switchable modules the owner already approved.
1. Build an APK of 0.7.2 (`06_...`), put on the Pixel 8a (owner's laptop, USB), run the `grid` list (20 cars, day + rain at night) at `--quality 1, 0, 2`; BENCHMARK (moving) with 00 and 05/06 each level; then `--set mips=0` for what mode 4 saves. Measure what FINE actually costs.
2. Find the ceiling with the cheapest experiment, then bring the result to the owner for the choice: car shadows as decals (audit rank 2), proper car meshes (rank 3), baked sun (rank 5).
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
