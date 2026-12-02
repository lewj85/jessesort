#pragma once

#include <cstddef>
#include <span>

namespace jessesort::detail {

enum class SparseMiddleDensityDirection : unsigned char {
    None,
    Ascending,
    Descending,
};

// E726 middle-density distributed sparse-disorder admission policy.
//
// This is intentionally realization-agnostic so allocating and allocation-free
// production pipelines make the same generic front-end decision. A caller that
// admits the input is responsible for choosing a realization compatible with
// its allocation/complexity contract.
template<class T, class Less>
inline SparseMiddleDensityDirection sparseMiddleDensityDirection(std::span<const T> values, Less less,
                                                                  bool* uniformWindows = nullptr) {
    if (uniformWindows) *uniformWindows = false;
    constexpr std::size_t kMinN = 10000;
    constexpr std::size_t kWindow = 64;
    constexpr std::size_t kWindows = 8;
    const std::size_t n = values.size();
    if (n < kMinN) return SparseMiddleDensityDirection::None;

    // Test sparse disorder relative to either global monotone direction.  The
    // original E726 gate counted only ascending-order inversions, which made
    // the shortcut unavailable to the exact descending analogue.
    const auto admitsDirection = [&](bool descending) {
        const auto violation = [&](const T& previous, const T& current) {
            return descending ? less(previous, current) : less(current, previous);
        };

        unsigned prefixInv = 0;
        for (std::size_t i = 1; i < 8; ++i)
            prefixInv += static_cast<unsigned>(violation(values[i - 1], values[i]));
        if (prefixInv > 2) return false;

        unsigned totalInv = 0;
        unsigned nonzeroWindows = 0;
        unsigned firstNonzero = 0;
        bool allNonzeroEqual = true;
        for (std::size_t w = 0; w < kWindows; ++w) {
            const std::size_t start = ((n - kWindow) * (2 * w + 1)) / (2 * kWindows);
            unsigned inv = 0;
            for (std::size_t i = start + 1; i < start + kWindow; ++i)
                inv += static_cast<unsigned>(violation(values[i - 1], values[i]));
            if (inv) {
                ++nonzeroWindows;
                if (firstNonzero == 0) firstNonzero = inv;
                else if (inv != firstNonzero) allNonzeroEqual = false;
            }
            if (inv > 16) return false;
            totalInv += inv;
            if (totalInv > 64) return false;
            const std::size_t remaining = kWindows - (w + 1);
            if (nonzeroWindows + remaining < 6) return false;
        }
        if (nonzeroWindows < 6 || totalInv < 18) return false;
        if (uniformWindows) *uniformWindows = (nonzeroWindows == kWindows && allNonzeroEqual);
        return true;
    };

    if (admitsDirection(false)) return SparseMiddleDensityDirection::Ascending;
    if (admitsDirection(true)) return SparseMiddleDensityDirection::Descending;
    return SparseMiddleDensityDirection::None;
}

template<class T, class Less>
inline bool sparseMiddleDensityCandidate(std::span<const T> values, Less less) {
    return sparseMiddleDensityDirection<T, Less>(values, less) !=
           SparseMiddleDensityDirection::None;
}

} // namespace jessesort::detail
