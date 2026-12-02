# E877 — Xeon 8573C stage attribution of low-density descending asymmetry

CPU: Intel Xeon Platinum 8573C
Protocol: 100 ABCDE executions, timed child CPU0 / controller CPU1; primary paired comparisons use C/D/E positions only. SortedNoise/ReverseNoise are exact reflected pairs under the E868 generator.

## Route census

| Noise | E792 direct sparse | E796 sparse route | fallthrough |
|---:|---:|---:|---:|
| 1% | 0/100 | 51/100 | 49/100 |
| 2% | 3/100 | 95/100 | 2/100 |
| 5% | 93/100 | 7/100 | 0/100 |

The reverse member had the exact directional counterpart of each route decision (E792 Descending or E796 route 3), so route admission itself remained symmetric across each exact pair.

## CDE paired stage timing

| Noise | Full reverse penalty | E732 prepass Δ | E792 detector Δ | normalized Sparse128 repair Δ | E796 router Δ |
|---:|---:|---:|---:|---:|---:|
| 1% | +6.03% (+53.9 µs) | +0.029 µs | -0.001 µs | +27.5 µs | -0.001 µs |
| 2% | +5.93% (+50.6 µs) | +0.006 µs | -0.002 µs | -12.2 µs | -0.001 µs |
| 5% | +2.56% (+34.7 µs) | +0.001 µs | +0.001 µs | -4.4 µs | +0.000 µs |

## Interpretation

- The production-path directional penalty persists under E877 instrumentation, but its magnitude moves with the diagnostic harness, confirming that this is a microarchitecture-sensitive effect rather than a stable additive tax.
- Route admission is directionally symmetric for every paired seed in the census; the reverse member takes the corresponding descending route.
- E732 prepass, E792 detector, and E796 router costs are orders of magnitude too small to explain the full gap.
- Normalized Sparse128 repair accounts for a meaningful portion of the 1% case in this cohort, but is neutral/faster for reverse at 2% and 5%; it therefore does not provide a consistent causal stage.
- Combined with E870 G/H, no isolated stage has a stable Xeon-only excess matching the end-to-end penalty. The residual is best treated as an emergent CPU-sensitive interaction among control-flow/cache/code-layout state rather than a localized algorithmic defect. This does not prove the implementation is mathematically direction-symmetric; it means further subdivision has poor expected engineering value without a new mechanism or stronger regression.

## Decision

Close the E870/E877 asymmetry investigation with no production change. Reopen only if (a) the penalty grows materially in a future production owner, (b) another CPU reproduces a comparably large low-density descending gap, or (c) a new representation changes sparse normalization/repair enough to create a fresh causal hypothesis. Do not add CPU- or family-specific routing.
