# How GRID Autosport mobile's menus, race start and HUD look

Notes from watching public gameplay videos frame by frame (2026-12-31). We copy the layout ideas and the
flow, not their artwork, logos, icons or fonts.

Videos: NEWP6-OZPnM (Custom Edition, full first run), ZQOQ_E3xbcY (Formula quick race, wheel touch),
bab-oiKoVyM (settings), mwjUM01C9bU (Feral's controls trailer), OLEnyq5dviM (wheel touch settings),
tzAbccO3S38 (1080p HUD). Text: Feral's Android FAQ.

## Every menu screen
- Black. The top 40% shows a real 3D car in a dark studio, slowly turning, lit from above. It fades to black below.
- Under it, centred: the screen's title in wide, spaced capitals with a white hairline under it.
- Then ONE horizontal carousel. The chosen item is always in the middle, bright white, with its name under it.
  Neighbours are dim grey (about 25%) and have no name.
- A short red hairline under the name, one line of grey description, a white hairline under that.
- Small outlined buttons at the bottom centre (INSTRUCTIONS, RANDOMISE, CHANGE ROUTE, VIEW DETAILS).
- Bottom left: a round "back" arrow. Bottom right: a round tick, only where something is confirmed.
- No boxes, panels, tabs or lists. One question a screen.
- Tapping a neighbour slides it to the middle; tapping the middle one enters it.
- Going in: the old text vanishes, the two hairlines stay, then the new text fades in (about 0.25 s). The car never stops turning.

## Flow
Main menu > Race type > Discipline > Class > Track (outlines as the carousel) > Livery (the car above changes)
> "NEXT EVENT" card > loading card (track name, outline, length)
> trackside shots with a black panel at the left third: track, layout, session, then the grid list
> fade to black > straight into the car on the grid, controls shown as ghosted hints for a moment > 3, 2, 1 in small thin figures > go.

## Difficulty / assists
Levels as a carousel (Rookie, ... , Custom) with VIEW DETAILS. "Custom difficulty" is again a carousel, one aid each:
damage, transmission, handling assist, ABS, TC, stability, racing line, camera. The name shows its state
("TRACTION CONTROL - ON"); tapping the middle one changes it; the text below explains it.

## Pause
The race, greyed out, stays in the top third; the same carousel below: continue, quit, restart, controls, options...

## HUD (all thin white, no boxes)
- Top left: position / session, small rows under it. Under that, the track map as a short white line that follows the car.
- Top right: lap 01/03, TIME and LAP in small figures; camera button in the corner.
- Right, about 45% down: an open rev arc with red at the end; speed large inside, unit, odometer, gear below.
- Wheel touch: a white, slightly see-through steering wheel at the lower left (centre about 18% across, radius about 14% of the height).
- Accelerator: a green ring at the lower right, filled by how far the throttle is pressed. Brake: a red ring at the upper right.
- Arrow touch: two small circles with arrows at the lower left.
- Pause and flashback: round outlined buttons at the bottom, left and right of the car.
- Racing line: green chevrons on the road, yellow and red where to brake.

## Cameras seen
Far chase, near chase, bonnet, cockpit, front wing/nose, T-cam. The chase camera sits low; the car fills about a third of the width.
