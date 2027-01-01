"""Recompute both providers' medians from a rerun or verify the published data."""
import csv
import math
from pathlib import Path
from statistics import median
import struct
import sys

HERE = Path(__file__).resolve().parent
WORKERS = (1, 2, 4, 5, 6)
PROFILES = {"fixed": "Fixed order", "td7": "Automatic + TD7",
            "airline-td7": "Airline + TD7", "fixed-td7": "Fixed order + TD7",
            "fixed-calendar": "Fixed order + supplied weekdays"}
CASES = [(series, method, preset)
         for method, templates in (("perX13", "rsa0 rsa1 rsa2c rsa3 rsa4 rsa5c"),
                                   ("perTramo", "rsa0 rsa1 rsa2 rsa3 rsa4 rsa5 rsafull"))
         for preset in [*templates.split(), *PROFILES] for series in ("AT", "HR")]


def read(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_replay_manifest():
    """Require one fingerprint for every native fit and every projected comparison."""
    expected = set()
    for case in CASES:
        filename = "-".join(case) + ".rds"
        for provider in ("r", "openblas"):
            expected.add(f"baseline/{provider}/{filename}")
        if case[2] in PROFILES:
            for provider in ("r", "openblas", "java"):
                expected.add(f"capture/{provider}/{filename}")
    for line in (HERE / "replay.sha256").read_text().splitlines():
        digest, filename = line.split("  ", 1)
        require(len(digest) == 64 and all(c in "0123456789abcdef" for c in digest), filename)
        require(filename in expected, f"Unexpected or duplicate snapshot {filename}")
        expected.remove(filename)
    require(not expected, f"Missing snapshots {sorted(expected)}")


def summarize(rows):
    groups = {}
    for row in rows:
        case = row["series"], row["method"], row["preset"]
        provider = row["provider"]
        n = int(row["workers"])
        elapsed = float(row["ms"])
        key = case, provider, n
        require(case in CASES and row["id"] == "-".join(case), case)
        require(row["lane"] == ("java" if provider == "java" else "native"), key)
        require(math.isfinite(elapsed) and elapsed > 0, key)
        times = groups.setdefault(key, {})
        i = int(row["iteration"])
        require(i in range(1, 6) and i not in times, (key, i))
        times[i] = elapsed
    require(len(groups) == 506 and len(rows) == 2530, "Incomplete benchmark")
    result = []
    for provider in ("r", "openblas"):
        for case in CASES:
            times = [median(groups[case, provider, n].values()) for n in WORKERS]
            java = median(groups[case, "java", 1].values())
            entry = dict(zip(("series", "method", "preset"), case))
            entry["provider"] = provider
            entry.update({f"native{n}_ms": round(t, 4) for n, t in zip(WORKERS, times)})
            entry["java1_ms"] = round(java, 4)
            entry["fastest_workers"] = WORKERS[times.index(min(times))]
            entry["best_speedup_over_one"] = round(times[0] / min(times), 4)
            result.append(entry)
    return result


def write(path, rows):
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys(), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def ranges(samples):
    groups = {}
    for row in samples:
        key = tuple(row[k] for k in ("series", "method", "preset", "provider", "workers"))
        groups.setdefault(key, []).append(float(row["ms"]))
    return [dict(series=s, method=m, preset=p, provider=b, workers=n,
                 min_ms=round(min(ts), 4), median_ms=round(median(ts), 4), max_ms=round(max(ts), 4))
            for (s, m, p, b, n), ts in groups.items()]


def check_java(folder):
    expected = {(f"{s}-{m}-{p}", b) for s, m, p in CASES if p in PROFILES
                for b in ("r", "openblas")}
    fields = {key: {} for key in expected}
    for row in read(folder / "java-fields.csv"):
        key = row["id"], row["provider"]
        require(key in expected and row["field"] not in fields[key], key)
        require(0 <= int(row["bitwise"]) <= int(row["equal"]) <= int(row["n"]), key)
        require(0 <= float(row["scaled"]) < 1e-8, key)
        fields[key][row["field"]] = row
    names = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday (derived)"]
    days = {key: {} for key in expected}
    for row in read(folder / "java-weekdays.csv"):
        key = row["id"], row["provider"]
        day = row["weekday"]
        require(key in expected and day not in days[key], key)
        x, y = float(row["native"]), float(row["java"])
        same = struct.pack(">d", x) == struct.pack(">d", y)
        require(math.isfinite(x) and math.isfinite(y) and str(same).upper() == row["bitwise"], key)
        require(math.isclose(abs(x - y), float(row["abs_error"]), rel_tol=1e-14), key)
        days[key][day] = same
    pairs = read(folder / "java-comparison.csv")
    require(len(pairs) == len(expected), "Wrong reference pair count")
    for row in pairs:
        key = row["id"], row["provider"]
        require(key in expected, key)
        expected.remove(key)
        group = fields[key]
        for column, source in (("values", "n"), ("bitwise", "bitwise"), ("equal", "equal")):
            require(int(row[column]) == sum(int(f[source]) for f in group.values()), key)
        require(float(row["max_scaled"]) == max(float(f["scaled"]) for f in group.values()), key)
        require(row["all_identical"] == str(row["values"] == row["bitwise"]).upper(), key)
        sa = group["sa"]
        require(row["sa_identical"] == str(sa["n"] == sa["bitwise"]).upper(), key)
        require(row["sa_max_abs"] == sa["max_abs"], key)
        require(list(days[key]) == ([] if row["id"].endswith("-fixed") else names), key)
        require(len(days[key]) == int(row["weekdays"]), key)
        require(sum(days[key].values()) == int(row["weekday_equal"]), key)
        if days[key]:
            require(group["weekday.Coef"]["bitwise"] == row["weekday_equal"], key)
            require(group["weekday.Coef"]["n"] == row["weekdays"], key)
    require(not expected, expected)


def table(rows, method):
    out = ["| Preset | Eurostat series | " + "".join(
        f"Kalos {n} thread{'s' if n != 1 else ''} (ms) | " for n in WORKERS) + "Java (ms) |",
        "| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |"]
    for entry in rows:
        if entry["provider"] != "openblas" or entry["method"] != method:
            continue
        name = PROFILES.get(entry["preset"], "RSA" + entry["preset"][3:])
        label = "AT industry" if entry["series"] == "AT" else "HR aviation"
        values = [entry[f"native{n}_ms"] for n in WORKERS] + [entry["java1_ms"]]
        out.append(f"| {name} | {label} | " + " | ".join(f"{t:,.1f}" for t in values) + " |")
    return "\n".join(out)


if __name__ == "__main__":
    if len(sys.argv) == 2:
        folder = Path(sys.argv[1])
        samples = []
        for provider in ("r", "openblas", "java"):
            for n in (WORKERS if provider != "java" else (1,)):
                name = "r-java1" if provider == "java" else f"{provider}-native{n}"
                for row in read(folder / f"{name}.csv"):
                    require(int(row["workers"]) == n, name)
                    samples.append(dict(row, provider=provider))
        actual = summarize(samples)
        check_java(folder)
        write(folder / "samples.csv", samples)
        write(folder / "summary.csv", ranges(samples))
        write(folder / "presets.csv", actual)
        for method in ("perX13", "perTramo"):
            print(table(actual, method))
    else:
        check_replay_manifest()
        samples = read(HERE / "samples.csv")
        actual = summarize(samples)
        check_java(HERE)
        require([{k: str(v) for k, v in row.items()} for row in ranges(samples)]
                == read(HERE / "summary.csv"), "Published ranges differ from the samples")
        archived = read(HERE / "presets.csv")
        require([{k: str(v) for k, v in row.items()} for row in actual] == archived,
                "Published medians differ from the samples")
        readme = (HERE.parents[2] / "README.md").read_text()
        for method in ("perX13", "perTramo"):
            require(table(actual, method) in readme, f"Stale {method} table in the Kalos README")
        print("Verified 2,530 samples, 92 provider rows, 40 Java comparisons and both Kalos README tables.")
