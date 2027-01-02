---
name: Decisions
---
# Decisions

Dates are 2026-12-30 to 2027-01-02. "Owner" = the repository owner (`StephenRaider`). Do not reverse an APPROVED item without asking.

## Approved / standing (obey)
**Process**
- No merge to `main` without the owner's explicit word. The Android work lives on `claude/project-thread-hm3vje`, no PR open.
- Every optimisation: one small module, a switch back, a measurement on a real phone, an APK with a numbered name, then commit and push.
- Real-device figures are never invented. Paired runs, figures are not added up. Measured vs expected kept apart. Mali results are not assumed for Adreno.
- The laptop cannot push to GitHub (no login): raw lab data is committed locally in `D:\rrgo` and copied in by an agent with access.
- Do not touch `D:\Raylib Racers 2` (the owner's checkout). Android builds happen in `D:\rrgo` with tools in `D:\rrgo_tools`.
- Test phone (Pixel 8a): only our game (`com.raylibracers.go`), no other apps or data; hands off while the owner plays.
- Render hidden/minimised/off-screen where possible; no windows popping up on the owner's laptop. Races they ask to watch open full screen.
- Laptop frame rates only count when it starts cool (60 C or less).
- `D:\RR2 assets` holds ripped Real Racing 3 track packs: never use them.

**Desktop RR2 look (PR 13, approved)**: overcast look unchanged; UI design language (white/red/black, figures left/right of car, rev arc) and menus; labels only
in non-follow cameras; TV look toggle (X); director never uses helicopter/overhead/top-down shots; no replays; gradual camera focus changes; weathered
buildings per track (`style buildings 2` in `.venue`); spray thinner; rain lights on the car's own panel.
**Showcase shots**: real 2013 cars (`--stock N`), varied tracks/weather, no top-down.

**Android game scope (practice mode today)**: one track, 11 cars, 4 cameras (dynamic follow, follow, T-cam, nose), touch wheel + buttons, toggleable aids, weather/tyre/time
of day settings. Benchmark mode in OPTIONS. Pixel 8a is the benchmark. MEDIUM is the default preset; HIGH averaged only 33 FPS on the Pixel 8a in older builds (with APK 06 and 20 cars 37 to 68).
**Spray and rain (owner, 2027-01-02)**: the spray of the driven car and of cars close by should be clearly visible; cars further off need little or none; the view in rain and heavy rain is shorter than before (built in 0.7.3, their verdict is open).
**Performance targets (2027-01-02)**: >= 30 FPS with a *full grid of 20 cars* on MEDIUM on the Pixel 8a in ALL conditions (day, night, rain). Every gain on LOW welcome.
LOW must become a truly light renderer, not a reduced MEDIUM. Order of modules A-I: see `mobile/docs/OPTIMISATION_PROGRESS.md`. New edge smoothing approved as a switch only.
**Cars**: our own fictional cars (`tools/carlab`, `mobile/cars`). 11 teams, ONE NAME PER TEAM FOR THE WHOLE CAREER (only livery/owners/sponsors change per season;
map in `tools/carlab/lineage.json`). Look must pass as "a 12th team in that era"; heavy inspiration from real cars, no copying/tracing; Sketchfab models are
reference only, never in the game. Kingsmere chrome; Silberwald metallic; aero parts follow the reference (body colour, bargeboards mostly bare carbon).
Fictional sponsors with purpose (`tools/carlab/brands.json`, checked by build.py). Tyre brand **Velocita** on tyres and trackside boards (renaming from Veloce/Ardeo queued, not done).
**Career design (proposal stage, details may shift)**: see `docs/knowledge/PRIORITIES.md` and the scope PDF (`Formula_Apex_Game_Scope.pdf`, in the owner's project files, not in Git).
Base game five eras x two seasons (2000-05 V10 simple; 2006-10 early V8; 2011-13 V8+KERS; 2014-16 early hybrid; 2017-21 high downforce); extended adds 2022-26 ground effect.
Not strictly linear: redo a season, offers depend on results, loyalty pays off. Seasons 4-8 races, 10-15 laps; pit stops matter (high wear); probably no fuel management
(refuelling fine in era 1). Option for random failures for all cars, chance by team R&D. Grip losses hot/worn start at 15%/20% (8/12% felt too low).
Wanted aids: auto DRS, auto KERS, auto boost. Practice/qualifying as in GRID Autosport (team learns tyre wear, suggests setup/pit strategy, radio calls).

## Awaiting the owner (ask, do not assume)
1. Merge of `claude/project-thread-hm3vje` into `main` (not approved).
2. Renderer audit next step (`mobile/docs/audit/RENDERER_AUDIT_2027-01-02.md`): choose between car shadows as decals (rank 2), proper car meshes (rank 3), baked sun (rank 5),
   The measurement with 20 cars is done: in rain at night work per car on the processor comes first. No further major implementation until they review it.
3. HIGH preset aim: 60 FPS or 30 FPS with the best picture? Flatter wet road on LOW in exchange for better trees and motion blur? Mip mode 2 on LOW (recommendation 6) not approved.
4. Verdicts pending from the owner: cars' look since 0.6; dust fix look (17ccca0); PR 14 rain stage 1 (stages 2-3 drying line, forecast/puddles not approved); building rework on all tracks (PR 13).
5. (Decided 2027-01-02: LOW's target phone is the Nothing Phone (1); weaker devices such as the Redmi Pad SE are no target. Favoured for LOW: baked shadows and light.) Open: whether to offer a "may be too slow" message / automatic LOW on weak phones (proposed, not built).
6. Renaming tyres to Velocita everywhere (queued for the week after 2027-01-02).
7. Car shadow atlas per era (owner's idea): not decided; the early advice to drop it is withdrawn (audit, section 7): worth a trial together with decals.
8. Commercial path: trademark search; origin of the 2013 car pack (`assets/cars`: Roblox-style `Meshpart*_diff` names, maker unnamed; settle before any sale).
