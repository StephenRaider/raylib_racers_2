# Raw lab and benchmark data (Pixel 8a unless stated)

Copied read-only from the owner's laptop (`D:\rrgo\mobile\docs\lab`) on 2027-01-02, data files only. Pictures are not copied: the raw shot folders (`presets/raw_shots_*`, `presets/raw_dust`, `modules/shots`, about 100 MB) stay on the laptop in `D:\rrgo`; `presets/shots` (in Git) holds the ones used in the reports.
How to read them: `python3 mobile/tools/lab_report.py NAME.csv`; method in `mobile/README.md` ("The lab"). Look for SHADER TROUBLE in any CSV before trusting it. Phone temperature is in the run logs; compare within one file, not across.

| Path | What | Build |
|---|---|---|
| `main.csv`, `sections.csv`, `full_cool.csv`, `compare_*_0.6.txt` | cost decomposition (report in `docs/knowledge/reports/cost_decomposition_2027-01-01.md`) | 0.6 |
| `presets/*` | LOW/MEDIUM/HIGH comparison, steps, shots, dust, meminfo | 0.6 |
| `modules/{edges,mips,light,trees}_q*.csv` | modules A, B, E/C, D measured (`_q0/1/2` = graphics level) | APK 01-03 |
| `bench_04`, `bench_05` | runs of 2 Jan: 00_baseline start, `grid` list with 05_grid at q0/q1, shots | 05_grid (0.7.1) |
| `bench_06/*` | 2 Jan 11:59-12:10 IST runs: `grid2_q1`, `floor_q0/q1` (lists `grid2`, `floor`), `d_A1..d_C2` (paired A/B/C runs, order A1 B1 C1 C2 B2 A2), on 0.7.2; `run.log` has times and temperatures. **Not yet analysed in the docs**; the optimisation thread is still running tests there (more files may follow on the laptop). | 0.7.2 |
Update 2027-01-02 (Codex reconciliation): the `bench_06` row above describes the initial snapshot. The later LOW/HIGH/one-car logs, LOW `grid2` and later floor runs are already tracked here through `72b6015`. Results have been analysed in `../OPTIMISATION_PROGRESS.md`, under APK 06. Do not treat them as missing or still in progress.

Edge-smoothing caveat: anything labelled FINE/QUICK before 0.7.2 ran with no smoothing (see `docs/knowledge/BUGS_AND_LIMITS.md`).
