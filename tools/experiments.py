"""Runs the final checks and the three experiment groups, and checks every run.

Run from the repository root after `make`:  python3 tools/experiments.py
Writes results/<name>/run<i>/ and results/medians.csv.
"""
import csv
import pathlib
import shutil
import statistics
import subprocess
import sys
import tempfile

RUNS = 3
ROOT = pathlib.Path("results")

G = ["--mode", "multi", "--board", "global"]
LIGHT = ["--input", "workloads/light.csv", "--mode", "slots", "--board", "global",
         "--readers", "0", "--queue", "4", "--slots", "3"]
BOARD = ["--mode", "multi", "--readers", "6"]

EXPERIMENTS = {
    "q1": ["--input", "workloads/burst.csv", "--queue", "1", "--workers", "8",
           "--mode", "slots", "--board", "global"],
    "w1": LIGHT + ["--workers", "1"],
    "w4": LIGHT + ["--workers", "4"],
    "w8": LIGHT + ["--workers", "8"],
    "gpu1": ["--input", "workloads/gpu_busy.csv", *G, "--gpu", "1"],
    "gpu2": ["--input", "workloads/gpu_busy.csv", *G, "--gpu", "2"],
    "cpu16": ["--input", "workloads/gpu_busy.csv", *G, "--gpu", "1", "--cpu", "16"],
    "mixed": ["--input", "workloads/mixed.csv", "--mode", "multi", "--board", "rw"],
    "global15": BOARD + ["--board", "global", "--read-ms", "15"],
    "rw15": BOARD + ["--board", "rw", "--read-ms", "15"],
    "global0": BOARD + ["--board", "global", "--read-ms", "0"],
    "rw0": BOARD + ["--board", "rw", "--read-ms", "0"],
}

# Final checks from the spec (run once each).
CHECKS = {
    "empty": ["--input", "workloads/empty.csv"],
    "invalid": ["--input", "workloads/invalid.csv"],
    "queue1": ["--queue", "1"],
    "gpu0": ["--input", "workloads/invalid.csv", "--gpu", "0"],
}

METRICS = ["completed", "elapsed_ms", "full_elapsed_ms", "throughput", "mean_queue_ms",
           "mean_resource_ms", "mean_commit_wait_ms", "reads", "bad_reads"]


def read_csv(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def option(args, name, default):
    return args[args.index(name) + 1] if name in args else default


def require(ok, name, what):
    if not ok:
        sys.exit(f"CHECK FAILED in {name}: {what}")


def check_run(name, args, out):
    """Compares one run's output with its input and settings."""
    summary = read_csv(out / "summary.csv")[0]
    results = read_csv(out / "results.csv")
    events = read_csv(out / "events.csv")
    jobs = read_csv(option(args, "--input", "workloads/mixed.csv"))
    cap = {k: int(summary[k]) for k in ("cpu", "mem", "gpu")}

    feasible = {j["id"] for j in jobs if all(int(j[k]) <= cap[k] for k in cap)}
    require(sorted(r["id"] for r in results) == sorted(feasible), name, "judged ids")
    require(int(summary["input"]) == int(summary["rejected"]) + int(summary["completed"]),
            name, "input != rejected + completed")
    require(int(summary["completed"]) == len(results), name, "completed != result rows")
    require(int(summary["accepted"]) == sum(int(r["accepted"]) for r in results), name, "accepted")
    require(int(summary["bad_reads"]) == 0, name, "bad reads")

    times = [float(e["time_ms"]) for e in events]
    require(times == sorted(times), name, "event times decrease")
    slots, queue = int(summary["slots"]), int(summary["queue"])
    used = [0, 0, 0]
    for e in events:
        kind, a = e["event"], int(e["a"])
        if kind in ("enqueue", "dequeue"):
            require(0 <= a <= queue, name, "queue size")
        elif kind.startswith("slot_"):
            require(0 <= a <= slots, name, "slot count")
        elif kind.startswith("resource_"):
            used = [a, int(e["b"]), int(e["c"])]
            require(all(0 <= u <= c for u, c in zip(used, cap.values())), name, "resource usage")
        elif kind.startswith(("read_", "write_")):
            writing, waiting = int(e["b"]), int(e["c"])
            require(writing in (0, 1) and not (writing and a), name, "writer not alone")
            if summary["board"] == "global":
                require(a <= 1 and waiting == 0, name, "global board overlap")
            elif kind == "read_enter":
                require(waiting == 0, name, "reader passed a waiting writer")
    require(used == [0, 0, 0], name, "resources not released")
    return summary, results, events


def run(name, args, out):
    shutil.rmtree(out, ignore_errors=True)
    done = subprocess.run(["./minijudge", *args, "--out", str(out)],
                          capture_output=True, text=True, timeout=120)
    require(done.returncode == 0, name, done.stderr)
    return check_run(name, args, out)


def measure(name, args, out):
    summary, results, events = run(name, args, out)
    row = {m: float(summary[m]) for m in METRICS}
    row["max_readers"] = max((int(e["a"]) for e in events if e["event"] == "read_enter"), default=0)
    for label, need in (("light", ("1", "2", "0")), ("heavy", ("2", "6", "1"))):
        waits = [float(r["resource_ms"]) for r in results if (r["cpu"], r["mem"], r["gpu"]) == need]
        row[f"{label}_resource_ms"] = statistics.mean(waits) if waits else 0
    return row


def main():
    ROOT.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name, args in CHECKS.items():
            run(name, args, ROOT / "checks" / name)
            print(f"check {name}: ok")
        bad = pathlib.Path(tmp) / "bad.csv"
        bad.write_text("id,user,cpu,mem,gpu,duration_ms,accepted\n1,1,1,1,0,5,1\n1,1,1,1,0,5,1\n")
        done = subprocess.run(["./minijudge", "--input", str(bad), "--out", tmp], capture_output=True)
        require(done.returncode != 0, "duplicate id", "exit code was 0")
        print("check duplicate id: ok")

    medians = []
    for name, args in EXPERIMENTS.items():
        rows = [measure(name, args, ROOT / name / f"run{i}") for i in range(1, RUNS + 1)]
        median = {key: round(statistics.median(r[key] for r in rows), 3) for key in rows[0]}
        medians.append({"experiment": name, **median})
        print(f"{name}: elapsed={median['elapsed_ms']} ms, throughput={median['throughput']}/s")

    with open(ROOT / "medians.csv", "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(medians[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(medians)


if __name__ == "__main__":
    main()
