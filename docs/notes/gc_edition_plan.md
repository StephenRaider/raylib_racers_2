# General Championship (GC) edition: design discussion

Status: discussion only, nothing built. Based on the repo at `main` (eacf5c6) plus PR #2 (10 stats, 50 points), which is still open.

## What already exists and can be reused

| Need | Already in the repo |
|---|---|
| A grid of teams with 2 drivers each, team stats, bots | `Lineup` / `LineupTeam` / `LineupDriver` (`src/core/championship.hpp`), saved as JSON. `Lineup::entry(id)` builds a car with the team's stats. |
| Championship, standings, races | `Championship` + `rr_race --championship ... --lineup ...`. |
| Bots from other people, safely | `docs/COMPETITION.md`: collect source, build it yourself, run with `--sandbox --cpu-cap 2`. Linux uses seccomp, Windows low-integrity job. `rr_bothost` also sets a memory limit. |
| Stat validation | `parseDevelopment` rejects unknown keys, stats outside 0 to 10 and totals over the budget (50 in PR #2). |
| Custom liveries | `livery.png` (2048x2048, template in `livery_template.png`) next to a car's `car.json` is loaded by viewer2; stock models are `assets/cars/f1_2013_01..11` plus the Mercedes in any colour. |

So the GC edition is mostly a new loader plus a new front end, not new simulation work.

## Proposed layout

```
gc/
  gc.json                  rules for the whole event (stat budget, CPU cap, laps, calendar)
  teams/
    <team_id>.zip          what people send you; the viewer reads these directly
    <team_id>/             or an already unzipped folder (same contents)
  cache/                   generated: unpacked zips, built bot libraries (not committed)
```

Inside one submission:

```
team.json
livery_1.png               2048x2048, car 1
livery_2.png               2048x2048, car 2
bots/
  alpha/                   source for driver 1 (.c/.cpp, headers)
  beta/                    source for driver 2 (copy of alpha is fine; see below)
```

`team.json`:

```json
{
  "gc_version": 1,
  "team": "Scuderia Example",
  "short": "EXA",
  "car_model": "Mercedes",
  "stats": "top_speed=7,downforce=6,tyre=4,kers=6,drs=5,gearbox=5,handling=5,engine_power=5,brakes=4,pit_crew=3",
  "drivers": [
    { "name": "A. Driver", "number": 7,  "livery": "livery_1.png", "bot": "bots/alpha", "params": "" },
    { "name": "B. Driver", "number": 77, "livery": "livery_2.png", "bot": "bots/beta",  "params": "" }
  ],
  "robot_abi": 14,
  "contact": "name or email"
}
```

Notes on the fields:

- `car_model` is a name from a fixed list (the Mercedes or one of the 11 stock 2013 cars by team name). An unknown name is a validation error, not a silent fallback. Two teams may pick the same car, since the liveries differ.
- `driver.bot` lets both drivers point at the same folder, so nobody needs to copy it. The "repeat the folder with different names" idea also works, but names should live in `team.json`, not in folder names.
- Stats use the same `key=n` strings as `Lineup`, so they go straight into `LineupTeam.stats`.

## What you missed (recommended additions)

1. **Team name, short code and driver names.** The timing tower and standings need them. `Lineup` already has name fields.
2. **Race numbers must be unique across the whole event**, not just within a team. The loader should reject a clash and say who clashed with whom. Range 1 to 99.
3. **Is the number painted on the livery or stamped by the sim?** Today `teams.json` has a `number_stamp` for the old car. Decide this once. Recommendation: submitters paint nothing on the number panels and the sim stamps the number from `team.json`; otherwise a number in the manifest can disagree with the picture.
4. **Bot API version.** The host loads ABI 2 and later, so older bots still work. Record the ABI so you can warn about bots that cannot see the VSC/yellow flags (ABI 14).
5. **Bot parameters** (`params` string), since `create()` takes one.
6. **Starting tyre and fuel preference** are optional and already exist in `EntrySpec`; probably leave to the bot.
7. **Rules version.** The stat list and budget may change (PR #2 changes both). `gc_version` in the manifest, plus `gc.json` holding the budget, means old zips fail with a clear message instead of silently getting different stats.
8. **Licence and contact**, so you know whose code you are running. A one-line "I wrote this" is enough.
9. **A check tool for submitters** (below). This is the biggest thing for "as fast and simple as possible".
10. **Late changes.** Decide whether resubmitting replaces the team (same `team_id`, newest wins) so a fixed bot does not create a duplicate.

## Validation and the submitter check

One command, usable by submitters before they send and by you on arrival: `rr_gc_check team.zip`.

It would:

1. Read `team.json`; check every field above, the car name, number range and uniqueness, driver count (exactly 2).
2. Check stats with `parseDevelopment` against `gc.json` (reject unknown or retired keys such as `fuel_efficiency`).
3. Check both liveries: PNG, exactly 2048x2048, size cap (say 8 MB), no alpha surprises.
4. Build each bot (below) and report compiler errors.
5. Run each bot for a short sandboxed smoke race alone on a fixed track with the real CPU cap, and report crashes, hangs, `cpu_max_ms` and overruns.

Submitters get the check as part of a small SDK zip: `robot_api.h`, `bots/common/*.h`, `docs/ROBOTS.md`, a sample team folder, `livery_template.png`. Identical output on your machine and theirs means no surprises on race day.

## Bots: source only

Bots are C or C++ compiled to a shared library against `rr/robot_api.h`. There are no scripts in the sense of Python or Lua. Recommendation: **accept source only**, as `COMPETITION.md` already says. Never accept a prebuilt `.so`/`.dll`.

Build: the current CMake globs `bots/*/`. For GC, the importer compiles each `teams/<id>/bots/<name>` itself into `cache/bots/<team_id>__<bot>.so` (the team prefix avoids two teams who both call their folder `bot` clashing). This can be a CMake glob over `gc/teams/*/bots/*/` or a direct compiler call; a direct call is simpler and lets the check tool use identical flags.

Python or other languages: not possible today. It would be a new bot host (the pipe protocol in `bot_protocol.hpp` is already language-neutral in spirit, but it carries raw C structs). Treat as a later option, not part of this.

## Safety and limits

Running strangers' code is the real risk. What protects you:

- **Run time (strong on Linux).** `--sandbox` already blocks files, sockets, processes and threads with seccomp, caps memory with `RLIMIT_AS`, and retires cars that hang or overrun the CPU cap. On **Windows** the sandbox is weaker: it can still read files the user can read. You are on Windows (`D:\...`), so for the real event run the races in WSL, a VM, or Windows Sandbox, not on your main profile.
- **Build time (not covered by the sandbox).** Compiling hostile source can run code via compiler/linker features and can `#include` any file on the machine (leaking it into the binary). Mitigations, cheap to cheap-ish: compile inside the same throwaway VM or container; reject `#include` of absolute or `..` paths and `asm`/`.incbin`; compile with only the SDK include path; skim the diff. Treat this as "read the code, as COMPETITION.md says" plus a throwaway machine.
- **Zip safety.** Reject entries with `..` or absolute paths (zip-slip), cap total unpacked size (say 50 MB) and file count, allow only the expected file types (`.c .cpp .h .hpp .png .json .txt`).
- **Limits to put in `gc.json`:** `cpu_cap_ms` 2 (the existing default), memory cap, source size cap per bot, and the existing 10 s limit on `create()`.
- **Determinism.** The same zips and settings give the same result, so any dispute can be replayed.

## How big is the change

Rough sizes, assuming reuse of existing code:

| Piece | Size | Notes |
|---|---|---|
| `gc.json` and `team.json` parsing, validation, `rr_gc_check` | small to medium | New file in `src/core`; reuses `mini_json`, `parseDevelopment`. |
| Zip reading | small | Add one public-domain zip reader (miniz), or require unzipped folders at first. |
| Building bot sources into the cache | small | Compiler call or CMake glob; mostly path handling. |
| Producing a `Lineup` plus per-slot livery and model from the teams folder | small | `Lineup` already carries teams, stats and drivers; the slots need the livery file and car model per team. |
| `GC_Race_viewer` | medium | Best built as a thin mode of `rr_viewer2` (team list page, pick teams, track and laps, race, standings) rather than a new program. The race, HUD and championship code is reused whole. |
| Dropping the testing mode and built-in bots in GC | small | A flag that hides those menu rows. |

Largest unknown: whether viewer2's menu can show cars with a livery PNG per car that is not inside `assets/cars`. `CarRender` loads `livery.png` from the car's own folder, so the GC loader would point it at the cache copy. This needs a small change, not a redesign.

## Recommended defaults

- Source-only bots, built by the importer in the cache folder; submitters run `rr_gc_check` first.
- Both zips and unzipped folders accepted in `gc/teams/`; resubmitting the same `team_id` replaces the team.
- Exactly 2 drivers per team, unique numbers 1 to 99 across the event, numbers stamped by the sim.
- Stat budget and per-stat range taken from `specs/development.json` at the time of the event (50 points after PR #2), and recorded in `gc.json`.
- `--sandbox --cpu-cap 2`, races run in a throwaway Linux environment.
- GC viewer shows only GC teams; no testing mode, no built-in bots unless packaged as a team.

## Questions that change the design

1. **Who builds the bots: you, or the submitters?** Source-only (recommended) is safest. Prebuilt binaries would be easier for you but cannot be inspected.
2. **Where will the real races run?** If it must be your Windows machine with no VM, the sandbox is weaker and the review step becomes essential.
3. **Do you want submitters to be able to see each other's teams before race day?** (Affects whether the viewer shows stats and car names, or only names and liveries.)

---

## Decisions after the discussion (built in the GC folder of the repo)

- Driver names are `<short> 1` and `<short> 2` (`MEC 1`, `MEC 2`); no driver names or contact in the manifest.
- Model ids: sauber, mercedes, redbull, forceindia, lotus, williams, mclaren, ferrari, tororosso, caterham, marussia.
- Numbers are painted on the livery by the team; the manifest number is used for the timing tower. Unique across the event.
- Bots are compiled on the hosting PC from source (`GC/Build_GC.bat`); compiled files are rejected.
- A championship stores a SHA-256 of every team's files and becomes INVALID for good if any file changes.
- Submissions are private: `GC/teams` and `GC/submissions` are git-ignored.
