#include <jessesort/jessesort.h>
#include <jessesort/sort.h>
#include <jessesort/detail/sort_engine.h>
#include <jessesort/detail/noalloc_bounded.h>
#include <jessesort/detail/noalloc_inplace.h>
#include <jessesort/detail/sparse.h>
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <span>
#include <vector>

static std::vector<int> long_runs(bool mirror) {
    std::vector<int> v;
    v.reserve(60000);
    for (int i=0;i<20000;++i) v.push_back(i);
    for (int i=0;i<20000;++i) v.push_back(-50000+i);
    for (int i=0;i<20000;++i) v.push_back(50000+i);
    if (mirror) for (int& x: v) x = -x;
    return v;
}

static std::vector<int> sparse_case(bool mirror) {
    std::vector<int> v(100000);
    for (int i=0;i<100000;++i) v[i]=i;
    // Put four local adjacent inversions in each of the eight sampled windows.
    constexpr std::size_t W=64, K=8;
    for (std::size_t w=0; w<K; ++w) {
        const std::size_t start=((v.size()-W)*(2*w+1))/(2*K);
        for (std::size_t j=4;j<=16;j+=4) std::swap(v[start+j-1],v[start+j]);
    }
    if (mirror) for (int& x: v) x = -x;
    return v;
}

static void require(bool ok) { if (!ok) std::abort(); }

int main(){
    std::less<int> less;
    {
        auto a=long_runs(false), d=long_runs(true);
        bool aa=jessesort::simulated_direct_live_phase::tryGlobalNaturalRunPrepassE732(a,less);
        bool dd=jessesort::simulated_direct_live_phase::tryGlobalNaturalRunPrepassE732(d,less);
        require(aa && dd && aa==dd);
        require(std::is_sorted(a.begin(),a.end()));
        require(std::is_sorted(d.begin(),d.end()));
    }
    {
        auto a=long_runs(false), d=long_runs(true);
        bool aa=jessesort::allocation_free_live_phase_inplace::tryE729PrepassStrict(a,less);
        bool dd=jessesort::allocation_free_live_phase_inplace::tryE729PrepassStrict(d,less);
        require(aa && dd && aa==dd);
        require(std::is_sorted(a.begin(),a.end()));
        require(std::is_sorted(d.begin(),d.end()));
    }
    {
        auto a=sparse_case(false), d=sparse_case(true);
        bool aa=jessesort::detail::sparseMiddleDensityCandidate<int>(std::span<const int>(a),less);
        bool dd=jessesort::detail::sparseMiddleDensityCandidate<int>(std::span<const int>(d),less);
        require(aa && dd && aa==dd);
    }
    // Public production paths must sort both directions after the shortcut changes.
    for (int which=0; which<3; ++which) {
        for (bool mirror: {false,true}) {
            auto v=long_runs(mirror);
            if (which==0) jessesort::sort(v);
            else if (which==1) jessesort::noalloc::sort_bounded(v);
            else jessesort::sort_inplace_noalloc(v);
            require(std::is_sorted(v.begin(),v.end()));
        }
    }
}
