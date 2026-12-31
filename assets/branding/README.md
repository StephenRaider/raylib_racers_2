# Boards round the circuits: put your own logos here

Every advertising board, stand fascia, footbridge and start gantry shows one of these 15 pictures. Replace a file, keep its
name, restart the viewer: no code, no build. The brands that ship are invented.

- **Shape:** 5:1, for example 1280 x 256 PNG. Any other shape is fitted whole and centred on the colour of its top left
  pixel (white if that is transparent), so a plain logo works too. Shown at 640 x 128: use large, bold lettering.
- **One circuit only:** `assets/branding/<circuit>/<name>.png` wins over the common file; `<circuit>` is the name of its file
  in `assets/venues`, for example `assets/branding/kuala_speedway/rr2_r.png`.
- **Deleted file:** the built-in picture of that board is shown.
- **Same logo on several boards:** copy it to several names.

| File | Where |
|---|---|
| `rr2_r` | the event's own board: footbridges, start gantry, big screens' headers and hoardings. **Put the event's name here** |
| `rr2_k` | the same, dark |
| `veloce_y`, `veloce_k` | the most used hoarding, yellow and black |
| `nordwind_g`, `nordwind_w` | the second most used, green and white |
| `apex_b`, `apex_w` | blue and white |
| `solaria_w` `aurelia_n` `kestrel_t` `orbis_o` `fontana_g` `voltara_v` `meridio_w` | mixed runs of hoardings and stands |

Which board stands where is in `assets/venues/<circuit>.venue`. Logos on the cars are separate: a team's own `livery.png`
replaces them, and the stock designs are drawn by `tools/make_liveries.py`. Use only logos you may use.
The pictures here were made for this project by `tools/make_venue_atlas.py`.
