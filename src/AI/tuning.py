"""Replay the tuning and matchup experiments using a built majorca-arena."""

import argparse
import csv
import math
import statistics
import subprocess
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# Disable the new tenpai bonus when replaying the original experiments.
BASE = "balanced:1:1:1:0"
LOW_UKEIRE = "balanced:1:1:0.55:0"
LOW_CAUTION = "balanced:0.55:1:1:0"

# Each seed is one block of four rotations. Compare against the first label.
BATCHES = {
    "screenA": (3100, 64, [BASE, LOW_CAUTION, "balanced:1:0.5:1:0", "balanced:1:1:1.7:0"]),
    "screenB": (3100, 64, [BASE, "balanced:1.65:1:1:0", "balanced:1:1.8:1:0", LOW_UKEIRE]),
    "confirm": (7200, 128, [BASE, BASE, LOW_UKEIRE, LOW_UKEIRE]),
    "mixed": (8400, 64, [BASE, "attack", LOW_UKEIRE, "efficiency"]),
    "caution": (9000, 192, [BASE, BASE, LOW_CAUTION, LOW_CAUTION]),
    "replicate": (10000, 384, [BASE, BASE, LOW_CAUTION, LOW_CAUTION]),
}


# Two copies per policy in adjacent seats keep all four rotations distinct.
# On mixed tables duplicate each profile in turn, facing its other copy.
A, B, D = "aggressive", "balanced", "defensive"
MATCHUPS = {
    "AB": (22100, 112, [A, A, B, B]),
    "AD": (22100, 112, [A, A, D, D]),
    "BD": (22100, 112, [B, B, D, D]),
    "mixedA": (23100, 64, [A, B, A, D]),
    "mixedB": (23100, 64, [B, A, B, D]),
    "mixedD": (23100, 64, [D, A, D, B]),
}


def play(arena, batch, seed, lineup):
    red = seed >= 3132 if batch.startswith("screen") else seed % 2 == 1
    args = [arena, "--seed", str(seed), "--players", *lineup]
    if red:
        args.append("--red")
    lines = subprocess.check_output(args, text=True).splitlines()
    rows = list(csv.DictReader(lines[1:]))  # First line is arena metadata.
    if [r["style"] for r in rows] != list(dict.fromkeys(lineup)):
        raise ValueError(f"Unexpected results for {batch}, seed {seed}")
    return [dict(group=batch, seed=seed, red=int(red), lineup=" ".join(lineup), **r)
            for r in rows]


def summarize(rows, name=None):
    # Keep all rotations and all tables sharing a seed in one observation.
    places = defaultdict(lambda: defaultdict(list))
    for row in rows:
        places[row["style"]][row["seed"]].extend(
            [float(row["avg_place"])] * int(row["entries"]))
    for label, group in places.items():
        for seed, values in group.items():
            group[seed] = statistics.mean(values)
        if name:
            own = [r for r in rows if r["style"] == label]
            hands = sum(int(r["hands"]) for r in own)

            def rate(key):
                count = sum(round(float(r[key]) * int(r["hands"]) / 100) for r in own)
                return 100 * count / hands

            print(f"{name} {label:12} placement {statistics.mean(group.values()):.3f}  "
                  f"win % {rate('wins_pct'):.2f}  Ron losses/100 {rate('ron_losses_per_100'):.2f}")
    reference = rows[0]["style"]
    base = places[reference]
    for label, group in places.items():
        if label == reference:
            continue
        delta = [group[seed] - base[seed] for seed in base]
        se = statistics.stdev(delta) / math.sqrt(len(delta))
        print(f"{name or rows[0]['group']:10} {label:22} n={len(delta):3}  "
              f"placement difference vs {reference} {statistics.mean(delta):+.4f}  SE {se:.4f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arena", type=Path)
    parser.add_argument("output", type=Path, help="New per-seed CSV file")
    parser.add_argument("--jobs", type=int, default=1, help="Concurrent arena processes")
    experiments = {**BATCHES, "wide": (17100, 160, [BASE, BASE, B, B]), **MATCHUPS}
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--matchups", action="store_true", help="Run all profile matchups")
    selection.add_argument("--batches", nargs="+", choices=experiments)
    args = parser.parse_args()
    arena = str(args.arena.resolve(strict=True))
    with ThreadPoolExecutor(args.jobs) as pool, args.output.open("x", newline="") as fp:
        writer = None
        mixed = []
        for batch in args.batches or (MATCHUPS if args.matchups else BATCHES):
            start, count, lineup = experiments[batch]
            futures = [pool.submit(play, arena, batch, seed, lineup)
                       for seed in range(start, start + count)]
            rows = [row for future in futures for row in future.result()]
            if writer is None:
                writer = csv.DictWriter(fp, fieldnames=rows[0].keys())
                writer.writeheader()
            writer.writerows(rows)
            fp.flush()
            summarize(rows)
            if args.matchups and batch.startswith("mixed"):
                mixed.extend(rows)
        if mixed:
            summarize(mixed, "mixed")


if __name__ == "__main__":
    main()
