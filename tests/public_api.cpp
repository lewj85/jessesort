#include <jessesort/jessesort.h>
#include <jessesort/jessesort_backbone.h>
#include <jessesort/jessesort_stable.h>
#include <jessesort/jessesort_noalloc.h>
#include <jessesort/sort.h>
#include <jessesort/stable_sort.h>
#include <vector>
#include <functional>

struct MoveOnly {
    int key;
    explicit MoveOnly(int k) : key(k) {}
    MoveOnly(const MoveOnly&) = delete;
    MoveOnly& operator=(const MoveOnly&) = delete;
    MoveOnly(MoveOnly&&) noexcept = default;
    MoveOnly& operator=(MoveOnly&&) noexcept = default;
};
struct MoveOnlyLess {
    bool operator()(const MoveOnly& a, const MoveOnly& b) const noexcept { return a.key < b.key; }
};

int main() {
    std::vector<int> a{3,1,2};
    jessesort::sort(a);
    jessesort::sort_inplace_noalloc(a);
    jessesort::sort(a, jessesort::inplace_noalloc);
    jessesort::noalloc::sort_bounded(a);
    jessesort::sort(a, jessesort::bounded_noalloc);
    jessesort::stable_sort(a);

    std::vector<std::uint32_t> scratch;
    const auto check_legacy_noalloc = [](auto sort) {
        std::vector<int> values{3, 1, 2};
        sort(values);
        return values == std::vector<int>{1, 2, 3};
    };
    if (!check_legacy_noalloc([](auto& values) { jessesort::sort_unstable_noalloc(values); }) ||
        !check_legacy_noalloc([](auto& values) { jessesort::noalloc::sort_adaptive(values); }) ||
        !check_legacy_noalloc([&](auto& values) {
            jessesort::sort_unstable_noalloc_with_scratch(values, scratch);
        }) ||
        !check_legacy_noalloc([&](auto& values) {
            jessesort::noalloc::sort_adaptive_with_scratch(values, scratch);
        })) return 1;

    std::vector<MoveOnly> m;
    m.emplace_back(3); m.emplace_back(1); m.emplace_back(2);
    jessesort::sort(m, MoveOnlyLess{});
    return 0;
}
