JesseSort Production Behavior Summary
======================================

This document is a high-level map of the four maintained production sorting
paths. It focuses only on current behavior and intentionally omits historical
experiment provenance and low-level implementation details.

The goal is to show the major routing decisions each production path makes.


======================================================================
1. Allocating production
======================================================================

Public entry:
    jessesort::sort(...)

High-level behavior:

    INPUT
      |
      +-- tiny input?
      |     |
      |     +-- yes --> tiny sort / trivial return
      |
      +-- move-only or expensive-move handling needed?
      |     |
      |     +-- yes --> indirect / index-oriented handling
      |                  |
      |                  +--> sort indirectly
      |                  +--> materialize final order
      |
      +-- large object?
      |     |
      |     +-- yes --> large-record mitigation / indirection path
      |
      +-- global natural-run prepass
      |     |
      |     +-- accepted
      |     |     |
      |     |     +--> normalize admitted runs
      |     |     +--> prepared-run merge
      |     |     +--> DONE
      |     |
      |     +-- rejected
      |           |
      |           +--> continue
      |
      +-- sparse / structured front-end checks
      |     |
      |     +-- E726 middle-density sparse disorder admitted?
      |     |     |
      |     |     +-- irregular eight-window density
      |     |     |     +--> whole-array fixed-128 repair + prepared merge
      |     |     |     +--> DONE
      |     |     |
      |     |     +-- E792 uniform nonzero count in all eight windows
      |     |           +--> preserve live-phase ownership
      |     |           +--> repair fixed-128 only inside Patience regions
      |     |
      |     +-- other exact / cheap structured case recognized?
      |           |
      |           +--> direct / prepared handling
      |           +--> DONE
      |
      +-- whole-input monotone / equality check
      |     |
      |     +-- accepted --> normalize if descending --> DONE
      |     |
      |     +-- rejected --> continue
      |
      +-- E796 sorted-noise specialist check
      |     |
      |     +-- only when already-computed initial run <512
      |     +-- very-light irregular near-monotone --> fixed-128 repair --> DONE
      |     +-- denser distributed near-monotone --> direct Patience --> DONE
      |     +-- otherwise --> continue unchanged
      |
      +-- live-phase classifier / decomposition
            |
            +-- monotone / strongly structured
            |     |
            |     +--> direct natural-run style handling
            |
            +-- patience-unfriendly / adversarial
            |     |
            |     +--> direct / fallback strategy
            |
            +-- patience-friendly
                  |
                  +--> dual-direction patience decomposition
                          |
                          +--> ascending-game piles
                          +--> descending-game piles
                          |
                          +--> reconstruct ascending physical runs
                          |      |
                          |      +-- descending piles normalized
                          |          during reconstruction
                          |
                          +--> merge reconstructed runs
                                 |
                                 +-- already ordered shortcut
                                 +-- reverse-disjoint shortcut
                                 +-- ordinary merge
                                 +-- galloping where profitable
                                 |
                                 +--> DONE


======================================================================
2. Adaptive noalloc production
======================================================================

Public entry:
    jessesort::noalloc::sort_bounded(...)

High-level behavior:

    INPUT
      |
      +-- tiny input?
      |     |
      |     +-- yes --> tiny sort / trivial return
      |
      +-- sparse / structured front-end checks
      |     |
      |     +-- cheap exact handling available?
      |           |
      |           +--> direct bounded handling
      |           +--> DONE
      |
      +-- whole-input monotone / equality check
      |     |
      |     +-- accepted --> normalize if descending --> DONE
      |     |
      |     +-- rejected --> continue
      |
      +-- E796 sorted-noise specialist check
      |     |
      |     +-- only when already-computed initial run <512
      |     +-- very-light irregular near-monotone --> fixed-128 repair --> DONE
      |     +-- denser distributed near-monotone --> direct Patience --> DONE
      |     +-- otherwise --> continue unchanged
      |
      +-- live-phase classifier / decomposition
            |
            +-- monotone / strongly structured
            |     |
            |     +--> normally detach as bounded monotone/ghost region
            |     +--> E790: after persistent Patience fragmentation +
            |          low ghost ownership + overlapping ghost history,
            |          suppress later detachments into Patience instead
            |
            +-- patience-unfriendly / adversarial
            |     |
            |     +--> bounded fallback path
            |
            +-- patience-friendly
                  |
                  +--> dual-direction patience decomposition
                          |
                          +--> bounded metadata / noalloc bookkeeping
                          |
                          +--> ascending-game piles
                          +--> descending-game piles
                          |
                          +--> reconstruct / materialize under
                          |    bounded-memory rules
                          |
                          +--> bounded merge strategy
                                 |
                                 +-- already ordered shortcut
                                 +-- reverse-disjoint shortcut
                                 +-- in-place / bounded merge
                                 |
                                 +--> DONE


======================================================================
3. Strict noalloc production
======================================================================

Public entry:
    jessesort::sort_inplace_noalloc(...)

High-level behavior:

    INPUT
      |
      +-- tiny input?
      |     |
      |     +-- yes --> tiny sort / trivial return
      |
      +-- global natural-run prepass
      |     |
      |     +-- accepted
      |     |     |
      |     |     +--> bounded natural-run representation
      |     |     +--> normalize admitted descending runs
      |     |     +--> bounded prepared-run merge
      |     |     +--> DONE
      |     |
      |     +-- rejected
      |           |
      |           +--> continue
      |
      +-- bounded sparse / structured checks
      |     |
      |     +-- safe exact handling available?
      |           |
      |           +--> bounded direct handling
      |           +--> DONE
      |
      +-- in-place live-phase decomposition
            |
            +-- monotone / strongly structured
            |     |
            |     +--> bounded direct handling
            |
            +-- patience-unfriendly / adversarial
            |     |
            |     +--> in-place bounded fallback
            |
            +-- patience-friendly
                  |
                  +--> dual-direction patience decomposition
                          |
                          +--> fixed / bounded metadata ownership
                          |
                          +--> descriptor capacity exceeded?
                          |     |
                          |     +-- yes --> hard bounded fallback
                          |     |
                          |     +-- no --> continue
                          |
                          +--> reconstruct / materialize
                          |    under in-place memory rules
                          |
                          +--> in-place bounded merge
                                 |
                                 +-- mature top-level-trimmed region merge
                                 +-- already ordered shortcut
                                 +-- reverse-disjoint shortcut
                                 +-- bounded in-place merge
                                 |
                                 +--> DONE


======================================================================
4. Stable allocating production
======================================================================

Public entry:
    jessesort::stable_sort(...)

High-level behavior:

    INPUT
      |
      +-- already nondecreasing?
      |     |
      |     +-- yes --> DONE (already stable; no tags allocated)
      |
      +-- long nondecreasing prefix and/or suffix (>=25%)?
      |     |
      |     +-- yes --> preserve those spans physically and implicitly stable
      |                 |
      |                 +--> tag only the middle remainder by original index
      |                 +--> sort tags through the maintained two-game allocating engine
      |                 +--> repair equal-key tag runs by original order
      |                 +--> realize tagged middle once
      |                 +--> stable-merge adjacent implicit spans
      |                 +--> DONE
      |
      +-- otherwise
            |
            +--> n <= 65,535: use the maintained uint16 tag path
            +--> larger n: use uint32 tags with the combined-arena backend
            +--> sort tags through the maintained two-game allocating engine
            +--> repair equal-key tag runs only after value order is final
            |      +-- large run already index-increasing --> no work
            |      +-- large scrambled run --> representation-width radix repair
            |      +-- small run --> std::sort indices
            +--> realize permutation once
            +--> DONE

Properties:
    - stable under comparator equivalence
    - stability logic stays out of Patience insertion and merge tiers
    - uses allocation/index indirection; not a noalloc API
    - current stable production owner is E863 (E850 representation split + locality-aware structural repair)


======================================================================
Side-by-side behavior summary
======================================================================

Feature / behavior                    Allocating    Bounded      In-place     Stable
-------------------------------------------------------------------------------------
Global natural-run prepass            YES           NO           YES          via tagged owner
Large-object mitigation               YES           variant      variant      index-oriented
Move-only / indirect handling         YES           bounded      bounded      YES
Live-phase routing                    YES           YES          YES          via tag sort
Dual-direction patience               YES           YES          YES          via tag sort
Ascending + descending games          YES           YES          YES          via tag sort
Descending pile normalization         YES           YES          YES          via tag sort
Already-ordered merge shortcut        YES           YES          YES          YES
Reverse-disjoint merge shortcut       YES           YES          YES          via tag sort
n-sized temporary storage allowed     YES           NO           NO           YES
Stable comparator-equivalence order   NO            NO           NO           YES
In-place worst-case bounded contract    NO            NO           YES          NO
Hard bounded overflow fallback        NO            variant      YES          NO


======================================================================
Very high-level mental model
======================================================================

Allocating:

    Try global and local structure shortcuts first.
    Otherwise route through live-phase.
    If patience is selected, build dual-direction piles,
    reconstruct sorted runs, and merge them.

Bounded noalloc:

    Enter bounded structure detection and live-phase directly.
    Use the same broad decomposition ideas as allocating,
    but keep auxiliary memory bounded.

In-place noalloc:

    First try a bounded global natural-run representation.
    Otherwise use in-place live-phase with bounded metadata.
    If bounded representation cannot safely continue,
    fall back while preserving the in-place worst-case contract.

Stable allocating:

    Preserve already-stable long edge spans when possible.
    Tag the remaining material by original index, sort tags through
    the two-game allocating engine, repair only final equal-key runs,
    then realize and stable-merge implicit spans.


======================================================================
Optional scratch APIs
======================================================================

The four trees above describe the primary maintained production APIs.

Caller-supplied scratch variants are also available:

    Bounded scratch API
        - caller provides workspace
        - scratch admission occurs before the ordinary bounded-workspace body

    In-place scratch API
        - caller provides workspace
        - preserves the in-place bounded behavior contract
