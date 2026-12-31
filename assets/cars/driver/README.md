# Driver

- Title: "Race Car Driver - Low Poly"
- Author: tomkart (https://sketchfab.com/tomkart)
- Source: https://sketchfab.com/3d-models/race-car-driver-low-poly-0fedfae53537473ba2ee3d9b722e0c66
- Licence: CC BY 4.0, https://creativecommons.org/licenses/by/4.0/

Changes made (by `tools/make_driver.py`, from the 1k-texture GLB):

- legs, hips, gloves and face picture left out; trunk leaned back, arms bent and shortened to sit in the cockpit;
- triangles curved and subdivided (6,124 for the driver, 128 for each forearm), merged into three meshes;
- every brand mark on the overalls and the helmet painted over (the gloves, which had more, are not used);
- the pictures turned into one mask of colour weights, `driver_mask.png` (R first colour, G second colour, B accent,
  A white), from which the viewer paints each team's helmet and overalls.

The gloves on the steering wheel are the game's own. Without these files the viewer draws its home-made driver.
