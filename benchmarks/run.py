#!/usr/bin/env python3
"""Canonical config-driven JesseSort experiment runner.

Experiment authors provide ONLY:
  1. algorithm definitions (name/header/call; exactly one baseline),
  2. rows to test (suite/input/n),
  3. executions (exactly 100 for all decision-grade performance experiments).

Everything timing-related is fixed here: fresh-process ABCDE groups, CDE Q25/Q50/Q75
reporting with Q50 as the primary statistic, paired trial IDs, same-position diagnostics,
baseline/candidate ratios, CPU0 timing,
CPU1 controller/compile/analysis, and durable per-execution journals.
"""
from __future__ import annotations

import argparse
import csv
import fcntl
import hashlib
import json
import math
import os
import re
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUNNER_SRC = ROOT / "benchmarks/runner.cpp"
POSITIONS = "ABCDE"
CANONICAL = [
    "Random", "Sorted", "Reverse", "SortedNoise5", "RandomCardinalityK25",
    "Diverging", "Sawtooth1000", "MixedDirectionRuns", "OrganPipe", "Rotated",
]
ALLOWED_EXECUTIONS = {100}
NAME_RE = re.compile(r"^[A-Za-z0-9_.:+-]+$")


def die(msg: str) -> "NoReturn":
    raise SystemExit(f"experiment-runner: {msg}")


def safe_name(s: str) -> str:
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", s)


def key(seed: int, *parts) -> int:
    h = hashlib.sha256((str(seed) + "|" + "|".join(map(str, parts))).encode()).digest()
    return int.from_bytes(h[:8], "little")


def coprime_multiplier(total: int, preferred: int = 137) -> int:
    if total <= 1:
        return 1
    a = preferred % total or 1
    while math.gcd(a, total) != 1:
        a = (a + 2) % total or 1
    return a


def trial_ids(exec_index: int, executions: int) -> list[int]:
    """Exact bijection over all 5*executions IDs with one ID per fifth per ABCDE group."""
    total = 5 * executions
    mult = coprime_multiplier(total)
    off = 31 % total
    ids = []
    for p in range(5):
        stratum = (p + exec_index) % 5
        x = exec_index + executions * stratum
        ids.append((mult * x + off) % total)
    return ids


def load_config(path: Path) -> dict:
    try:
        cfg = json.loads(path.read_text())
    except Exception as exc:
        die(f"cannot read {path}: {exc}")
    allowed = {"algorithms", "rows", "executions"}
    unknown = set(cfg) - allowed
    if unknown:
        die(f"unknown top-level keys {sorted(unknown)}; only {sorted(allowed)} are allowed")
    if set(cfg) != allowed:
        die("config must contain exactly: algorithms, rows, executions")
    if cfg["executions"] not in ALLOWED_EXECUTIONS:
        die("executions must be exactly 100; 10-execution cohorts are no longer decision-grade")
    return cfg


def validate_algorithms(items) -> tuple[dict, list[dict]]:
    if not isinstance(items, list) or len(items) < 2:
        die("algorithms must be a list containing one baseline and at least one candidate")
    seen = set()
    baselines = []
    out = []
    for i, a in enumerate(items):
        if not isinstance(a, dict):
            die(f"algorithms[{i}] must be an object")
        allowed = {"name", "header", "call", "baseline"}
        unknown = set(a) - allowed
        if unknown:
            die(f"algorithm {i}: unknown keys {sorted(unknown)}")
        for req in ("name", "header", "call"):
            if not isinstance(a.get(req), str) or not a[req].strip():
                die(f"algorithm {i}: {req} must be a non-empty string")
        name = a["name"]
        if not NAME_RE.match(name):
            die(f"algorithm name {name!r} contains unsupported characters")
        if name in seen:
            die(f"duplicate algorithm name {name!r}")
        seen.add(name)
        b = bool(a.get("baseline", False))
        item = {"name": name, "header": a["header"], "call": a["call"], "baseline": b}
        out.append(item)
        if b:
            baselines.append(item)
    if len(baselines) != 1:
        die(f"exactly one algorithm must have baseline=true; found {len(baselines)}")
    baseline = baselines[0]
    candidates = [x for x in out if not x["baseline"]]
    return baseline, candidates


def validate_rows_shape(items) -> list[tuple[str, str, int]]:
    if not isinstance(items, list) or not items:
        die("rows must be a non-empty list")
    out = []
    seen = set()
    for i, r in enumerate(items):
        if not isinstance(r, dict) or set(r) != {"suite", "input", "n"}:
            die(f"rows[{i}] must contain exactly suite, input, n")
        suite = r["suite"]
        name = r["input"]
        n = r["n"]
        if suite not in {"canonical", "ood"}:
            die(f"rows[{i}].suite must be canonical or ood")
        if not isinstance(name, str) or not name:
            die(f"rows[{i}].input must be a non-empty string")
        if not isinstance(n, int) or n <= 0:
            die(f"rows[{i}].n must be a positive integer")
        row = (suite, name, n)
        if row in seen:
            die(f"duplicate row {row}")
        seen.add(row)
        out.append(row)
    required = {("canonical", "Random", 10_000), ("canonical", "Random", 100_000)}
    missing = required - seen
    if missing:
        die(f"every performance experiment must include Random 10k and 100k controls; missing {sorted(missing)}")
    return out


def controller_cpu() -> int:
    return int(os.environ.get("JESSESORT_CONTROLLER_CPU", "1"))


def timed_cpu() -> int:
    return int(os.environ.get("JESSESORT_TIMED_CPU", "0"))


def pin_controller() -> None:
    cpu = controller_cpu()
    if hasattr(os, "sched_setaffinity"):
        try:
            os.sched_setaffinity(0, {cpu})
        except OSError as exc:
            die(f"cannot pin controller to CPU{cpu}: {exc}")


def resolve_header(header: str) -> tuple[str, list[str]]:
    """Return include spelling and any extra include directory needed."""
    p = Path(header)
    candidates = [p, ROOT / p, ROOT / "include" / p]
    for c in candidates:
        if c.exists() and c.is_file():
            c = c.resolve()
            return json.dumps(str(c)), []
    # Treat as an include-search spelling, e.g. jessesort/stable_sort.h.
    if any(x in header for x in ('\n', '\r', '"')):
        die(f"invalid header spelling {header!r}")
    return f"<{header}>", []


def generate_layout_header(alg: dict, dst: Path) -> None:
    include_spelling, _ = resolve_header(alg["header"])
    call = alg["call"].strip()
    if any(x in call for x in ("\n", "\r", ";")):
        die(f"algorithm {alg['name']}: call must be a function/expression name without semicolons")
    if call == "std::sort":
        call_stmt = "std::sort(values.begin(), values.end());"
    elif call == "std::stable_sort":
        call_stmt = "std::stable_sort(values.begin(), values.end());"
    elif "{values}" in call:
        call_stmt = call.replace("{values}", "values") + ";"
    else:
        call_stmt = f"{call}(values);"
    text = f'''// GENERATED by benchmarks/run.py\n#pragma once\n#include <algorithm>\n#include <array>\n#include <cstddef>\n#include <cstdlib>\n#include <string_view>\n#include <vector>\n#include {include_spelling}\n\nnamespace jessesort_benchmark_config {{\nstruct AlgorithmSpec {{\n    std::string_view short_name;\n    std::string_view base_pipeline;\n    std::string_view header_file;\n    std::string_view module_layout;\n    bool default_selected;\n}};\ninline constexpr std::array<AlgorithmSpec, 1> kAlgorithmSpecs{{{{\n    {{{json.dumps(alg['name'])}, {json.dumps(alg['name'])}, {json.dumps(alg['header'])}, "experiment", true}}\n}}}};\ninline constexpr std::size_t kAlgorithmCount = 1;\ninline void run_algorithm(std::size_t id, std::vector<int>& values) {{\n    if (id != 0) std::abort();\n    {call_stmt}\n}}\n}} // namespace jessesort_benchmark_config\n'''
    dst.write_text(text)


def compiler_command(header: Path, out: Path) -> list[str]:
    cxx = os.environ.get("BENCH_CXX", "g++")
    flags = os.environ.get(
        "BENCH_CXXFLAGS",
        "-std=c++20 -O3 -march=native -DNDEBUG -Wall -Wextra -Wpedantic",
    ).split()
    macro = f'-DJESSESORT_BENCH_LAYOUT_HEADER="{header.resolve()}"'
    return [
        cxx, *flags,
        "-Iinclude", "-Ibenchmarks",
        macro, str(RUNNER_SRC), "-o", str(out),
    ]


def build_algorithms(algorithms: list[dict], build_root: Path) -> dict[str, Path]:
    bins = {}
    for index, alg in enumerate(algorithms):
        d = build_root / f"{index:02d}-{safe_name(alg['name'])}"
        d.mkdir(parents=True, exist_ok=True)
        hdr = d / "experiment_layout.h"
        exe = d / "five_trial"
        generate_layout_header(alg, hdr)
        # Compile against the current dependency tree, including experiment
        # headers outside include/. Resume compares the resulting binaries.
        subprocess.run(compiler_command(hdr, exe), cwd=ROOT, check=True)
        bins[alg["name"]] = exe
    return bins


def list_ood_families(any_bin: Path) -> list[str]:
    out = subprocess.check_output(
        ["taskset", "-c", str(controller_cpu()), str(any_bin), "--list-families"],
        cwd=ROOT, text=True,
    )
    return [x for x in out.splitlines() if x.strip()]

def validate_rows_names_and_profile(rows: list[tuple[str, str, int]], executions: int, ood: list[str]) -> None:
    canon_set = set(CANONICAL)
    ood_set = set(ood)
    for suite, name, _ in rows:
        if suite == "canonical" and name not in canon_set:
            die(f"unknown canonical input {name!r}")
        if suite == "ood" and name not in ood_set:
            die(f"unknown OOD input {name!r}")


def run_five(binary: Path, suite: str, name: str, n: int, ids: list[int], total: int):
    cmd = [
        "taskset", "-c", str(timed_cpu()), str(binary), suite, name, str(n), str(total),
        *map(str, ids),
    ]
    p = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if p.returncode != 0:
        raise RuntimeError(f"five_trial failed ({binary.parent.name}, {suite}/{name}/{n}): {p.stderr}\n{p.stdout}")
    lines = [x for x in p.stdout.splitlines() if x.strip()]
    if len(lines) != 5:
        raise RuntimeError(f"expected five timing rows; got {len(lines)}: {p.stdout!r}")
    out = []
    for line in lines:
        f = line.split(",")
        if len(f) != 7:
            raise RuntimeError(f"bad timing row {line!r}")
        out.append((int(f[0]), int(f[3]), int(f[4]), float(f[6])))
    out.sort()
    return out


def round_path(run_dir: Path, rep: int) -> Path:
    return run_dir / "rounds" / f"round_{rep:03d}.csv"


def write_round(run_dir: Path, rep: int, rows: list[dict]) -> None:
    fields = [
        "exec", "position", "position_index", "trial_id", "seed", "suite", "input", "n",
        "baseline", "candidate", "baseline_us", "candidate_us", "speedup_baseline_over_candidate",
        "pair_order", "candidate_position",
    ]
    rdir = run_dir / "rounds"
    rdir.mkdir(parents=True, exist_ok=True)
    dst = round_path(run_dir, rep)
    tmp = dst.with_suffix(".tmp")
    with tmp.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, dst)


def durable_rounds(run_dir: Path, executions: int, expected_rows: int) -> set[int]:
    done = set()
    for rep in range(executions):
        p = round_path(run_dir, rep)
        if not p.exists():
            continue
        try:
            with p.open(newline="") as f:
                rows = list(csv.DictReader(f))
            if len(rows) == expected_rows and all(int(row["exec"]) == rep for row in rows):
                done.add(rep)
        except (OSError, ValueError, KeyError, TypeError, csv.Error):
            continue
    return done


def rebuild_master(run_dir: Path, executions: int, expected_rows: int) -> Path:
    dst = run_dir / "paired_trials.csv"
    tmp = run_dir / "paired_trials.tmp.csv"
    fields = [
        "exec", "position", "position_index", "trial_id", "seed", "suite", "input", "n",
        "baseline", "candidate", "baseline_us", "candidate_us", "speedup_baseline_over_candidate",
        "pair_order", "candidate_position",
    ]
    with tmp.open("w", newline="") as out:
        w = csv.DictWriter(out, fieldnames=fields)
        w.writeheader()
        for rep in range(executions):
            p = round_path(run_dir, rep)
            rows = list(csv.DictReader(p.open()))
            if len(rows) != expected_rows:
                raise RuntimeError(f"round {rep} has {len(rows)} rows, expected {expected_rows}")
            w.writerows(rows)
        out.flush()
        os.fsync(out.fileno())
    os.replace(tmp, dst)
    return dst


def gmean(xs):
    return math.exp(sum(math.log(x) for x in xs) / len(xs))


def channel(rs: list[dict], positions: set[int]):
    s = [r for r in rs if int(r["position_index"]) in positions]
    b = statistics.median(float(r["baseline_us"]) for r in s)
    c = statistics.median(float(r["candidate_us"]) for r in s)
    return b, c, b / c


def quartiles(values):
    """Return inclusive Q25/Q50/Q75 for a non-empty timing sample."""
    xs = [float(x) for x in values]
    if not xs:
        raise ValueError("quartiles require at least one value")
    q25, q50, q75 = statistics.quantiles(xs, n=4, method="inclusive")
    # statistics.quantiles() requires >=2 samples; canonical CDE always has 300.
    return q25, statistics.median(xs), q75


def cde_quartiles(rs: list[dict]):
    cde = [r for r in rs if int(r["position_index"]) in {2, 3, 4}]
    b25, b50, b75 = quartiles(r["baseline_us"] for r in cde)
    c25, c50, c75 = quartiles(r["candidate_us"] for r in cde)
    return b25, b50, b75, c25, c50, c75


def summarize(run_dir: Path) -> None:
    raw = list(csv.DictReader((run_dir / "paired_trials.csv").open()))
    groups = {}
    for r in raw:
        k = (r["suite"], r["input"], int(r["n"]), r["baseline"], r["candidate"])
        groups.setdefault(k, []).append(r)
    summary = []
    for (suite, name, n, baseline, candidate), rs in sorted(groups.items()):
        d = {
            "suite": suite, "input": name, "n": n,
            "baseline": baseline, "candidate": candidate,
            "executions": len({int(r["exec"]) for r in rs}),
        }
        for p, label in enumerate(POSITIONS):
            b, c, s = channel(rs, {p})
            d[f"{label}_baseline_median_us"] = b
            d[f"{label}_candidate_median_us"] = c
            d[f"{label}_speedup"] = s
        b25, b50, b75, c25, c50, c75 = cde_quartiles(rs)
        d["CDE_baseline_q25_us"] = b25
        d["CDE_baseline_median_us"] = b50
        d["CDE_baseline_q75_us"] = b75
        d["CDE_candidate_q25_us"] = c25
        d["CDE_candidate_median_us"] = c50
        d["CDE_candidate_q75_us"] = c75
        d["CDE_speedup_baseline_over_candidate"] = b50 / c50
        summary.append(d)
    with (run_dir / "summary.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=summary[0].keys())
        w.writeheader(); w.writerows(summary)

    agg = []
    candidates = sorted({r["candidate"] for r in summary})
    for cand in candidates:
        xs = [r for r in summary if r["candidate"] == cand]
        agg.append({
            "candidate": cand,
            "cells": len(xs),
            "CDE_geomean_speedup_baseline_over_candidate": gmean([float(r["CDE_speedup_baseline_over_candidate"]) for r in xs]),
            **{f"{p}_geomean_speedup": gmean([float(r[f"{p}_speedup"]) for r in xs]) for p in POSITIONS},
        })
    with (run_dir / "aggregate.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=agg[0].keys())
        w.writeheader(); w.writerows(agg)

    md = [
        "# Canonical experiment summary", "",
        "CDE timings always report inclusive Q25 / Q50 / Q75; Q50 (the median) remains the primary decision statistic. Primary ratios use `Q50_baseline / Q50_candidate`; **>1× is improvement, <1× is regression**.", "",
        "| Input | n | Candidate | CDE baseline Q25 / Q50 / Q75 µs | CDE candidate Q25 / Q50 / Q75 µs | CDE Q50 speedup | A | B | C | D | E |",
        "|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for r in summary:
        md.append(
            f"| {r['input']} | {r['n']} | {r['candidate']} | "
            f"{float(r['CDE_baseline_q25_us']):.2f} / {float(r['CDE_baseline_median_us']):.2f} / {float(r['CDE_baseline_q75_us']):.2f} | "
            f"{float(r['CDE_candidate_q25_us']):.2f} / {float(r['CDE_candidate_median_us']):.2f} / {float(r['CDE_candidate_q75_us']):.2f} | "
            f"**{float(r['CDE_speedup_baseline_over_candidate']):.3f}×** | "
            + " | ".join(f"{float(r[f'{p}_speedup']):.3f}×" for p in POSITIONS) + " |"
        )
    md += ["", "## Aggregate", "", "| Candidate | Cells | CDE geometric mean speedup |", "|---|---:|---:|"]
    for r in agg:
        md.append(f"| {r['candidate']} | {r['cells']} | **{float(r['CDE_geomean_speedup_baseline_over_candidate']):.3f}×** |")
    (run_dir / "summary.md").write_text("\n".join(md) + "\n")


def main() -> int:
    ap = argparse.ArgumentParser(description="Run a canonical JesseSort experiment from a three-part JSON config")
    ap.add_argument("config", help="JSON containing exactly algorithms, rows, executions")
    ap.add_argument("--run-dir", help="optional output directory")
    args = ap.parse_args()

    pin_controller()
    cfg_path = Path(args.config).resolve()
    stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
    run_dir = Path(args.run_dir).resolve() if args.run_dir else ROOT / "results" / f"experiment_{safe_name(cfg_path.stem)}_{stamp}"
    run_dir.mkdir(parents=True, exist_ok=True)
    with (run_dir / ".lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            die(f"another benchmark process is using {run_dir}")
        return run_experiment(cfg_path, run_dir)


def run_experiment(cfg_path: Path, run_dir: Path) -> int:
    cfg = load_config(cfg_path)
    baseline, candidates = validate_algorithms(cfg["algorithms"])
    rows = validate_rows_shape(cfg["rows"])
    executions = int(cfg["executions"])

    algorithms = [baseline, *candidates]
    bins = build_algorithms(algorithms, run_dir / "build")
    ood = list_ood_families(bins[baseline["name"]])
    validate_rows_names_and_profile(rows, executions, ood)

    cpu_model = "unknown"
    try:
        with Path("/proc/cpuinfo").open() as cpu_info:
            for line in cpu_info:
                name, _, value = line.partition(":")
                if name.strip() == "model name":
                    cpu_model = value.strip()
                    break
    except OSError:
        pass
    meta = {
        "method": "canonical-ABCDE-CDE-q25-q50-q75-v2",
        "config": str(cfg_path),
        "executions": executions,
        "timed_calls_per_execution": 5,
        "primary_statistic": "median of C,D,E observations within each algorithm/cell",
        "position_diagnostics": "A:A, B:B, C:C, D:D, E:E only",
        "speedup": "baseline median / candidate median; >1 faster, <1 regression",
        "timed_cpu": timed_cpu(),
        "controller_cpu": controller_cpu(),
        "cpu_model": cpu_model,
        "baseline": baseline,
        "candidates": candidates,
        "rows": [{"suite": s, "input": i, "n": n} for s, i, n in rows],
        "execution_policy": "executions=100 required for every decision-grade performance experiment",
        "reporting_policy": "CDE inclusive Q25/Q50/Q75 always reported; Q50 primary; speedup=baseline_Q50/candidate_Q50",
        "compiler": os.environ.get("BENCH_CXX", "g++"),
        "cxxflags": os.environ.get("BENCH_CXXFLAGS", "-std=c++20 -O3 -march=native -DNDEBUG -Wall -Wextra -Wpedantic"),
        "runner_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        "binary_sha256": {
            name: hashlib.sha256(binary.read_bytes()).hexdigest()
            for name, binary in bins.items()
        },
    }
    metadata_path = run_dir / "metadata.json"
    if any((run_dir / "rounds").glob("round_*.csv")):
        try:
            prior_meta = json.loads(metadata_path.read_text())
        except (OSError, ValueError):
            die(f"cannot verify existing journals in {run_dir}; choose a fresh --run-dir")
        if prior_meta != meta:
            die(f"benchmark configuration, environment, or binaries changed in {run_dir}; choose a fresh --run-dir")
    else:
        shutil.copy2(cfg_path, run_dir / "experiment_config.json")
        metadata_path.write_text(json.dumps(meta, indent=2) + "\n")

    expected_rows = len(rows) * len(candidates) * 5
    done = durable_rounds(run_dir, executions, expected_rows)
    schedule_seed = 0xE844
    total = 5 * executions

    for rep in range(executions):
        if rep in done:
            continue
        ids = trial_ids(rep, executions)
        ordered_rows = sorted(rows, key=lambda r: key(schedule_seed, rep, *r))
        journal = []
        for suite, name, n in ordered_rows:
            ordered_candidates = sorted(candidates, key=lambda c: key(schedule_seed, rep, suite, name, n, c["name"]))
            for cp, cand in enumerate(ordered_candidates):
                baseline_first = ((rep + (key(schedule_seed, suite, name, n, cand["name"], "ab") & 1)) & 1) == 0
                if baseline_first:
                    br = run_five(bins[baseline["name"]], suite, name, n, ids, total)
                    cr = run_five(bins[cand["name"]], suite, name, n, ids, total)
                    pair_order = "baseline/candidate"
                else:
                    cr = run_five(bins[cand["name"]], suite, name, n, ids, total)
                    br = run_five(bins[baseline["name"]], suite, name, n, ids, total)
                    pair_order = "candidate/baseline"
                for p, (b, c) in enumerate(zip(br, cr)):
                    if b[:3] != c[:3]:
                        raise RuntimeError("paired trial/seed/position mismatch")
                    pos, seed, tid, bu = b
                    _, _, _, cu = c
                    journal.append({
                        "exec": rep, "position": POSITIONS[p], "position_index": pos,
                        "trial_id": tid, "seed": seed, "suite": suite, "input": name, "n": n,
                        "baseline": baseline["name"], "candidate": cand["name"],
                        "baseline_us": bu, "candidate_us": cu,
                        "speedup_baseline_over_candidate": bu / cu,
                        "pair_order": pair_order, "candidate_position": cp,
                    })
        write_round(run_dir, rep, journal)
        if (rep + 1) % 5 == 0 or rep + 1 == executions:
            print(f"canonical experiment: execution {rep+1}/{executions}", flush=True)

    if len(durable_rounds(run_dir, executions, expected_rows)) != executions:
        raise RuntimeError("not all execution journals are durable")
    rebuild_master(run_dir, executions, expected_rows)
    summarize(run_dir)
    print(run_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
