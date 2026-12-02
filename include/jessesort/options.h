#pragma once

namespace jessesort {
struct inplace_noalloc_t { explicit constexpr inplace_noalloc_t() = default; };
struct bounded_noalloc_t { explicit constexpr bounded_noalloc_t() = default; };
inline constexpr inplace_noalloc_t inplace_noalloc{};
inline constexpr bounded_noalloc_t bounded_noalloc{};
} // namespace jessesort
