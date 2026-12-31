#!/usr/bin/env python3
"""Run the same fixed-seed races with two rr_race binaries and compare them byte for byte.

    tools/check_race_integrity.py OLD/rr_race NEW/rr_race [--laps 3] [--seed 12345] [-- extra rr_race args]

Each binary loads the robots and tracks that belong to its own build. On every track an 8-car mixed
field races; the results JSON and one telemetry CSV per car are compared. The only fields ignored are
the JSON's wall-clock measurements: wall_time, cpu_avg_ms and cpu_max_ms. Exit status: 0 all equal,
1 a difference, 2 a race failed to run.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

TRACKS = ["brands", "circuit", "highmoor", "hungaroring", "monza",
          "oval", "sepang", "silverstone", "spa", "zandvoort"]
BOTS = ["racingline", "dave", "spongebob", "granny", "gapfollow", "simple", "racingline", "gapfollow"]
WALL_CLOCK = re.compile(rb'"(wall_time|cpu_avg_ms|cpu_max_ms)": [-+0-9.eE]+')


def race(binary, track, args, work):
    """Returns {file name: bytes} for one race."""
    os.makedirs(work)
    cmd = [binary, "--track", track, "--laps", str(args.laps), "--seed", str(args.seed),
           "--noise", str(args.noise), "--quiet", "--json", "results.json", "--telemetry", "tel"]
    for bot in BOTS:
        cmd += ["--car", bot]
    cmd += args.extra
    run = subprocess.run(cmd, cwd=work, capture_output=True, timeout=900)
    if run.returncode != 0:
        raise RuntimeError(run.stderr.decode(errors="replace").strip() or "exit %d" % run.returncode)
    files = {"stdout": run.stdout}
    with open(os.path.join(work, "results.json"), "rb") as f:
        files["results.json"] = WALL_CLOCK.sub(rb'"\1": 0', f.read())
    for name in sorted(os.listdir(os.path.join(work, "tel"))):
        with open(os.path.join(work, "tel", name), "rb") as f:
            files["tel/" + name] = f.read()
    return files


def first_difference(a, b):
    la, lb = a.split(b"\n"), b.split(b"\n")
    for i, (x, y) in enumerate(zip(la, lb)):
        if x != y:
            return "line %d" % (i + 1)
    return "length %d vs %d lines" % (len(la), len(lb))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("old")
    ap.add_argument("new")
    ap.add_argument("--laps", type=int, default=3)
    ap.add_argument("--seed", type=int, default=12345)
    ap.add_argument("--noise", type=float, default=0.01, help="range-finder noise, so the seed matters")
    ap.add_argument("--tracks", default=",".join(TRACKS))
    argv = sys.argv[1:]
    extra = []
    if "--" in argv:
        i = argv.index("--")
        argv, extra = argv[:i], argv[i + 1:]
    args = ap.parse_args(argv)
    args.extra = extra
    old, new = os.path.abspath(args.old), os.path.abspath(args.new)

    bad = failed = 0
    print("%-12s %-6s %8s %10s  %s" % ("track", "result", "files", "tel rows", "detail"))
    with tempfile.TemporaryDirectory(prefix="rr_integrity_") as tmp:
        for track in args.tracks.split(","):
            try:
                a = race(old, track, args, os.path.join(tmp, track, "old"))
                b = race(new, track, args, os.path.join(tmp, track, "new"))
            except (RuntimeError, OSError, subprocess.TimeoutExpired) as e:
                failed += 1
                print("%-12s ERROR  %s" % (track, e), flush=True)
                continue
            diffs = []
            for name in sorted(set(a) | set(b)):
                if name not in a or name not in b:
                    diffs.append(name + " only in one run")
                elif a[name] != b[name]:
                    diffs.append(name + " " + first_difference(a[name], b[name]))
            rows = sum(v.count(b"\n") - 1 for k, v in b.items() if k.startswith("tel/"))
            if rows <= 0 or sum(k.startswith("tel/") for k in b) != len(BOTS):
                diffs.append("telemetry missing")
            bad += bool(diffs)
            print("%-12s %-6s %8d %10d  %s" % (track, "FAIL" if diffs else "PASS", len(b), rows,
                                               "; ".join(diffs[:3])), flush=True)
    print("%d track(s) differ, %d failed to run" % (bad, failed))
    return 2 if failed else 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
