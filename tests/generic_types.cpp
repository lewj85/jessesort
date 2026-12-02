#include <jessesort/sort.h>
#include <algorithm>
#include <memory>
#include <vector>
int main() {
    std::vector<int> a{1,4,2,3};
    jessesort::sort(a, std::greater<int>{});
    if (!std::is_sorted(a.begin(), a.end(), std::greater<int>{})) return 1;
    std::vector<std::unique_ptr<int>> m;
    m.emplace_back(new int(3)); m.emplace_back(new int(1)); m.emplace_back(new int(2));
    jessesort::sort(m, [](auto const& x, auto const& y){ return *x < *y; });
    if (!m[0] || !m[1] || !m[2] || *m[0] != 1 || *m[1] != 2 || *m[2] != 3) return 2;
}
