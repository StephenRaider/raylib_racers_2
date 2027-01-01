# carlab: our own racing cars, built from design figures

    pip install numpy scipy pillow scikit-image shapely xatlas fast-simplification trimesh embreex
    CARLAB_FONTS=/path/to/fonts python3 build.py thornbury 2013 OUT_DIR      # about 15 s; --quick for a half-size picture

Writes a car folder as the viewers read it (`body.glb`, `drs_flap.glb`, `wheel_front.glb`, `wheel_rear.glb`, `car.json`,
`livery_default.png`). To try one, put it in place of an `assets/cars/f1_2013_NN` folder and take that folder's lines out of
`assets/packed.txt`.

| File | What it holds |
|---|---|
| `regs.py` | a generation: what the rules fix, and the average figures every design starts from |
| `dna/TEAM.json` | a team: colours, philosophy, livery language, tendencies, and for each generation the figures it changes |
| `body.py` | nose, tub, airbox, engine cover and sidepods as distance fields that flow into each other, then a light mesh |
| `parts.py` | wings, floor, bargeboards, suspension, mirrors, steering wheel, wheels |
| `paint.py` | badges, partners' names and the liveries, painted by place on the car rather than on a flat sheet |
| `build.py` | puts it together: unwraps, bakes the soft shadows into the paint, writes the files |

Nothing is taken from another model: every shape is made here from figures. No real team, sponsor or maker appears, and names
still need a proper trademark search before a release. Looks change nothing in the physics.

A new team is a new DNA file and a livery function in `paint.py`; a new generation is another entry in `regs.py`, and the parts
its rules ask for (a halo, tunnels under the floor).

Fonts (Google Fonts, all under the SIL Open Font License, not in the repository): Archivo Black, Audiowide, Barlow Condensed
ExtraBold Italic, Cinzel, Montserrat, Playfair Display, Racing Sans One, Saira Condensed Black. File names as in `paint.py`.
