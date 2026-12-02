# Benchmarking

## JesseSort benchmark protocol

Performance decisions use one timing shape only: fresh-process `A,B,C,D,E` groups.

- Primary per-cell statistic: `median(C,D,E)` (Q50). Every cohort also reports CDE Q25 and Q75 for baseline and candidate so distribution shape is visible by default.
- `A` is fresh-process diagnostic; `B` is one-prior-sort transition diagnostic.
- Position diagnostics compare like with like: A:A, B:B, C:C, D:D, E:E.
- Execution count has exactly one canonical value: **100** independent ABCDE executions per cell. Ten-execution cohorts are historical/provisional only and are no longer decision-grade.
- The 100-execution requirement applies to focused/subset experiments as well as full-production timing.
- Full-production validation still uses the exact maintained roster: all 10 core inputs at n=10k and n=100k plus all 50 additional inputs at n=100k (60 input families / 70 input-size cells).
- Every production promotion/change requires a fresh full-roster 100-execution run before closure.
- Every performance experiment includes Random n=10,000 and Random n=100,000 controls.
- Speedup is always `baseline_Q50 / candidate_Q50`; >1x is improvement, <1x is regression. Q25/Q75 are diagnostics and do not change the decision ratio.
- CPU0 is reserved for timed children; controller/monitoring/compilation/analysis use CPU1+.
- Correctness validation is outside timed regions.
- Bespoke timing loops are noncanonical. New experiments use `benchmarks/run.py`.
- Experiment configs contain exactly three top-level items: `algorithms`, `rows`, and `executions`. Algorithm entries provide name/header/call plus exactly one `baseline=true`; rows provide suite/input/n; executions must be exactly 100. All timing behavior is owned by the shared runner.

See `docs/experiments.md` section 1.1 for the authoritative procedure and provenance rules.


---

## Canonical experiment runner

Use `benchmarks/run.py` on Linux with Python 3, `taskset`, and a C++20 compiler.

```bash
python3 benchmarks/run.py path/to/experiment.json
```

The JSON has **exactly three top-level fields**:

```json
{
  "algorithms": [
    {
      "name": "production",
      "header": "jessesort/stable_sort.h",
      "call": "jessesort::stable_sort",
      "baseline": true
    },
    {
      "name": "candidate",
      "header": "research/my_candidate.h",
      "call": "my_experiment::stable_sort"
    }
  ],
  "rows": [
    {"suite": "canonical", "input": "Random", "n": 10000},
    {"suite": "canonical", "input": "Random", "n": 100000}
  ],
  "executions": 100
}
```

Rules enforced by the runner:

- Exactly one algorithm has `baseline: true`.
- Algorithm definitions are `name`, `header`, `call`, and optional `baseline` only.
- Rows are `suite`, `input`, `n` only.
- `executions` is **exactly 100**. Ten-execution cohorts are no longer accepted by the canonical runner.
- The same 100-execution requirement applies to focused/subset experiments and full-production runs. Random 10k and Random 100k remain mandatory controls in every performance experiment.
- Full-production validation uses the exact maintained roster: core 10 at 10k and 100k plus all 50 additional inputs at 100k (70 input-size cells).
- Every timed child is a fresh process pinned to CPU0.
- Controller, compilation, scheduling, and analysis run on CPU1 by default.
- Each execution contains five preconstructed timed inputs A/B/C/D/E.
- CDE timing output always includes Q25 / Q50 / Q75 for baseline and candidate. Q50 (`median(C,D,E)`) remains the primary statistic.
- Diagnostics compare only like positions: A:A, B:B, C:C, D:D, E:E.
- Reported speedup is `baseline_Q50 / candidate_Q50`, so **>1x is good** and **<1x is a regression**. Q25/Q75 expose spread or multimodality but do not alter the primary ratio.
- Correctness checking occurs after all five timed calls.
- Each completed execution is durably journaled before the next one begins.

The default CPU assignment can be changed only through environment variables when a host does not expose CPU0/CPU1:

```bash
JESSESORT_TIMED_CPU=2 JESSESORT_CONTROLLER_CPU=3 python3 benchmarks/run.py experiment.json
```

This does not change the benchmark procedure; it only maps the timing/controller roles to available CPUs.

The runner writes to `results/experiment_*` by default. To resume an interrupted run, pass its directory using `--run-dir` with the original config and environment. The runner recompiles and verifies the binaries and run metadata before reusing journals. Use a fresh directory after changing the config, runner, binaries, compiler flags, or CPU assignment. `make clean-results` removes the default run directories.

Examples:

- `benchmarks/configs/example.json` — runnable three-cell comparison of default JesseSort against `std::sort`.
- `benchmarks/configs/production.json` — exact maintained 70-cell, four-owner production roster.

The E760 runners and their results remain in the September 2026 Git history. The maintained runner generates Markdown and CSV summaries directly from its own journals.

---

## E876 reference-cohort observations

The E876 reference cohort was collected on an **Intel Xeon Platinum 8573C** with 100 independent ABCDE executions per cell. The [CSV](../benchmarks/results/reference/summary.csv) and [Markdown](../benchmarks/results/reference/summary.md) are the original summaries from the October E876 archive. The table below uses per-cell CDE Q25/Q50/Q75 summaries, with arithmetic means and quartiles computed across cell speedups. Raw per-execution journals were omitted from the publication archive.

## Overall shape

The headline geometric means hide a broad distribution of workload behavior:

| Variation | Geometric mean | Arithmetic mean | Median cell | Q25 | Q75 | Worst cell | Best cell | Cells >1x |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| allocating | **4.53x** | 8.75x | **3.76x** | **2.15x** | 7.62x | 0.858x | 51.02x | 65/70 |
| bounded-noalloc | **4.84x** | 9.47x | 3.56x | 2.05x | **11.85x** | 0.697x | 50.01x | 67/70 |
| inplace-noalloc | **4.61x** | 8.71x | 3.27x | 1.91x | 8.39x | **1.354x** | **56.57x** | **70/70** |
| stable | **2.26x** | 4.69x | 1.58x | 1.12x | 3.24x | 0.443x | 34.42x | 55/70 |

The arithmetic means are much larger than the medians because several structured inputs produce 20-50x gains. The geometric mean is therefore the better single aggregate. The allocating owner still has substantial depth beneath those outliers: its median cell is 3.76x and its 25th-percentile cell is 2.15x. Restricting allocating to the 60 `n=100000` cells gives a 4.08x geometric mean, 3.32x median, 1.92x Q25, and 55/60 wins.

The variation tradeoff is also visible here. Allocating has the strongest median and Q25 among the four owners, bounded-noalloc has the highest overall geometric mean, and inplace-noalloc has the strongest floor: it beats `std::sort` in every reference cell. The stable rows use the same production configuration's `std::sort` baseline so that all four owners share one reference; they should not be read as a direct `std::stable_sort` comparison.

## Sorted + noise: a crossover valley rather than monotonic degradation

SortedNoise is one of the most informative families because performance is not monotonic with disorder:

| Noise | SortedNoise speedup | ReverseNoise speedup | Sorted median us | Reverse median us |
|---:|---:|---:|---:|---:|
| 1% | **3.77x** | **3.27x** | 768 | 905 |
| 2% | **4.01x** | **3.75x** | 624 | 671 |
| 5% | 2.24x | 2.15x | 1110 | 1148 |
| 10% | 1.66x | 1.66x | 1766 | 1785 |
| 20% | 2.15x | 2.28x | 1782 | 1780 |
| 50% | 3.18x | 3.38x | 1713 | 1722 |

The ascending speedup curve is therefore approximately **3.77 -> 4.01 -> 2.24 -> 1.66 -> 2.15 -> 3.18x**. Very sparse noise benefits from the sparse machinery; around 5-10% noise that advantage fades before the high-entropy side becomes relatively favorable; beyond that point JesseSort's absolute runtime is nearly flat around 1.7-1.8 ms while `std::sort` becomes more expensive. This looks like a routing/cost crossover valley rather than a simple relationship where more disorder always makes JesseSort slower.

The 1% and 2% rows also show unusually broad candidate distributions. Allocating `SortedNoise1` has CDE Q25/Q50/Q75 of **452 / 768 / 1232 us**, while `ReverseNoise1` is **484 / 905 / 1239 us**. By 10% noise, the spread is much tighter relative to the median. The retained summaries cannot identify whether individual seeds switch discrete internal routes, but the shape is consistent with a route or repair boundary worth investigating.

## Directionality is mostly healthy, with a localized sparse-descending penalty

Comparing absolute allocating runtimes avoids confusing JesseSort directionality with direction-dependent `std::sort` behavior. ReverseNoise is slower than SortedNoise by about **17.9% at 1% noise**, **7.5% at 2%**, **3.4% at 5%**, and only **1.1% at 10%**; at 20% and 50% the difference is essentially zero. That localizes the previously observed descending asymmetry to the low-density sparse path rather than to reverse-oriented data in general.

Other direction-paired families are broadly symmetric: Sawtooth25 and ReverseSawtooth25 are both weak, while Sawtooth1000 and ReverseSawtooth1000 are both strong. One separate asymmetry remains in the Diverging/Converging geometry: allocating is 2.57x on Diverging but 1.96x on Converging, with a real candidate-runtime difference rather than merely a baseline-ratio effect.

## Strong families

JesseSort is strongest when there is substantial recoverable order. Representative allocating results at `n=100000` include **51.02x OrganPipe**, **49.53x Rotated**, **34.18x DiscontinuousAffinePhases**, **28.55x Sorted**, **23.42x BlockSorted**, **15.91x MixedDirectionRuns**, and **14.79x AlternatingDirectionRuns**. Several structured families also improve markedly with problem size: MixedDirectionRuns rises from 6.97x at 10k to 15.91x at 100k, Rotated from 35.93x to 49.53x, Sorted from 21.51x to 28.55x, and OrganPipe from 41.57x to 51.02x.

These large wins are not all one monotone shortcut: the reference set includes rotations, bidirectional runs, block structure, affine phases, and bitonic-like geometry. The common feature is exploitable large-scale order rather than one specific input generator.

## Weak and mixed families

Allocating loses only five 100k cells, and the losses are relatively narrow:

| Input | Allocating speedup |
|---|---:|
| StickyRandomWalk | 0.858x |
| ReverseSawtooth25 | 0.862x |
| BlockShuffle16 | 0.874x |
| Sawtooth25 | 0.881x |
| RandomCardinalityK2 | 0.881x |

These failures are more informative than Random, which is a healthy **4.01x** at 100k. The difficult cases tend to contain **intermediate or misleading structure**: enough local regularity to attract structural machinery, but too little profitable order to amortize it.

Several families show a clear threshold rather than a universal weakness. BlockShuffle improves from 0.87x at block size 16 to 1.16x at 64, 1.24x at 256, and 1.49x at 1024. Sawtooth changes from roughly 0.87x at period 25 to roughly 5x at period 1000 in either direction. Random-cardinality data changes from 0.88x at K=2 to 2.44x at K=5 and roughly 6x by K=25-50. StickyRandomWalk losing while ordinary RandomWalk remains profitable similarly suggests that certain forms of local correlation can be more dangerous than genuine high entropy.

## The no-allocation owners are useful architectural controls

Some of allocating's weakest geometries are already handled very well by the inplace-noalloc owner:

| Input | allocating | inplace-noalloc |
|---|---:|---:|
| RandomCardinalityK2 | 0.88x | **6.46x** |
| Sawtooth25 | 0.88x | **4.64x** |
| ReverseSawtooth25 | 0.86x | **4.87x** |
| BlockShuffle16 | 0.87x | **3.77x** |
| BlockShuffle64 | 1.16x | **3.23x** |
| PeriodicPerturbed | 1.40x | **2.99x** |

This is evidence that several allocating losses are not fundamental limitations of JesseSort's overall design. Existing JesseSort backends already process those geometries efficiently; the remaining opportunity is to understand why the default owner selects or executes a more expensive path without giving up its stronger overall median performance.

## Practical interpretation

The reference cohort suggests three especially useful optimization directions: **(1)** isolate the low-density descending sparse cost visible at 1-2% ReverseNoise, **(2)** investigate intermediate-structure routing where allocating loses but inplace-noalloc is already strong, and **(3)** understand the 5-10% SortedNoise crossover valley. In contrast, generic high-entropy handling, broad reverse-direction handling, and large-run structured reconstruction already look healthy in this cohort.
