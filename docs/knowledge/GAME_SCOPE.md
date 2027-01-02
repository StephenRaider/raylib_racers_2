# Game scope: Formula Apex / Raylib Racers GO (draft 1, 2027-01-01)

Text copy of the owner's scope document (PDF: `reference/Formula_Apex_Game_Scope.pdf`). Tags: **[DECIDED]** the owner said or approved it (fixed until they change it); **[SUGGESTED]** an assistant proposed it, not approved; **[OPEN]** not settled. Some entries are newer than this draft: `DECISIONS.md` and `HANDOFF.md` win where they differ (e.g. 20-car full grid target, Velocita now on both tyres and boards). Layout tables below come from PDF text extraction.

```text
Formula Apex
Raylib Racers GO


GAME SCOPE DOCUMENT


Draft 1 · 1 January 2027
Prepared for the owner


What the game is, what is decided, what Claude only suggested,
and what is still open.
How to read this document
Every statement that matters is tagged, so you can see at a glance who decided it.

 Tag                   Meaning
 [DECIDED]             You said it or approved it in the project. Treated as fixed until you change it.
 [SUGGESTED]           Claude proposed it and you have not approved it. It is a starting point, not a commitment.
 [OPEN]                Not settled. Needs a decision or more information.

This document covers the phone game (working title Raylib Racers GO, series name Formula Apex). It does not
cover the PC game, Raylib Racers 2, which keeps its own cars and track list. Sources are the notes kept in the
project, the career plan Claude drafted, and your messages from 31 December 2026 and 1 January 2027.


1. Vision
• [DECIDED] A racing game on Android where you drive F1-style single-seater cars only, now and for
  the foreseeable future. The game takes what you like from GRID Autosport, Real Racing 3 and others,
  and leaves out what you do not.
• [DECIDED] A career across several eras of single-seater racing, from simple V10 cars to modern
  hybrids, told through one driver moving between teams.
• [DECIDED] The look should be as close to the PC game as a phone can manage. Your target is 60 to 65
  percent of the PC look, at a lower resolution if needed.
• [DECIDED] The handling is not a simulation. It should feel like an "arcade pro" game that is still
  recognisably racing.
• [DECIDED] The game must never use the words "Formula One" or "F1". The series is called Formula
  Apex (your example name; a trademark search is still needed, see section 10).
• [OPEN] Whether the game is ever sold. You have mentioned possible commercial use later, with
  similar-sounding team names and close colours. Nothing is planned now.

2. Platform and performance
2.1 Devices
• [DECIDED] Google Pixel 8a is the benchmark phone. The good look must be achievable on it. Weaker
  phones run lower settings.
• [DECIDED] Controls: no tilt steering. An on-screen virtual steering wheel, made to feel really good,
  plus a buttons option. The driving assists can be switched on and off and adjusted.
• [DECIDED] A bigger download is fine if it helps low-end phones, for example lighting baked into
  textures.
• [SUGGESTED] Support floor: a steady 30 FPS on the LOW preset on phones about half as fast as the Pixel
  8a. Slower phones could get a "may be too slow" message at start, and the game could pick LOW by
  itself. You did not object, but it is not built. The Galaxy A23 5G (8 FPS on LOW in version 0.3) is outside
  this.

2.2 Frame-rate targets (your rules of 31 December)
 Situation on the Pixel 8a                                              Target

 Clear weather                                                          50 to 60 FPS

 Wet, night and the heaviest scenes                                     30 to 60 FPS

 Any situation                                                          30 FPS is the minimum

• [DECIDED] Looks come before speed once those targets are met. Doing better than the targets on the
  Pixel 8a is welcome, because it means weaker phones can run the game too.




2.3 Where things stand (version 0.6)
On the Pixel 8a at MEDIUM with the picture at 50 percent, the average was 96 FPS and the slowest
scene 73 FPS. Earlier tests showed HIGH near 33 FPS (version 0.3), a Nothing Phone (1) at 26 FPS dry
and 15 to 18 FPS in wet, dusk and night, and a Vivo phone at 46 FPS on HIGH. Wet, dusk and night cost
about a third of the speed on the weaker phones, so they are the first place to optimise.
• [DECIDED] A diagnosis-only phase is running on rendering cost. You chose new edge smoothing (a
  post filter instead of 4x MSAA, as a switch) as the first change, to start after the presets report has
  been discussed. The other options are not approved.
• [SUGGESTED] Later candidates from Claude: contact shadows, mipmaps and baked floodlights for night.
  Your own idea of stored shadows per era, time of day and car direction is undecided. Claude advised
  night sections first and the shadow atlas only once opponents exist.

3. Eras and seasons
• [DECIDED] The base game has 5 eras with two seasons each, so 10 seasons. The extended game
  adds a sixth era, making 12 seasons.
• [DECIDED] Cars change little within an era, so the player has time to adapt to each rule change.
• [DECIDED] Work focuses on eras 1 to 5 for the base game.

 Era    Years                   Character (your description)                                        Base /
                                                                                                    extended

 1      2000 to 2005 style      V10 engines, simple machines, raw engine performance, little aero   Base
                                compared with later eras

 2      2006 to 2010 style      Early V8, not very mature, aerodynamic stuff arriving               Base

 3      2011 to 2013 style      Mature V8 and mature technology, plus a KERS system                 Base

 4      2014 to 2016 style      Early hybrid systems                                                Base

 5      2017 to 2021 style      High-downforce hybrid cars                                          Base

 6      2022 to 2026 style      Ground-effect era                                                   Extended
                                                                                                    only

Specifics of each era are to be taken from the real cars and rules. The fictional game keeps its own names
throughout.

• [DECIDED] Fuel: refuelling during the race is fine in era 1, and fuel weight should matter in the
  handling.
• [OPEN] Whether era 2 has refuelling, and the exact rules for each era (tyre rules, DRS, KERS and boost
  details, pit rules).
• [SUGGESTED] Claude's earlier plan drew on 2010 as a starting year and a car list per year. That is now
  replaced by the five-era structure above. Team histories in the project notes only cover 2010 onward
  and need extending back to 2000.

4. Teams, cars and names
• [DECIDED] 11 fictional teams, the size of the 2013 grid: Thornbury, Valdoro, Nightjar, Silberwald,
  Kingsmere, Aldermoor, Vayura, Edelmatt, Falconara, Harimau and Zarya.
• [DECIDED] One name per team for the whole career. Only livery, owners and sponsors change by
  season, even where the real team was renamed. Teams that came and went in real life are covered
  by a compromise. The map is in tools/carlab/lineage.json.
• [DECIDED] Cars must look like "a 12th team in that era": heavy inspiration from real cars, but no
  copying or tracing. Dimensions and proportions match the era. Liveries evolve across eras.
• [DECIDED] Cars are made by the project's own generator (tools/carlab), with parts reused between
  teams to save resources. They are in the game since version 0.5. The 2013 cars passed a blind test
  on round 3 (two of three found, "very hard to tell"). The eight newer cars have not been through it.



• [DECIDED] Sketchfab models may be used as reference only, never in the game. Wheels are new,
  with real dimensions and a real tyre's bulge.
• [DECIDED] Liveries: the complexity and coherence of real cars, with colour schemes inspired by real
  teams. Each car has a labelled UV template so liveries are easy to edit. Kingsmere is chrome and
  Silberwald is a shiny metallic silver.
• [DECIDED] Aero parts follow the reference: vanes and fins in the body colour, bargeboards mostly bare
  carbon.
• [DECIDED] Tyres and trackside wall boards are both called Velocita (decided 2 January; lettering
  in RR2's old style). The change on the wall boards and tyres is queued for next week. Sponsors are
  fictional brands with a purpose, history and trade, with no conflicting brands on one car (rules in
  tools/carlab/brands.json).
• [OPEN] Car shapes for each of the later eras (2010 to 12, 2014 to 16, 2017 to 21, 2022 onward).
  Claude is confident for 2010 to 2021 and less for 2022 and later. You planned 2 to 3 blind-test rounds
  per era.
• [SUGGESTED] One set of car models per era (shared by all teams with different paint and details), to
  keep the download and the work down.

5. Career mode
5.1 Your wishes
• [DECIDED] You drive a career through the eras, starting in a backmarker or midfield team. Performance
  and how you handle orders decide whether you move up, stay or drop down. The team itself can grow
  stronger.
• [DECIDED] The career is not very linear. A fully linear career can be one of the playthroughs. You
  can redo a season or go back to an earlier season.
• [DECIDED] Your performance decides which opportunities you find, better or worse. If you perform well,
  the chance of a top team picking you up is very high.
• [DECIDED] You can stay with your starting team. Thanks to your results it wins more than the real
  team did, invests in a better car, and becomes very competitive in later seasons, so loyalty pays off.
• [DECIDED] The goal is to become one of the greatest Formula Apex drivers of your generation.
• [DECIDED] Seasons have 4 to 8 races, with more races in later seasons. Races are 10 to 15 laps,
  maybe 15 to 20.
• [DECIDED] Pit stops must matter, with very high tyre wear. Probably no fuel management beyond
  era 1.
• [DECIDED] Practice and qualifying work as in GRID Autosport. The team learns your tyre wear from
  your driving and suggests a setup and a pit strategy. Pit-window suggestions come from the team,
  and you can ask to pit too.
• [DECIDED] Team orders are immersive rather than strict. Radio calls cover "box box", damage and
  positions.
• [DECIDED] Random events (engine failure, overheating and so on) can be switched on or off, for all
  cars and not only yours. The chance depends on the team: hidden research and development scores
  decide how much goes into speed and how much into reliability. A fast team can be fragile, and
  bottom teams are mostly, not always, worse.
• [DECIDED] Auto DRS, auto KERS and auto boost are wanted as assists, wherever they apply to the era.

5.2 Claude's proposed structure (not approved)
• [SUGGESTED] Two scores: reputation (what other teams see, deciding offers at the end of a season)
  and trust (what your own team thinks of you, raised by following orders, finishing and giving good
  feedback).
• [SUGGESTED] Team strength moves each season with your results and with rule changes. You are
  judged against what your car can do.


• [SUGGESTED] About 60 race weekends in 10 seasons, at about 44 hours of play. Weekend: practice
  about 10 minutes, qualifying about 6, race about 23, menus and radio about 5. Races per season 4, 4,
  5, 5, 6, 6, 7, 7, 8, 8 (these figures were written for ten seasons).
• [SUGGESTED] Race length set by time, not one lap count for all tracks; a short, normal and long option.
  Save during a race, since a phone session is often interrupted.
• [OPEN] Number and choice of tracks. The PC game has six real circuits (Spa, Silverstone, Monza,
  Hungaroring, Zandvoort, Sepang), and the phone game has one so far, Ardennes Ring (from spa.trk).
• [OPEN] How going back to an earlier season works (save slots, branches, or replaying with the same
  results) and whether it affects achievements.
• [OPEN] How a 12-season extended career is sold or unlocked.

6. Driving and handling
• [DECIDED] Handling starts from RR2's car model, tuned towards a GRID Autosport mobile feel. Research
  on GRID used only public sources and observation. Nothing from GRID's code or data is used, and it is
  never reverse engineered.
• [DECIDED] You tested version 0.x and said it "feels pretty fun, looks good". The aids were "a bit too
  heavy, but I like", and were made lighter.
• [DECIDED] Tyre heat and wear must be noticeable, exaggerated if needed, yet not punish casual
  players hard. Traction control and ABS stay on as options and mostly prevent disasters. You found
  grip losses of 8 percent (hot) and 12 percent (worn) too low. The test values were raised to 15 and
  20 percent, and higher is fine.
• [DECIDED] The driving model must cover cars from every era: V10, early V8, KERS, DRS, hybrid power
  units and ground effect.
• [DECIDED] Fuel weight matters, at least in era 1.
• [SUGGESTED] Exaggerated fuel use, and the order of work: the 2013 car's feel first, then test cars from
  2010, 2014 and 2022, then one full race weekend, engineer radio, a short career, and the rest.
• [OPEN] Kerb vibration: you are unsure about it and are asking others. Version 0.6 has a louder kerb
  sound and a vibration setting of OFF, ON or NOT ON KERBS.

7. Look and low-end support
• [DECIDED] The game uses RR2's own renderer on OpenGL ES 3, with three presets (LOW, MEDIUM
  default, HIGH), weather, time of day, and a benchmark mode that reports FPS and temperature.
• [DECIDED] Cars can be judged beside real ones from the T-cam. The weathered buildings from PR 13
  are in the game.
• [DECIDED] Rendering work goes step by step: diagnose, show you the options and trade-offs, then you
  decide. No big rendering changes without that.
• [SUGGESTED] For low-end phones, keep part of the look with baked lighting and baked shadows, shared
  assets per era, and automatic choice of LOW. This means a bigger download, which you accepted.
• [OPEN] The exact difference between LOW and MEDIUM. The presets audit found that they use the
  same scene shaders and only HIGH differs. You will decide after the report.




8. Current state
 Area                      State today

 Game modes                Practice only. One track (Ardennes Ring), 11 cars of our own, 4 cameras (dynamic follow,
                           follow, T-cam, nose).

 Controls                  Touch steering wheel and buttons. No tilt.

 Menus                     Car on the left, choices scrolling on the right with the chosen one large and centred.
                           Must not look too much like GRID. Mock-ups are shown before building.

 Options                   Adjustable assists, weather, tyres, time of day, graphics preset, benchmark, vibration.

 Versions                  0.3 went to friends for testing. 0.6 has the new cars and the weathered buildings.

 Not built yet             Career, eras other than 2013-style, opponents and racing, pit stops, radio, save game,
                           more tracks.
Building and testing are described in mobile/README.md in the repository. Speed measurements are in
mobile/docs/OPTIMISATION.md.


9. Suggested order of work
All of this is a suggestion. The first item is the only one you have chosen.

 Step      Work                                                                                    Tag

 1         New edge smoothing as a switch, after the presets report has been discussed             Decided

 2         Optimise wet, dusk and night on weaker phones; support floor and automatic LOW          Suggested

 3         Handling: 2013 car's feel, tyre heat and wear, fuel weight                              Suggested

 4         Test cars for era 1, era 4 and era 6 to prove the driving model                         Suggested

 5         Opponents, pit stops and one complete race weekend                                      Suggested

 6         Engineer radio, team orders, random events                                              Suggested

 7         Short career, then the rest of eras 1 to 5                                              Suggested

 8         Extended era 6 and more tracks                                                          Open


9b. Far future
• [DECIDED] This is far off. If others show some interest in the game and the concept, you would look at
  more tracks, more eras (older F1-style eras) and eventually other racing series. None of it is
  in the base scope.

10. Risks and legal
• [OPEN] Origin of the 2013 car pack used in the PC game. Its files share names with Roblox-style
  exports and name no maker. Settle it before any sale. The phone game uses our own cars.
• [DECIDED] Sketchfab models are reference only. Many uploads carry Assetto Corsa texture names or
  say "ripped", so their "CC BY" label cannot be relied on. Nothing has been downloaded into the game.
• [OPEN] A proper trademark search for team, brand, tyre and series names is needed before any sale.
  Only web look-ups have been done. "Veloce" and "Voltara" are real companies, which is why the
  name Velocita is used on tyres and boards.
• [OPEN] Real tracks and real team looks: colours and livery styles are inspired by real teams. A
  commercial release needs a legal look at how close is too close.
• [SUGGESTED] Heat: the Pixel 8a gets hot after about 11 to 13 minutes and then drops to about 30 FPS.
  A 20-minute heat test is still needed for the 40 FPS aim when hot.




11. Open questions
 #      Question

 1      Does era 2 have refuelling, and what are the rule details of each era?

 2      How many tracks does the base game ship with, and which ones?

 3      Which car shapes for eras 1 to 6? (Reference models still to be collected.)

 4      Is the extended game a paid add-on, an unlock, or the same download?

 5      Is the game ever commercial? This affects names, cars and legal checks.

 6      Career rules for a non-linear path: how offers, team growth and going back a season are calculated
        (Claude's reputation and trust idea is a possible base).

 7      Which of LOW, MEDIUM and HIGH stays, after the presets report?





```
