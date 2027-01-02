# AGENTS.md: entry point for any coding agent (Claude Code, Codex, others)

Raylib Racers 2: a C++17 racing simulator with robot drivers and a raylib/OpenGL renderer (desktop), plus **Raylib Racers GO**, an Android game in `mobile/` using the same renderer.
You have no access to earlier conversations; everything agreed is in the repository.

## Which branch to start from
Android/phone work and all current documentation: **`claude/project-thread-hm3vje`** (PR 15's documents are merged into it). Make a branch of your own from it for a new piece of work, so that a step can be taken back. Known good game code: `2ad8d6b` (0.7.3). Desktop-only history: PRs 13 (`claude/project-thread-que13h`), 14, 4. Never start from `main` for phone work (175 commits behind).

## Read in this order
1. `HANDOFF.md`: live state, exact next steps, open problems. **Update it before you finish any session** (and after each push).
2. `docs/knowledge/README.md`: index of the knowledge base (vision, DECISIONS, architecture, status, build/test, research and benchmarks, bugs, REJECTED approaches, priorities, workflows).
3. For phone work: `mobile/README.md`, `mobile/docs/OPTIMISATION_PROGRESS.md`, `mobile/docs/OPTIMISATION.md`, `mobile/docs/audit/RENDERER_AUDIT_2027-01-02.md`.
4. Looking for a picture, dataset, plan or file? `docs/knowledge/ASSET_INDEX.md` says where it is.
5. For desktop/sim work: root `README.md`, `docs/TODO.md`, `docs/ROBOTS.md`, `docs/visual_overhaul/MASTER_PLAN.md`.

## Rules (from the owner; details in `docs/knowledge/DECISIONS.md`)
- Never merge into `main` or push there without the owner's explicit approval. Work on a branch; the Android work is on `claude/project-thread-hm3vje`. Another agent may be pushing to the same branch: `git pull --rebase`/merge before you push, never force-push, never rewrite another agent's files in flight.
- Check `docs/knowledge/REJECTED.md` and `DECISIONS.md` before proposing or reversing anything. Questions awaiting the owner are listed there; do not decide them yourself.
- Performance work: small module, a switch back, measured on a real phone (never invent or extrapolate figures; label "measured / counted / estimate"), record it in `mobile/docs/OPTIMISATION*.md`, keep the last working build working.
- Look comes before speed: less work per frame, not a worse picture. Show the owner pictures before finalising visual/UI work.
- No real-company names, ripped assets or copied GRID material in shipped content. Open-source code only if its licence allows commercial use (add to `CREDITS.md`).
- Keep personal details, tester names and credentials out of the repository. Do not commit APKs or large raw binaries (APKs live outside Git).
- The game may not say "Formula One"/"F1"; the series is "Formula Apex".
- After changing shared code (`src/core`, `apps/trackview`, `apps/viewer2`) build desktop RR2, run `ctest`, and build `mobile/` for the desktop.

## Quick commands
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && ctest --test-dir build
cmake -S mobile -B build-mobile && cmake --build build-mobile -j && ./build-mobile/rr_mobile --shot /tmp/a.png --frames 30 --drive
cmake --build build-mobile --target handling_test && ./build-mobile/handling_test
```
More: `docs/knowledge/BUILD_AND_TEST.md`. How one change is made, checked and measured: `docs/knowledge/AGENT_METHODS.md`. APK, adb and phone tests: `docs/knowledge/PHONE_LAB.md` (needs the owner's laptop with the Pixel 8a on USB; an agent in the cloud cannot do it).

## Conventions
- Commit messages: imperative summary, what and why; add the agent's own co-author/session trailer if your tool requires one. `[skip ci]` is used for doc-only or non-APK commits.
- Docs: each topic in one file; update the matching `docs/knowledge/*.md` in the same commit as the change. Dates as YYYY-MM-DD; figures with commit, device, conditions.
