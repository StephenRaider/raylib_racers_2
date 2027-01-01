# carlab: our own racing cars, built from design figures

    pip install numpy scipy pillow scikit-image shapely xatlas fast-simplification trimesh embreex
    CARLAB_FONTS=/path/to/fonts python3 build.py thornbury 2013 OUT_DIR      # about 15 s; --quick for a half-size picture

Writes a car folder as the viewers read it (`body.glb`, `drs_flap.glb`, `wheel_front.glb`, `wheel_rear.glb`, `car.json`,
`livery_default.png`; with `--template` also `livery_template.png`). `--borrowed-wheels` writes no wheels. The phone game's cars are these files, in `mobile/cars/f1_2013_01` to `11`; after a change copy them there and pack the textures again (`mobile/README.md`).

| File | What it holds |
|---|---|
| `regs.py` | a generation: what the rules fix, and the average figures every design starts from |
| `dna/TEAM.json` | a team: colours, philosophy, livery language, tendencies, and for each generation the figures it changes |
| `body.py` | nose, tub, airbox, engine cover and sidepods as distance fields that flow into each other, then a light mesh |
| `parts.py` | wings, floor, bargeboards, suspension, mirrors, steering wheel, wheels |
| `paint.py` | badges, partners' names and the liveries, painted by place on the car rather than on a flat sheet |
| `liveries.py` | one function a team and year; `finish()` lays the sponsors for the plainer ones |
| `brands.json` | the brand book: what each firm does, its history, its rivals. `build.py` stops if a car breaks its rules |
| `lineage.json` | one name per team from 2010 to 2026: owners, colours, whose path it follows |
| `sheet.py` | the livery sheet: where every panel lies, and the template to paint over |
| `build.py` | puts it together: unwraps, bakes the soft shadows into the paint, writes the files |

Dimensions and proportions follow the eleven 2013 cars in `assets/cars`, which were measured and looked at for it; no mesh, picture or
logo of theirs is used: every shape is made here from figures. No real team, sponsor or maker appears, and names
still need a proper trademark search before a release. Looks change nothing in the physics.

## The livery sheet

Both flanks whole, upright and the right way round at the top, then the car from above, then wings and small parts by group, each
with its name on the template. One scale for all (379 texels a metre at 2048), only the underside and hidden faces at half. Left and
right are separate. Flanks and top lie in the same place on every car, so a livery can be carried over; the small parts move about.

A new team is a new DNA file and a livery function in `liveries.py`; a new generation is another entry in `regs.py`, and the parts
its rules ask for (a halo, tunnels under the floor).

Fonts (Google Fonts, all under the SIL Open Font License, not in the repository): Archivo Black, Audiowide, Barlow Condensed
ExtraBold Italic, Cinzel, Montserrat, Playfair Display, Racing Sans One, Saira Condensed Black. File names as in `paint.py`.
