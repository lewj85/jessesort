# JesseSort

[JesseSort visualization](https://github.com/user-attachments/assets/2c3b6781-8f99-4318-b0f7-0450ee4f45a4)

**JesseSort is a general-purpose comparison sort that plays two games of Patience (similar to Solitaire)--one game forms descending piles to absorb descending runs while the other game forms ascending piles to absorb ascending runs--then merges the piles.**

It combines bidirectional patience decomposition, structure-aware routing, and strong fallback paths to exploit ordered data without assuming that every input is structured. It provides a fast, allocating unstable sort default, two allocation-free modes, and a stable implementation under one library.

## Quick start

```cpp
#include <jessesort/sort.h>
#include <vector>

std::vector<int> values{7, 2, 9, 1, 5};
jessesort::sort(values);
```

Need stability instead:

```cpp
#include <jessesort/stable_sort.h>

jessesort::stable_sort(values);
```

Need to avoid heap allocation inside the sort:

```cpp
#include <jessesort/sort.h>

jessesort::sort(values, jessesort::bounded_noalloc);
// or, for the stricter bounded-memory contract:
jessesort::sort(values, jessesort::inplace_noalloc);
```

Custom comparators are supported:

```cpp
jessesort::sort(values, std::greater<int>{});
```

## Available variants

JesseSort is one sorting library with several maintained operating modes. `jessesort::sort()` is the default general-purpose interface; select another mode when stability or allocation behavior matters more than using the default path.

| API | Stable | Heap allocation inside sort | Intended use |
|---|---|---|---|
| `jessesort::sort()` | No | May allocate | **Default**; general-purpose, but not always the fastest |
| `sort(..., bounded_noalloc)` | No | No | Performance-oriented allocation-free sorting |
| `sort(..., inplace_noalloc)` | No | No | Stronger fixed-capacity / bounded-stack contract |
| `jessesort::stable_sort()` | Yes | Yes | Preserve the original order of equivalent elements |

The two no-allocation modes are intentionally distinct. `bounded_noalloc` may use small fixed-capacity stack scratch buffers to improve performance while still performing no heap allocation. `inplace_noalloc` keeps auxiliary storage independent of input size and uses fixed-capacity metadata plus recursive stack; one retained natural-run fast path may use a fixed 8 KiB leaf buffer. Both therefore remain allocation-free, while `inplace_noalloc` is the more conservative in-place-oriented contract.

Legacy convenience headers (`jessesort.h`, `jessesort_noalloc.h`, and `jessesort_stable.h`) remain available, but new code should prefer `sort.h` and `stable_sort.h`.

Existing callers of `jessesort_noalloc.h` can continue using `sort_unstable_noalloc` and `noalloc::sort_adaptive`, including their caller-scratch overloads named `*_with_scratch`. These names forward to the in-place and bounded modes, respectively.

## Why JesseSort?

Traditional general-purpose sorts are designed to behave well without assuming much about the input. JesseSort keeps that requirement, but tries to capitalize on useful structure when it is present.

Its main ideas are:

- **Bidirectional patience decomposition.** JesseSort can build ascending and descending patience structure at the same time instead of forcing natural runs into a single orientation.
- **Structure-aware routing.** Monotone regions, sparse disorder, mixed-direction runs, and other recognizable geometries can take specialized paths rather than paying for a single universal pipeline.
- **Strong high-entropy fallback.** Random-like input is routed away from patience-heavy handling when a conventional partition-based fallback is more appropriate.
- **Specialized reconstruction and merging.** Already-ordered boundaries, reverse-disjoint regions, sparse repairs, and merge geometry are exploited when profitable.
- **Multiple memory/stability contracts.** The same project maintains a default unstable path, two no-heap variants, and a stable path.

The result is a comparison sort intended to remain useful on high-entropy input while gaining substantially on many structured and partially structured inputs.

## Performance

The repository retains the E876 reference benchmark collected on an Intel Xeon Platinum 8573C. It covers the 10 core input families at `n=10k` and `n=100k`, plus 50 additional families at `n=100k`. Each cell uses 100 fresh-process ABCDE executions, with AB dropped as the 2 warmups and `median(C,D,E)` as the primary timing statistic.

For the default allocating JesseSort in that retained reference cohort:

- **4.53× geometric-mean speedup (3.76× median)** over `std::sort` across all 70 cells.
- Faster than `std::sort` in **65 of 70** cells.
- The suite includes random, monotone, sparse-noise, duplicate-heavy, run-structured, block-structured, mixed-phase, sawtooth, half-random, and adversarial geometries.

![Default JesseSort speedup distribution across the 70-cell reference suite](docs/reference_speedup_distribution.png)

A few representative `n=100k` cells are shown below. Ratios are `std::sort / JesseSort`, so values above `1×` favor JesseSort.

| Input | Default JesseSort speedup |
|---|---:|
| Random | **4.01×** |
| Sorted | **28.55×** |
| Reverse | **10.04×** |
| Sorted + 5% noise | **2.24×** |
| Mixed-direction runs | **15.91×** |
| Organ pipe | **51.02×** |
| Block shuffle (16) | 0.87× |
| Sawtooth (25) | 0.88× |

The full 70-cell results—including the bounded-noalloc, inplace-noalloc, and stable implementations—are in [`benchmarks/results/reference/summary.md`](benchmarks/results/reference/summary.md). Worth the read as many inputs are faster under the non-allocating variations.

Performance is workload-, compiler-, and CPU-dependent. Structured inputs are where JesseSort can produce its largest gains; some geometries remain faster with `std::sort`. The retained four-owner reference table is a characterization cohort rather than a promise that every workload or machine will reproduce the same ratios.

## Which variation should I choose?

- **Default `jessesort::sort()`:** Use this unless you specifically need stability, know the input types you will be using, or need a no-allocation contract; it had a **4.53× geometric mean** and **3.76× median** speedup over `std::sort` in the retained 70-cell reference cohort, with its few losses concentrated in short or awkward intermediate structures.
- **`bounded_noalloc`:** Choose this when heap allocation inside the sort is unacceptable but performance is still the priority; it posted the **highest 4.84× geometric mean** but **lower 3.56× median**, in the same cohort.
- **`inplace_noalloc`:** Choose this for the stricter bounded-storage contract or the strongest worst-case benchmark profile; it was faster than `std::sort` in **all 70/70 reference cells**.
- **`stable_sort()`:** Choose this when equivalent elements must retain their original relative order; despite that extra contract, it still achieved a **2.26× geometric mean** versus `std::sort` across the reference cohort.

## How it works

At a high level, JesseSort is an adaptive pipeline:

```text
input
  |
  v
cheap structure checks
  |
  +--> directly handle useful monotone / sparse / run structure
  |
  v
local classification
  |
  +--> high-entropy / patience-unfriendly region --> fallback path
  |
  v
bidirectional patience decomposition
  |
  +--> ascending game
  +--> descending game
  |
  v
reconstruct ascending runs
  |
  v
structure-aware merge
  |
  v
sorted output
```

Patience sorting keeps pile tails ordered, so incoming values can locate a pile by binary search. A naive patience sort performs badly on a natural ascending run because it can create one pile per element. JesseSort avoids committing to a single patience direction: current run direction can feed either an ascending or descending game, allowing long runs in both orientations to remain compact.

JesseSort also does not force every input through patience decomposition. Cheap front-end checks and local classifiers can recognize cases better handled by direct structured paths or by the high-entropy fallback. Reconstruction then normalizes the discovered structure into ascending runs and merges them with ordered-boundary and other geometry-aware shortcuts where applicable.

For a deeper description of the maintained paths, see [`docs/design.md`](docs/design.md).

## Guarantees and requirements

- **Language:** C++20.
- **Container API:** the current public interface sorts `std::vector<T>&`.
- **Ordering:** custom strict-weak-order comparators are supported.
- **Determinism:** maintained JesseSort paths are deterministic for a deterministic comparator and input.
- **Default stability:** `jessesort::sort()` is not stable.
- **Stable option:** `jessesort::stable_sort()` preserves the relative order of equivalent elements.
- **Move-only values:** the default sort supports movable non-copyable values through an indirect ordering path.
- **No-allocation options:** `bounded_noalloc` and `inplace_noalloc` perform no heap allocation inside the sort. `bounded_noalloc` opportunistically uses bounded stack scratch for speed. `inplace_noalloc` uses only input-size-independent auxiliary storage (fixed-capacity metadata/scratch plus recursion) and preserves an explicit `O(n log n)` worst-case-safe fallback contract.

The default and stable implementations may use `O(n)`-scale auxiliary state on paths that require indirection, tagging, or buffered realization. Exact path behavior is described in [`docs/design.md`](docs/design.md).

## Installation

JesseSort is header-oriented. Add the repository's `include/` directory to your include path and include the API you need:

```cpp
#include <jessesort/sort.h>
#include <jessesort/stable_sort.h>
```

With CMake:

```cmake
add_subdirectory(path/to/jessesort)
target_link_libraries(your_target PRIVATE jessesort)
```

The provided target requires C++20.

## Running the tests

With Make:

```bash
make test
```

Or with CMake/CTest:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

The maintained tests cover the public API, directional shortcuts, stability, custom comparators, and move-only values.

## Reproducing the benchmark suite

The maintained runner has one entry point:

```bash
python3 benchmarks/run.py benchmarks/configs/production.json
```

The production configuration contains exactly one `std::sort` baseline, the four maintained JesseSort owners, and the 70 input/size cells. Timed children run in fresh processes, deterministic paired inputs are used, correctness checks occur outside timed regions, and completed executions are durably journaled.

See [`docs/benchmarking.md`](docs/benchmarking.md) for the full protocol.

## Repository guide

```text
include/jessesort/   Public API and shipping implementation
benchmarks/          Canonical benchmark runner, inputs, configs, and reference results
tests/               Correctness/API tests
research/            Retained non-shipping variants and visualizations
docs/                Design, benchmarking protocol, experiment history, and roadmap
tools/               Comparison/development tooling
```

Shipping code does not depend on `research/`. Research variants are retained for reproducibility and architectural history, not as additional public APIs.

## Research history

JesseSort has been developed through a long sequence of controlled implementation and benchmarking experiments. The production README intentionally describes the algorithm that exists now rather than reproducing that history.

- [`docs/experiments.md`](docs/experiments.md) — condensed experiment/provenance record.
- [`docs/roadmap.md`](docs/roadmap.md) — current open work.
- [`research/README.md`](research/README.md) — retained research implementations.

## License

JesseSort is released under the [MIT License](LICENSE).
