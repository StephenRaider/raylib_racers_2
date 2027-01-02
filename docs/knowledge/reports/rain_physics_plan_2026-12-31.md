> Condensed copy of a private claude.ai plan ("Rain physics and wet tyres: plan", 2026-12-31). The owner chose "stage 1 first"; stage 1 is built in PR 14 (`claude/rain-physics`). Grip numbers are starting values to tune, not measurements.

Rain was only a picture: a wet race drove like a dry one. The plan makes water take grip away, adds intermediate and full-wet tyres, and lets the right tyre at the right time decide the race.

- Grip: every wheel loses grip with water depth under it, by tyre. Tyres: intermediates for damp, full wets for real rain; on a dry road both overheat and wear fast; slicks cool in the wet. Weather: rain can start, strengthen, stop, dry during a race; picture follows the race's water level. Rules: two-compound rule dropped in a wet race; DRS stays off. Robots: told rain, water level, grip; can pit for both new tyres.

| Tyre | Dry | Damp | Wet (1 mm) | Very wet (3 mm) |
|---|---|---|---|---|
| Soft | 1.05 | 0.75 | 0.45 | 0.25 |
| Medium | 1.00 | 0.72 | 0.42 | 0.22 |
| Hard | 0.965 | 0.70 | 0.40 | 0.20 |
| Intermediate | 0.92 | 0.95 | 0.85 | 0.55 |
| Full wet | 0.85 | 0.90 | 0.95 | 0.80 |
(1.00 = new medium on dry road.)

Stages (each raced before the next): 1 Rain that matters (one track-wide water level, both new tyres, robot info, robots driving and pitting for it, weather choice in menu); 2 Drying line (water tracked in small patches like rubber; cars dry the racing line; rain washes rubber away); 3 Forecast and standing water (uncertain forecast, puddles/aquaplaning, slippery wet kerbs and grass).
Unchanged: dry races identical to today (automatic test compares); existing robots still load (stay on slicks in wet); weather comes from the race seed (fair); approved picture (overcast, rain, spray) unchanged.
Owner's choices: how far to go first (recommended stage 1 only, chosen); how hard rain is on slicks (recommended the table: slicks in real rain nearly undriveable).
