#!/usr/bin/env python3
"""Phase 4.3 aggregate-stability sweep runner.

Runs headless MulticellSim.exe over the E1-E5 experiment matrix from
wiki/Phase4-Step3-Aggregate-Stability.md, plus the E-control baseline.

Each condition x seed writes one CSV to exp/aggregate_stability/.
Re-runnable: existing CSVs are skipped unless --force is passed.

Usage:
    python experiments/aggregate_stability/run_sweeps.py [--force] [--jobs N]
"""
import argparse
import concurrent.futures
import os
import subprocess
import sys

EXE = os.path.join("x64", "Debug", "MulticellSim.exe")
OUT_DIR = os.path.join("exp", "aggregate_stability")
TICKS = 36000          # 600 sim-seconds, matches Phase 1-3 baselines
SEEDS = [1, 2, 3, 4, 5]

# name -> extra CLI args. "ctrl" is the E-control baseline (all defaults).
CONDITIONS = {
    # E1: adhesionStrength founder random range scaled x0 / x0.5 / x1 / x2
    #     (default random range is 0-50 -> x1 is the control itself)
    "e1_adh0":   ["--gene-range", "adhesion_strength", "0", "0"],
    "e1_adh05":  ["--gene-range", "adhesion_strength", "0", "25"],
    "e1_adh20":  ["--gene-range", "adhesion_strength", "0", "100"],
    # E2: adhesionRange founder random range (default 0.5-2.0)
    "e2_rnglo":  ["--gene-range", "adhesion_range", "0.5", "1.0"],
    "e2_rnghi":  ["--gene-range", "adhesion_range", "1.5", "3.0"],
    # E3: divisionProbability founder random range (default 0-0.2)
    "e3_div0":   ["--gene-range", "division_probability", "0", "0"],
    "e3_divlo":  ["--gene-range", "division_probability", "0", "0.1"],
    "e3_divhi":  ["--gene-range", "division_probability", "0", "0.6"],
    # E4: ADHESION_MAINTENANCE_RATE (default 0.1)
    "e4_cost0":  ["--adhesion-cost", "0"],
    "e4_cost05": ["--adhesion-cost", "0.05"],
    "e4_cost30": ["--adhesion-cost", "0.3"],
    # E5: BOND_BREAK_THRESHOLD (default 2.5)
    "e5_brk10":  ["--bond-break-threshold", "1.0"],
    "e5_brk50":  ["--bond-break-threshold", "5.0"],
    "e5_brkinf": ["--bond-break-threshold", "1000000"],
}


def run_one(cond, seed, force=False):
    csv_path = os.path.join(OUT_DIR, f"{cond}_s{seed}.csv")
    if not force and os.path.exists(csv_path) and os.path.getsize(csv_path) > 200:
        return (cond, seed, "skip")
    cmd = [EXE, "--headless", "--ticks", str(TICKS), "--seed", str(seed),
           "--csv", csv_path] + CONDITIONS.get(cond, [])
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        return (cond, seed, f"FAIL rc={proc.returncode}: {proc.stderr[:200]}")
    return (cond, seed, "ok")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--conditions", nargs="*", default=None,
                        help="subset of condition names (default: all + ctrl)")
    args = parser.parse_args()

    conditions = ["ctrl"] + list(CONDITIONS)
    if args.conditions:
        conditions = [c for c in conditions if c in args.conditions or c == "ctrl"]

    os.makedirs(OUT_DIR, exist_ok=True)
    tasks = [(c, s) for c in conditions for s in SEEDS]
    done = failed = skipped = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = [pool.submit(run_one, c, s, args.force) for c, s in tasks]
        for fut in concurrent.futures.as_completed(futures):
            cond, seed, status = fut.result()
            if status == "ok":
                done += 1
            elif status == "skip":
                skipped += 1
            else:
                failed += 1
            print(f"[{done + skipped + failed}/{len(tasks)}] {cond} seed={seed}: {status}",
                  flush=True)
    print(f"Done: {done} ran, {skipped} skipped, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
