"""Sums up a --lab run. python3 mobile/tools/lab_report.py NAME.csv [--json OUT]
Each turn is set against "as it is" in the same round, between the two nearest such turns, so that the phone's heat weighs on both alike.
saved: how many ms a frame less than as it is; +-: half the spread of that between the rounds; sure: it is more than that and than 0.15 ms."""
import json, re, sys, statistics as st


def read(path):
    for l in open(path, encoding="utf-8", errors="replace"):
        if l.startswith("# SHADER TROUBLE"):
            print(l[2:].strip(), file=sys.stderr)
    names, rows = None, []
    for l in open(path, encoding="utf-8", errors="replace"):  # (test and pass names may hold commas)
        if l.startswith("row,"):
            names = l.strip().split(",")
        m = re.match(r"(\d+),([^,]*),(.*?),((?: [^,]*=[^,]*)?),(\d+),([01]),(\d+),(.*)$", l.strip("\r\n"))
        if m and names:
            rest = m[8].split(",", len(names) - 8)
            rows.append(dict(zip(names, [*m.groups()[:7], *rest])))
    return [r for r in rows if r.get("passes_ms") is not None]


def summary(rows):
    out = []
    for place in dict.fromkeys(r["place"] for r in rows):
        mine = [r for r in rows if r["place"] == place]
        tests = {}
        for rnd in dict.fromkeys(r["round"] for r in mine):
            turns = [r for r in mine if r["round"] == rnd]
            if turns[0]["timers"] == "1":
                continue
            base = [(i, float(r["median_ms"]), float(r["main_cpu_ms"])) for i, r in enumerate(turns) if r["test"] == "as it is"]
            for i, r in enumerate(turns):
                before = [b for b in base if b[0] <= i and not (r["test"] == "as it is" and b[0] == i)]
                after = [b for b in base if b[0] >= i and not (r["test"] == "as it is" and b[0] == i)]
                near = ([before[-1]] if before else []) + ([after[0]] if after else [])
                if near:
                    tests.setdefault(r["test"], []).append((st.mean(b[1] for b in near) - float(r["median_ms"]), r, 100 - 100 * float(r["median_ms"]) / st.mean(b[1] for b in near)))
        timed = {}
        for r in mine:
            if r["timers"] == "1" and r["passes_ms"]:
                n = max(1, int(r["frames"]))
                timed.setdefault(r["test"], []).append({k: float(v) / n for k, v in (p.split("=") for p in r["passes_ms"].split(";"))})
        for name, got in tests.items():
            saved = [g[0] for g in got]
            f = lambda k: st.mean(float(g[1][k]) for g in got)
            spread = (max(saved) - min(saved)) / 2
            passes = {k: st.median(t.get(k, 0) for t in timed[name]) for k in timed[name][0]} if name in timed else {}
            out.append(dict(place=place, test=name, changes=got[0][1]["changes"].strip(), turns=len(got), median=st.median(float(g[1]["median_ms"]) for g in got), mean=f("mean_ms"), p95=f("p95_ms"), p99=f("p99_ms"), saved=st.median(saved), spread=spread, percent=st.median(g[2] for g in got), percents=[round(g[2], 1) for g in got],
                            sure=abs(st.median(saved)) > max(spread, 0.15), cpu=f("main_cpu_ms"), gpu=sum(passes.values()), passes=passes, draws=f("draws_scene"), draws_shadow=f("draws_shadow"), ktris=f("ktris_scene"), ktris_shadow=f("ktris_shadow"),
                            materials=f("materials"), lights=int(got[0][1]["lights"]), memory=f("memory_mb"), battery=f("battery_c"), heat=max(int(g[1]["thermal"]) for g in got)))
    return out


if __name__ == "__main__":
    rows = summary(read(sys.argv[1]))
    if "--json" in sys.argv:
        json.dump(rows, open(sys.argv[sys.argv.index("--json") + 1], "w"), indent=1)
    was = None
    for r in rows:
        if r["place"] != was:
            was = r["place"]
            print(f"\n{was}\n{'test':28}{'median':>8}{'p95':>7}{'p99':>7}{'saved':>7}{'+-':>6}{'%':>6}  {'cpu':>5}{'gpu':>6}{'draws':>7}{'ktris':>7}{'shadow':>7}")
        print(f"{r['test'][:27]:28}{r['median']:8.2f}{r['p95']:7.2f}{r['p99']:7.2f}{r['saved']:7.2f}{r['spread']:6.2f}{r['percent']:6.1f}{' *' if r['sure'] else '  '}{r['cpu']:5.1f}{r['gpu']:6.2f}{r['draws']:7.0f}{r['ktris']:7.0f}{r['ktris_shadow']:7.0f}")
