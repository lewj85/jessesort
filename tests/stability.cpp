#include <jessesort/stable_sort.h>
#include <vector>
struct Item { int key; int order; };
int main() {
    std::vector<Item> v{{2,0},{1,1},{2,2},{1,3},{2,4}};
    jessesort::stable_sort(v, [](const Item& a, const Item& b){ return a.key < b.key; });
    if (v[0].order != 1 || v[1].order != 3) return 1;
    if (v[2].order != 0 || v[3].order != 2 || v[4].order != 4) return 2;
}
