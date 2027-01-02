# Counters used for the audit of 2 January 2027
- `counters.patch`: applies to a4e0419 (`git apply`). Prints `AUDIT` lines: what was looked at, left out (distance, frustum, hidden) and drawn, per kind; triangles of each car part.
- `gl_counter.c`: `gcc -shared -fPIC -o aud.so gl_counter.c -ldl`, then `LD_PRELOAD`. Counts the GL calls per section of the frame.
Not part of the game.
