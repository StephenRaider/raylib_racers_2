# Optimisation ledger
Pixel 8a (Tensor G3, Mali-G715), medium graphics, uncapped, ten-scene benchmark (`--benchmark 12`) or `--compare 3`. Targets (owner, 2027-01-01): 50-60 FPS in the
clear, 30-60 in rain, at night and in the heaviest scenes, never under 30; then looks go before speed. Baseline build: f9e6d8f; roll back with git.

FPS by build (temperatures differ, so small differences mean nothing):

| Scene | f9e6d8f | 2badfcd | c3aef46 |
|---|---|---|---|
| Clear day | 43.0 | 41.2 | 56.1 |
| Partly cloudy | 39.5 | 40.9 | 45.0 |
| Overcast | 38.4 | 42.1 | 42.5 |
| Damp | 19.6 | 35.0 | 37.1 |
| Rain | 15.9 | 33.5 | 33.2 |
| Heavy rain | 12.4 | 33.5 | 41.1 |
| Clear dusk | 14.8 | 36.5 | 37.6 |
| Rain, dusk | 12.9 | 32.8 | 33.8 |
| Clear night | 18.6 | 35.8 | 39.3 |
| Heavy rain, night | 16.2 | 33.0 | 34.9 |

| What | Bottleneck | Measured | Looks | Decision |
|---|---|---|---|---|
| Cheaper wet road, spray, floodlights, 4-tap car shadow (651a626) | pixels in wet and dark scenes | with 2badfcd: wet and dark scenes 1.8 to 2.7 times as fast (phone also cooler) | near identical | kept |
| Picture 65%, edge-directed upscaler (2badfcd) | pixels | upscaler costs 1.2 ms over a plain stretch | crisper edges | kept |
| 32-bit light, R11F_G11F_B10F (2badfcd) | bandwidth | 0.7 ms slower than RGBA16F (noise is about as large) | same | measure again |
| Levels of detail for trees, land, buildings (c3aef46) | triangles: 1.63 M to 0.61 M a frame | clear day 41 to 56 FPS | trees blotchy near the road: being revised | revised |
| Track map as one ribbon | 2300 draw calls a frame, not counted by --prof | - | same | to be measured |
| MSAA off | tile work | 2.4 to 3.3 ms | shimmer | rejected for now: looks first |
| Motion blur off | - | nothing | - | rejected |
