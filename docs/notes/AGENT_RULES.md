# Rules for implementing agents
- You work only in your own clone, the directory your task names (cd there first; it has no remote). Change only what your task needs; other agents change other parts of the same files, so keep diffs
  small and local, and do not reformat. Commit locally on its branch when done (end the message with
  `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>` and `Claude-Session: https://claude.ai/code/session_016KPT6Y2fyPxLCdiuybtLJE`). Never push, never touch /home/user/rr2, never contact anyone.
- Code style: like the surrounding code; short plain-English comments that say why. Phone-only differences in shared code go under `#if defined(RR_ES3)`;
  the desktop game must not change at all.
- Build: `cmake -S mobile -B <yourdir>/build-m -DFETCHCONTENT_SOURCE_DIR_RAYLIB=/tmp/bm/_deps/raylib-src` and
  `cmake --build ... -j2`. The machine has 4 cores shared by five agents: never more than -j2, at most two test runs at a time, small pictures, few frames.
- Run: `/tmp/runb.sh BINARY DATADIR NAME args...` gives /tmp/s/NAME.png and .log (use NAMES with your own prefix). Data: /tmp/rra (make your own copy if you
  change data: `python3 mobile/tools/collect_assets.py DIR`). /tmp/rr_base is the unchanged game for before/after pictures. Useful:
  `--drive --autopilot --quality 1 --weather 0..5 --time 0..2 --frames 4 --start-s METRES --speed 50 --size 960x432 --prof`, `--cam 0..3`, `--screen N`.
  The desktop here draws in software: its times say nothing about the phone; counts and pictures do.
- Check with your own eyes (Read the png) that the picture stays right in dry, wet and night. Owner's order: "Prioritise looks over performance".
- Never change vehicle dynamics. No GPL code. Record sources and licences.
- Final message, at most 350 words: what changed (files), the commit id and branch, counts before/after, what the pictures show, risks, how to switch it off or
  measure it on the phone, sources and licences. Say plainly what is unverified.
