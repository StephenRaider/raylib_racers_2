# Project knowledge base (agent-independent)

Written for any coding agent (Claude Code, OpenAI Codex, others) or person entering this repository with no access to earlier conversations.
Start with `/AGENTS.md`, then `/HANDOFF.md` (what is happening right now). These files hold what does not change every day.

| File | What it holds |
|---|---|
| [VISION.md](VISION.md) | What the products are, for whom, design philosophy |
| [DECISIONS.md](DECISIONS.md) | Decisions the owner has made (do not undo) and questions awaiting the owner |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Code layout: simulation core, robots, renderer, Android game |
| [STATUS.md](STATUS.md) | What is built, in which branch/PR, what is not |
| [BUILD_AND_TEST.md](BUILD_AND_TEST.md) | How to build, test, measure on a phone |
| [AGENT_METHODS.md](AGENT_METHODS.md) | The loop for one change: build, pictures, finding faults, measuring honestly |
| [PHONE_LAB.md](PHONE_LAB.md) | The laptop and the phone: building the APK, adb commands, running and reading tests |
| [RESEARCH_AND_BENCHMARKS.md](RESEARCH_AND_BENCHMARKS.md) | Research done, references, where optimisation findings and raw data live |
| [CURRENT_STATE_RECONCILIATION_2027-01-02.md](CURRENT_STATE_RECONCILIATION_2027-01-02.md) | Codex audit of handoff versus code, current APK evidence, measured baseline and proposed car/shadow/baking modules |
| [BUGS_AND_LIMITS.md](BUGS_AND_LIMITS.md) | Known bugs, regressions, limitations |
| [REJECTED.md](REJECTED.md) | Approaches tried or refused, and why |
| [PRIORITIES.md](PRIORITIES.md) | Current priorities and outstanding tasks |
| [WORKFLOWS.md](WORKFLOWS.md) | Asset generation, modelling, livery, texture, terrain workflows |
| [ASSET_INDEX.md](ASSET_INDEX.md) | Index of every image, dataset, audio file and note: in Git, project folder, laptop |
| [GAME_SCOPE.md](GAME_SCOPE.md) | The owner's scope document for the phone game (tags DECIDED / SUGGESTED / OPEN); PDF in `reference/` |
| [reports/](reports/) | Copies of the claude.ai reports: cost decomposition, presets, performance, career plan, team and brand book, rain physics plan (the audit is in `mobile/docs/audit/`) |

Maintenance rule: when you learn something a later agent would otherwise have to rediscover (a decision, a failed approach, a measurement, a bug), write it
into the matching file in the same commit as the work. Keep figures tied to a commit, a device and a date; never invent or extrapolate a figure
(the owner insists: "measured" and "expected" stay apart). Keep private personal details, names of friends/testers and credentials out of the repository.
