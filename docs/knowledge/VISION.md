---
name: Vision and design philosophy
---
# Vision

The repository holds one simulation core and two products that share it:

1. **Raylib Racers 2 (RR2), desktop.** A fast TORCS-style racing simulator for testing driving algorithms. Cars are driven by *robots*
   (shared libraries reading sensors, returning steering/throttle/brake). Headless races run at hundreds of times real time; a raylib 3D
   viewer (`rr_viewer2`) shows them. Goal of RR2 over Raylib Racers 1 (tag `v1.0`): new features and much better graphics (3D tracks with hills and
   banking, PBR renderer, 2013 F1 cars, broadcast-style cameras and HUD, weather).
2. **Raylib Racers GO (Android, `mobile/`), working title.** A phone racing game drawn by RR2's own renderer on OpenGL ES 3. Today: practice mode, one
   track (Ardennes Ring = `spa.trk`), 11 fictional 2013-style teams. Intended future: a career in the fictional series **"Formula Apex"** across
   five to six eras (about 2000-2026 style cars), simple GRID Autosport-mobile-like menus and controls, an "arcade pro" feel.
   Never use the words "Formula One" or "F1" in the game. F1 cars only for the foreseeable future.
3. **General Championship (GC) edition** (PR 4, branch `claude/project-thread-4hz3vp`): a later edition swapping the fake trackside sponsors for real
   ones (the owner's institute and event). Real names must stay out of the base program; fake sponsors must stay easy to replace.

## Design philosophy (the owner's words, condensed)
- Quality per millisecond, not FPS at any price. The owner wants *less work per frame* (bake, share, reuse), not lower quality.
- Look: realistic broadcast feel. Overcast looks are "perfect". Flat or pasted-on effects are disliked (spray volumetric, rain in the scene, not an overlay);
  keep effects cheap. Weathered, not clean, buildings. Thin spray rather than dense.
- Handling on the phone: "arcade pro", not realistic. Tyre heat and wear must be noticeable (exaggerated if needed) but never punish casual players; ABS/TC
  and assists adjustable; aids "a bit heavy" was fine, lighter since f9e6d8f. No tilt steering; an on-screen steering wheel that feels really good.
- The phone game must run on weak phones (floor: 30 FPS on LOW on phones about half as fast as a Pixel 8a) and look good on the Pixel 8a (benchmark device).
- Menus: car on the left, choices scrolling vertically on the right, chosen one large and centred. Must not look too much like GRID's. Mock-ups before building.
- Sources: public sources and black-box observation only. Never reverse engineer GRID or any game; never use ripped assets; open-source code only with licences
  allowing commercial use (the game may be sold later; do a trademark search before any sale).
- Work style: small, separate, switchable modules; each compiled, checked, committed, pushed, with a way back; never break the last working build.
