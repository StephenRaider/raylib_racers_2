# Venues: what stands beside the road

Everything round a circuit that is not the road (stands and crowds, hoardings, fences, the pit building, trees set back
behind them) is built by the viewer from `feature` lines. They are drawing only: the simulation never sees them.

Code: `apps/trackview/venue.cpp` (the kit), `track_features.cpp` (buildings, skylines), `track_scene.cpp` (trees, see [Trees](#trees)).
Pictures: `assets/venues/kit/`, drawn by `tools/make_venue_atlas.py FONT_DIR OUT_DIR` (brands are invented; the fonts are
OFL families from Google Fonts, rendered only, not shipped).
The advertising boards can be replaced one by one with the PNGs in `assets/branding/` (see its README).

## Venue files

`tracks/*.trk` must stay byte-identical (competition fairness), so a circuit is dressed in

    assets/venues/<slug>.venue

`<slug>` is the track's `name` line in lower case, with every run of anything but a-z and 0-9 turned into one `_`:
"Autodromo Monzetta" -> `autodromo_monzetta.venue`. No file is fine. Lines are the track file's syntax, `#` starts a comment:

    feature KIND left|right|both S0 S1 [arguments]

S0 and S1 are metres round the lap; a span may wrap the line (`5480 330`), and `0 LENGTH` is the whole lap. The lines are
added after the track file's own. A bad line is reported on stderr with its number and skipped. Arguments are numbers, or a
brand (`veloce_y veloce_k nordwind_g nordwind_w apex_b apex_w rr2_r rr2_k solaria_w aurelia_n kestrel_t orbis_o fontana_g
voltara_v meridio_w`), `mixed`, or a colour (`white red blue green yellow grey black orange lightblue`).

## A circuit's own look: `style`

Lines of a venue file that do not place anything (all optional; the last of a kind wins):

    style kerbs COLOUR COLOUR [COLOUR ...]   # the 2.5 m blocks in turn; red white when not given
    style runoff COLOUR [COLOUR ...]         # painted bands, 1.7 m each, behind the kerb from every corner's apex to 45 m past its end,
                                             # on the outside, where no `paint` line has seen to it and not in the pits
    style grass DRY FARMLAND LONG            # -0.2 lush .. 0.25 parched; hedged fields beyond 45 m 0..1; uncut 0..1
    style turf R G B                         # the grass colour (linear)
    style buildings 2 [LOOK]                 # the weathered buildings (buildings.cpp): every kind below that is a building, and the pit
                                             # building in LOOK 0..9 (kPits in venue.cpp: cladding, colours, fins or louvres); 1 or no
                                             # line: the plain ones

It is paint only: kerb shape, grip and surfaces stay the track file's.

| Circuit | Kerbs | Landmark |
|---|---|---|
| Highmoor Ridge | blue white | stone viaduct over the road at 2560; heather, dry-stone walls, sheep |
| Circuit Raylib | blue yellow | arched footbridge at 560, observation tower inside turn 1 |
| Silverfield | red white blue | runway remains, hangars and tower, parked transports, blade-roofed pits |
| Magyar Park | green white red | castle over the bowl at 2052, a second at 860, vineyards |
| Brands Lane | green white | white windmill inside the last bend |
| Oval | black yellow | curved light masts over the banking, tower in the infield, tunnel portal at 1355 |
| Kuala Speedway | green yellow | leaf roofs, at the pits and the last sweep; lakes |
| Autodromo Monzetta | red white, green run-off | the old concrete banking, 3160 to 3560 |
| Ardennes Ring | red yellow | ruined keep behind the stand at 1850 |
| Dunes of Zandhoek | orange white | lighthouses at 3560 and 1840 |

Every track also gets, unless it asks for the kind itself: a roofed stand and fence opposite the pits, a gantry at the line,
a paddock, marshals at the corners and tyre walls at the slow ones. The line `feature nodefaults both 0 0` turns these off.
The pit building always follows the pit lane.

## Kinds

Arguments in order, defaults in brackets. *Setback* is metres beyond the barrier.

| Kind | Arguments | What |
|---|---|---|
| `grandstand` | rows (8), setback (6), style (1 from 6 rows, else 0), fill (0.93), unused (the shirt colours follow the circuit: `Kit::following` in venue.cpp), brand (mixed) | style 0 open, 1 roofed, 2 scaffold; 0.82 m a row plus 1.3 m |
| `crowd` | from (6), to (16), people a m2 (0.5), unused (the shirt colours follow the circuit: `Kit::following` in venue.cpp) | standing on the ground between two setbacks |
| `hoarding` | brand (mixed), mount (0), height (1), pool of brands... | mount 0 on the barrier's face, 1 standing behind and above it; `mixed` changes brand every 8 to 16 boards |
| `fence` | height (4) | posts every 4 m, leaning top, blended wire mesh |
| `tyrewall` | rows (2), height (1.05), belt (0 white/red, 1 white/blue, 2 black) | takes the barrier's place, outwards from its face |
| `tecpro` | scheme (0, 1) | plastic blocks, likewise |
| `marshal` | spacing (250) | awning, marshals, light panel, extinguishers |
| `gantry`, `bridge` | brand (rr2_r), height | at S0, use `both`; the gantry carries the start lights |
| `poles` | spacing (45), setback (3), height (9), kind (0 lamps, 1 loudspeakers) | |
| `screen` | setback (14), degrees turned towards the cars (0) | at S0 |
| `tvtower` | setback (3.5), height (6), spacing (one only) | scaffold, camera, operator |
| `timingtower` | setback (6), height (22) | at S0 |
| `serviceroad` | setback (7), width (4.2) | |
| `parking` | setback (30), rows (2), fill (0.85) | |
| `trucks` `tents` `containers` `cones` `flags` | setback (12), spacing | one row |
| `crane` | setback (6) | telehandler and two marshals, at S0 |
| `brakeboards` | | 150, 100, 50 before corners under 110 m radius |
| `paint` | from (1.3), to (2.8), colour (green) | painted ground, metres beyond the tarmac edge |
| `banking` | setback (60), height (8) | an old banked concrete track on pillars |
| `paddock` | | lorries and motorhomes behind the garages (pit side) |
| `building` | height (12), setback (14), depth (16) | |
| `skyline` | distance (900), height (60), style | |
| `forest` | density (1), setback, share of park trees (0) | with a setback: mown grass up to it, thinner 50 m behind it |
| `clearing` | | no trees; later `forest`/`clearing` lines win |
| `palms` | setback (14), depth (30), spacing (9) | oil-palm plantation in rows (`TrackScene::buildTrees`; the next seven are in `venue_b.cpp`) |
| `vines` | setback (20), depth (30) | vineyard rows along the road |
| `village` | setback (60), depth (50), spacing (16) | houses with tiled roofs, now and then a church |
| `offices` | setback (70), depth (40), spacing (55) | flat-roofed blocks with window bands |
| `leafroof` | setback (6), rows (14) | leaf-shaped membranes on masts over a `grandstand` given the same numbers |
| `floodlight` | setback (26), height (34), spacing (180) | lattice light towers |
| `flagstand` | | the starter's stand at S0 |
| `drain` | setback (5) | open concrete drainage channel |
| `bank`, `concrete` | height (8) / - | raised land; concrete wall instead of armco |

### Ground beyond the fences, and landmarks (`venue_a.cpp`)

Placed by hashed noise: fixed for a file, irregular to the eye, denser near the fence. Each checks `clearOf()` and keeps off
stands, roads and woods; single objects also keep off each other. Blended ground strokes cast no shadows. S1 must not be
smaller than S0 (that is a span over the start line).

| Kind | Arguments | What |
|---|---|---|
| `lane` | setback (12), setback at the end, width (3.4), surface (1), winding (1.4) | 0 tarmac, 1 gravel, 2 farm track with ruts, 3 concrete. A span under 40 m with two setbacks runs away from the road |
| `patches` | setback (12), depth (40), spacing (22), size (7), what (0) | 0 worn earth, 1 heather, 2 bracken, 3 dry grass, 4 lush grass, 5 gravel, 6 gorse; 1, 2 and 6 with low bushes |
| `depot` | setback (9), spacing (150; one in a shorter span) | a yard on gravel: two to four circuit vehicles, a cabin or container, a pile of something |
| `scatter` | setback (8), depth (45), spacing (26), what (0) | single things: 0 vehicles, cabins, containers, toilets, tyres, blocks, heaps; 1 sheep, bales, tractors |
| `earthbank` | setback (10), height (3), width (14) | grassed bank with a path on its crest |
| `pond` | setback (25), length (22), width (12) (radii) | level water in an earth rim, reeds; left out where the ground falls over 3.5 m |
| `stonewall` | setback (9), height (1.1), setback at the end | as before; with the third number it runs across the fields |
| `viaduct` | height (17), length each way (150), turn (12) | `both`, at S0: arches over the road, piers beyond the barriers |
| `archbridge` | height (7.2), rise (17), r, g, b | `both`, at S0: footbridge hung from one arch, stairs 3 m behind the barriers |
| `spire` | setback (30), height (48), r, g, b | tower with three saucers |
| `windmill` `lighthouse` `castle` | setback (35, 45, 90), height (15, 30, 13) | at S0 |
| `banklights` | setback (2.5), height (26), spacing (42) | curved masts leaning over the road |
| `tunnel` | setback (15) | portal and lane; lower the land with stepped `bank` lines of -2 -4 -6 |
| `runway` | setback (50), turn (20), length (300), width (36) | cracked concrete bays, faded paint; bays near the track are left out |
| `aircraft` | setback (30), turn (25), scale (1) | parked four-engined transport, 30 m across |

## Trees

`forest`, `clearing` and a track's own woodland say *where* trees stand; this says *which*. Four groups are mixed separately:

| Group | Stands |
|---|---|
| `forest` | in woods: the share of a `forest` line that is not park trees, and the woodland away from the track |
| `park` | the park share (last argument) of a `forest` line |
| `single` | alone in the open |
| `scrub` | undergrowth along the fences and bushes in the open |

Species (`assets/scenery/species/trees.json`; metres are the range of heights):

| Name | What | Height |
|---|---|---|
| `oak` | broad, round, dense park tree | 13-20 |
| `lime` | taller, egg-shaped, lighter green; also passes for a plane or a beech | 15-24 |
| `poplar` | Lombardy column | 18-28 |
| `cypress` | thin dark column | 9-16 |
| `fir` | forest conifer with a bare lower trunk | 16-25 |
| `spruce` | young conifer, branches to the ground | 8-14 |
| `pine` | Scots pine, bare trunk, high open crown | 15-24 |
| `palm` | feather palm | 9-16 |
| `raintree` | wide, flat-topped tropical tree | 12-19 |
| `holmoak` | low, gnarled, grey-green Mediterranean tree | 6-10 |
| `laurel`, `scrub` | round green bush; dry, twiggy one | 1-3 |
| `hedge` | clipped hedge, 1.9 m high, only through `trees hedge` | 1.9 |

`assets/scenery/species/mixes.json` holds the mixes: `default`, then one entry per `scenery` word of the track files
(`forest`, `parkland`, `tropical`, ...), then entries by a track's full name (`Magyar Park`); later ones replace the groups
they name. A venue file overrides them with lines of its own (they do not start with `feature`):

    trees GROUP [left|right|both S0 S1] SPECIES WEIGHT [SPECIES WEIGHT ...]
    trees hedge left|right|both S0 S1 [SETBACK (8)]

    trees forest oak 3 lime 4 poplar 1               # the whole circuit
    trees park right 1200 2400 pine 1                # only here (S0 S1 = 0 0: the whole lap); the last line wins
    trees hedge left 600 820 12                      # a clipped hedge 12 m behind the barrier

Wide crowns are planted further apart, and none reaches over the fence. A tree has about 300 to 480 triangles (palm 850,
bushes 150) up to 105 m, 14 beyond, and 6 in the shadow maps. `tools/bake_trees.py CACHE_DIR` makes all of it from Poly Haven's
CC0 plants; add a species in its `species()`. The legacy viewer `rr_viewer` still uses `assets/scenery/trees`.

## Keeping clear of the road

All placement goes through one rule, `TrackScene::clearOf(point, margin)`: the nearest stretch of track, whichever it is,
must have its barrier at least `margin` nearer than the point. So a deep stand cannot land on a neighbouring straight: the
sections that do not fit are left out, with a message when nothing is left. The only things on the road side are the
4 to 7 cm of a hoarding or tyre-wall face, painted ground, the beams of gantries and bridges (over 6 m up) and the pit wall's own stands.

`RR_VENUE_STATS=1 rr_viewer2 --track X ...` prints each part's cost and lists anything low found inside a barrier.

## Dressing a new circuit

1. Print the corners (`Track::turns()`) and look at a few frames of the TV and helicopter cameras.
2. `clearing both 0 LENGTH`, then `forest` lines with a 22 to 45 m setback where the real place has trees.
3. Fence and hoardings all round: long runs, two to four brands a sector. `mixed 0 0.95 a a b` makes `a` the main one.
4. Stands on the outside of slow corners and along the main straight; crowd banks and tents in the gaps.
5. Tyre walls or blocks where cars would hit; marshals, brake boards, screens, poles.
6. Fill what is still bare: `lane` along and across the infield, `depot` at the corners, `scatter` and `patches` between; one landmark; `style`.
7. TV cameras sit 2.4 m inside the barrier every 220 m from 60 m, on the outside of the bend. `renderer2.cpp` only
   knows the track file's bridges, so keep a venue file's bridge 25 m from those spots.

## Cost

Merged per 300 m of track into at most seven meshes. Single people are not drawn beyond 260 m (their rows still are),
posts beyond 420 m, fence mesh beyond 600 m, and posts are left out of the far shadows. The whole of Monza is about 390 k
triangles, and the heaviest, Kuala Speedway with its palms, about 545 k (budget: 550 k); a TV view pays about 0.2 M, a helicopter view 0.5 M over all passes, for 40 to 80 more draw calls.
