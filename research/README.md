# JesseSort Research

This tree contains experimental variants, frozen controls, and visualization code. It is not part of the installed/public library.

Production code under `include/jessesort/` must never include files from `research/`. Research variants may include production internals for controlled experiments.

Experiment provenance is recorded in `docs/experiments.md`; current work is in `docs/roadmap.md`.

## E882 structural routing

The [E882 results](results/e882/) retain the E882A first-eight-run profile summaries, the E882F seed8 comparison over the full roster, and the E882G forced-backend audit. E882F and E882G ran on Xeon 8573C. The snapshot preserves the summaries but lacks the exact candidate headers, forced-backend wrappers, configs, and raw journals for those two runs.

`e882_run_profile.cpp` is the E882A non-overlapping maximal-run diagnostic. Build and run it from the repository root:

```sh
g++ -std=c++20 -O2 research/e882_run_profile.cpp -o /tmp/jessesort-run-profile
/tmp/jessesort-run-profile 100000 100 > /tmp/jessesort-run-profile.csv
```

`e882_frontend_profile.cpp` is the earlier adjacent-edge direction-change diagnostic. Its segment counts use different boundaries. Use the maximal-run profiler for the E882A/E882G structural comparisons and `benchmarks/run.py` for timing.

Older experiments and superseded benchmark harnesses can be recovered from the repository's September 2026 history where available. Experiment log paths reflect the tree at the time of each run.
