#pragma once
#include <jessesort/detail/noalloc_inplace.h>
#include <jessesort/detail/noalloc_fallback.h>
#include <array>
#include <type_traits>

namespace e880_balanced_runtime {

template <class It, class T, class Less>
void mergeRecursiveSmallerSideBuffered(It first, It middle, It last, Less less,
                                       T* scratch, std::size_t scratchCapacity,
                                       bool allowBuffer) {
    const auto n1 = middle - first, n2 = last - middle;
    if (n1 == 0 || n2 == 0) return;
    if (!less(*middle, *(middle - 1))) return;
    if (!less(*first, *(last - 1))) { std::rotate(first, middle, last); return; }
    if (n1 + n2 == 2) { if (less(*middle, *first)) std::iter_swap(first, middle); return; }

    if (allowBuffer && static_cast<std::size_t>(std::min(n1, n2)) <= scratchCapacity) {
        jessesort::rust_unstable_noalloc_detail::mergeBufferedLeafNoAlloc(
            first, middle, last, less, scratch);
        return;
    }

    It firstCut, secondCut;
    if (n1 > n2) {
        firstCut = first + n1 / 2;
        secondCut = std::lower_bound(middle, last, *firstCut, less);
    } else {
        secondCut = middle + n2 / 2;
        firstCut = std::upper_bound(first, middle, *secondCut,
            [&](const auto& value, const auto& element) { return less(value, element); });
    }
    It newMiddle = std::rotate(firstCut, middle, secondCut);
    mergeRecursiveSmallerSideBuffered(first, firstCut, newMiddle, less,
                                      scratch, scratchCapacity, true);
    mergeRecursiveSmallerSideBuffered(newMiddle, secondCut, last, less,
                                      scratch, scratchCapacity, true);
}

template <class T, class Less>
void mergePairCandidate(std::vector<T>& a, std::size_t begin,
                        std::size_t middle, std::size_t end, Less less) {
    constexpr std::size_t kScratchBytes = 8192;
    constexpr std::size_t kCapacity = kScratchBytes / sizeof(T);
    auto first = a.begin() + static_cast<std::ptrdiff_t>(begin);
    auto mid = a.begin() + static_cast<std::ptrdiff_t>(middle);
    auto last = a.begin() + static_cast<std::ptrdiff_t>(end);
    if (first == mid || mid == last) return;
    if (!less(*mid, *(mid - 1))) return;
    if (!less(*first, *(last - 1))) { std::rotate(first, mid, last); return; }
    first = std::upper_bound(first, mid, *mid, less);
    last = std::lower_bound(mid, last, *(mid - 1), less);
    if (first == mid || mid == last) return;
    if constexpr (kCapacity >= 2) {
        using Storage = std::aligned_storage_t<sizeof(T), alignof(T)>;
        std::array<Storage, kCapacity> storage;
        T* scratch = reinterpret_cast<T*>(storage.data());
        mergeRecursiveSmallerSideBuffered(first, mid, last, less, scratch, kCapacity, false);
    } else {
        jessesort::allocation_free_low_run::mergeRecursiveNoAlloc(first, mid, last, less);
    }
}

template <class T, class Less>
void mergeNaturalRunsCandidate(
    std::vector<T>& a,
    std::array<jessesort::allocation_free_bounded::RunDesc,
               jessesort::allocation_free_low_run::kMaxRuns>& runs,
    std::size_t runCount, Less less) {
    for (std::size_t r = 0; r < runCount; ++r)
        if (runs[r].descending)
            std::reverse(a.begin() + static_cast<std::ptrdiff_t>(runs[r].begin),
                         a.begin() + static_cast<std::ptrdiff_t>(runs[r].end));
    while (runCount > 1) {
        std::size_t out = 0;
        for (std::size_t r = 0; r < runCount; r += 2) {
            if (r + 1 == runCount) { runs[out++] = {runs[r].begin, runs[r].end, false}; continue; }
            const auto b=runs[r].begin,m=runs[r].end,e=runs[r+1].end;
            mergePairCandidate(a,b,m,e,less);
            runs[out++]={b,e,false};
        }
        runCount=out;
    }
}

template<class T, class Less>
__attribute__((noinline)) bool tryPrepass(std::vector<T>& a, Less less, bool enable) {
    constexpr std::size_t kPrefix = 64;
    const std::size_t n = a.size();
    if (n < 50000) return false;
    bool prefixAsc = true, prefixDesc = true;
    for (std::size_t i = 1; i < kPrefix; ++i) {
        if (less(a[i], a[i - 1])) prefixAsc = false;
        if (less(a[i - 1], a[i])) prefixDesc = false;
        if (!prefixAsc && !prefixDesc) return false;
    }
    if (prefixAsc == prefixDesc) return false;
    const bool prefixDescending = prefixDesc;
    bool coarseBreak = false; std::size_t previous=0;
    for(std::size_t sample=1;sample<9;++sample){const std::size_t index=((n-1)*sample)/8; const bool br=prefixDescending?less(a[previous],a[index]):less(a[index],a[previous]); if(br){coarseBreak=true;break;} previous=index;}
    if(!coarseBreak)return false;
    std::array<jessesort::allocation_free_bounded::RunDesc,jessesort::allocation_free_low_run::kMaxRuns> runs{};
    std::size_t rc=0,i=0; bool firstTwoOverlap=true;
    while(i<n){if(rc==runs.size())return false;const std::size_t begin=i;if(i+1==n){runs[rc++]={begin,n,false};break;}const bool descending=less(a[i+1],a[i]);i+=2;if(descending)while(i<n&&less(a[i],a[i-1]))++i;else while(i<n&&!less(a[i],a[i-1]))++i;runs[rc++]={begin,i,descending};if(rc>=2&&rc<=3){const auto L=runs[rc-2],R=runs[rc-1];const T&l0=a[L.begin];const T&l1=a[L.end-1];const T&r0=a[R.begin];const T&r1=a[R.end-1];const T&lmin=less(l1,l0)?l1:l0;const T&lmax=less(l1,l0)?l0:l1;const T&rmin=less(r1,r0)?r1:r0;const T&rmax=less(r1,r0)?r0:r1;firstTwoOverlap&=less(rmin,lmax)&&less(lmin,rmax);if(rc==3&&firstTwoOverlap&&i<=8192)return false;}}
    if(rc<=1)return false;
    if(jessesort::allocation_free_bounded::cheapMergeGeometryOnly(a,runs,rc,less)){jessesort::allocation_free_bounded::sortCheapNaturalRunsNoAlloc(a,runs,rc,less);return true;}
    if(jessesort::allocation_free_low_run::repeatedOverlapGeometry(a,runs,rc,less))return false;
    if (rc == 2 && enable) {
        const std::size_t l0=runs[0].end-runs[0].begin, l1=runs[1].end-runs[1].begin;
        const std::size_t lo=std::min(l0,l1), hi=std::max(l0,l1);
        if (lo*4 >= hi*3) { mergeNaturalRunsCandidate(a,runs,rc,less); return true; }
    }
    bool hasDescending=false; for(std::size_t r=0;r<rc;++r) hasDescending|=runs[r].descending;
    if(hasDescending) jessesort::rust_unstable_noalloc_detail::mergeNaturalRunsLeafBufferedNoAlloc(a,runs,rc,less);
    else jessesort::rust_unstable_noalloc_detail::mergeNaturalRunsTopLevelTrimmedNoAlloc(a,runs,rc,less);
    return true;
}

template<class T,class Less>
__attribute__((noinline)) void sortRuntime(std::vector<T>& values, Less less, bool enable) {
    if(values.size()>=50000 && tryPrepass(values,less,enable)) return;
    jessesort::allocation_free_live_phase_bounded::sortImpl<T,Less,false>(values,less);
}

template<class T,class Less=std::less<T>>
void control(std::vector<T>& values, Less less=Less{}) { sortRuntime(values,less,false); }
template<class T,class Less=std::less<T>>
void candidate(std::vector<T>& values, Less less=Less{}) { sortRuntime(values,less,true); }
}
