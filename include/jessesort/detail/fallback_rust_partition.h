#pragma once
#include <algorithm>
#include <bit>
#include <cstddef>
#include <functional>
#include <vector>
#include <jessesort/detail/patience_base.h>

namespace jessesort::experimental::e867_rust_diff_common {
namespace cur = jessesort::simulated_legacy;

enum class Mode {
    Base,
    RustPivot,
    RustDepth,
    RustAncestor,
    NoEqualLeafScan,
    RustInitialRun,
    RustTopInsertion20,
    RustNoInlineNetworks,
    ComboNetworksAncestorNoEqual,
    RustPartitionNoInline,
    RustPartitionAncestor,
    RustPartitionNoEqual,
};

template <typename T, typename Less>
inline std::size_t rustMedian3Index(T* base, std::size_t a, std::size_t b, std::size_t c, Less& less) {
    const bool x = less(base[a], base[b]);
    const bool y = less(base[a], base[c]);
    if (x == y) {
        const bool z = less(base[b], base[c]);
        return (z ^ x) ? c : b;
    }
    return a;
}

template <typename T, typename Less>
inline std::size_t rustMedian3RecIndex(T* base, std::size_t a, std::size_t b, std::size_t c,
                                       std::size_t n, Less& less) {
    if (n * 8 >= 64) {
        const std::size_t n8 = n / 8;
        a = rustMedian3RecIndex(base, a, a + n8 * 4, a + n8 * 7, n8, less);
        b = rustMedian3RecIndex(base, b, b + n8 * 4, b + n8 * 7, n8, less);
        c = rustMedian3RecIndex(base, c, c + n8 * 4, c + n8 * 7, n8, less);
    }
    return rustMedian3Index(base, a, b, c, less);
}

template <typename T, typename Less>
inline std::size_t rustPivotIndex(T* v, std::size_t len, Less& less) {
    const std::size_t n8 = len / 8;
    const std::size_t a = 0, b = n8 * 4, c = n8 * 7;
    if (len < 64) return rustMedian3Index(v, a, b, c, less);
    return rustMedian3RecIndex(v, a, b, c, n8, less);
}

template <typename T, typename Less>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void rustNetwork9NoInline(T* a, Less less) {
    cur::highEntropyCompareExchange(a,0,3,less); cur::highEntropyCompareExchange(a,1,7,less);
    cur::highEntropyCompareExchange(a,2,5,less); cur::highEntropyCompareExchange(a,4,8,less);
    cur::highEntropyCompareExchange(a,0,7,less); cur::highEntropyCompareExchange(a,2,4,less);
    cur::highEntropyCompareExchange(a,3,8,less); cur::highEntropyCompareExchange(a,5,6,less);
    cur::highEntropyCompareExchange(a,0,2,less); cur::highEntropyCompareExchange(a,1,3,less);
    cur::highEntropyCompareExchange(a,4,5,less); cur::highEntropyCompareExchange(a,7,8,less);
    cur::highEntropyCompareExchange(a,1,4,less); cur::highEntropyCompareExchange(a,3,6,less);
    cur::highEntropyCompareExchange(a,5,7,less); cur::highEntropyCompareExchange(a,0,1,less);
    cur::highEntropyCompareExchange(a,2,4,less); cur::highEntropyCompareExchange(a,3,5,less);
    cur::highEntropyCompareExchange(a,6,8,less); cur::highEntropyCompareExchange(a,2,3,less);
    cur::highEntropyCompareExchange(a,4,5,less); cur::highEntropyCompareExchange(a,6,7,less);
    cur::highEntropyCompareExchange(a,1,2,less); cur::highEntropyCompareExchange(a,3,4,less);
    cur::highEntropyCompareExchange(a,5,6,less);
}

template <typename T, typename Less>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void rustNetwork13NoInline(T* a, Less less) {
    static constexpr unsigned p[][2] = {{0,12},{1,10},{2,9},{3,7},{5,11},{6,8},{1,6},{2,3},{4,11},{7,9},{8,10},{0,4},{1,2},{3,6},{7,8},{9,10},{11,12},{4,6},{5,9},{8,11},{10,12},{0,5},{3,8},{4,7},{6,11},{9,10},{0,1},{2,5},{6,9},{7,8},{10,11},{1,3},{2,4},{5,6},{9,10},{1,2},{3,4},{5,7},{6,8},{2,3},{4,5},{6,7},{8,9},{3,4},{5,6}};
    for (const auto& q : p) cur::highEntropyCompareExchange(a,q[0],q[1],less);
}

template <typename T, typename Less>
inline void rustInsertionFinishNoInlineNetworks(T* a, std::size_t n, Less less) {
    if (n < 2) return;
    std::size_t pre=1;
    if (n >= 13) { rustNetwork13NoInline(a,less); pre=13; }
    else if (n >= 9) { rustNetwork9NoInline(a,less); pre=9; }
    for (std::size_t i=pre;i<n;++i) {
        T x=a[i];
        if (!less(x,a[i-1])) continue;
        std::size_t j=i;
        do { a[j]=a[j-1]; --j; } while (j && less(x,a[j-1]));
        a[j]=x;
    }
}

template <typename T, typename Less>
inline void rustSmallSortNoInlineNetworks(T* a, std::size_t n, Less less) {
    if (n < 18) { rustInsertionFinishNoInlineNetworks(a,n,less); return; }
    const std::size_t mid=n/2;
    T* region=a; std::size_t regionLen=mid;
    for (;;) {
        rustInsertionFinishNoInlineNetworks(region,regionLen,less);
        if (region != a) break;
        region=a+mid; regionLen=n-mid;
    }
    std::array<T,32> scratch{};
    const T* left=a; const T* right=a+mid;
    const T* leftRev=a+mid-1; const T* rightRev=a+n-1;
    T* dst=scratch.data(); T* dstRev=scratch.data()+n-1;
    for (std::size_t k=0;k<mid;++k) {
        const bool takeLeft=!less(*right,*left);
        const T* srcUp=takeLeft?left:right; *dst++=*srcUp;
        left += static_cast<std::size_t>(takeLeft); right += static_cast<std::size_t>(!takeLeft);
        const bool takeRightRev=!less(*rightRev,*leftRev);
        const T* srcDown=takeRightRev?rightRev:leftRev; *dstRev--=*srcDown;
        rightRev -= static_cast<std::size_t>(takeRightRev); leftRev -= static_cast<std::size_t>(!takeRightRev);
    }
    if (n & 1u) { const T* leftEnd=leftRev+1; *dst=*((left<leftEnd)?left:right); }
    std::copy_n(scratch.begin(),n,a);
}

template <Mode M, typename T, typename Less>
void quicksort(T* a, std::size_t n, int depth, Less less, bool hasAncestor=false, T ancestor=T{}) {
    for (;;) {
        if (n <= 32) {
            if constexpr (M != Mode::NoEqualLeafScan && M != Mode::ComboNetworksAncestorNoEqual && M != Mode::RustPartitionNoEqual) {
                if constexpr (cur::specializedIntegralEligible<T,Less>) {
                    if (n >= 18) {
                        bool allEqual=true;
                        for (std::size_t i=1;i<n;++i) if (a[i]!=a[0]) { allEqual=false; break; }
                        if (allEqual) return;
                    }
                }
            }
            if constexpr (M == Mode::RustNoInlineNetworks || M == Mode::ComboNetworksAncestorNoEqual || M == Mode::RustPartitionNoInline) {
                rustSmallSortNoInlineNetworks(a,n,less);
            } else {
                if (n < 18) cur::highEntropyInsertionFinish(a,n,less);
                else if constexpr (cur::specializedIntegralEligible<T,Less>) cur::highEntropySmallSortIpnsortStyle(a,n,less);
                else cur::highEntropySmallSortBaseline(a,n,less);
            }
            return;
        }
        if (depth <= 0) { cur::highEntropyHeapSortFallback(a,n,less); return; }
        std::size_t pi;
        if constexpr (M == Mode::RustPivot) pi=rustPivotIndex(a,n,less);
        else pi=cur::highEntropyPivotIndex(a,n,less,true);
        const T pivot=a[pi];
        bool ancEq=false;
        if (hasAncestor) {
            if constexpr (M == Mode::RustAncestor || M == Mode::ComboNetworksAncestorNoEqual || M == Mode::RustPartitionAncestor) ancEq=!less(ancestor,pivot);
            else ancEq=cur::highEntropyAncestorEquivalent(ancestor,pivot,less);
        }
        if (ancEq) {
            const std::size_t eq=cur::highEntropyCyclicPred(a,n,[&](const T& x){ return !less(ancestor,x); });
            a += eq; n -= eq; --depth; hasAncestor=false; ancestor=T{}; continue;
        }
        std::size_t p;
        p=cur::highEntropyPartitionIpnsortStyle8KnownPivot(a,n,pi,less,pivot);
        quicksort<M>(a,p,depth-1,less,false,T{});
        a += p+1; n -= p+1; --depth; hasAncestor=true; ancestor=pivot;
    }
}

template <Mode M, class T, class Less=std::less<T>>
inline void sort(std::vector<T>& values, Less less=Less{}) {
    const std::size_t n=values.size();
    if (n < 2) return;
    if constexpr (M == Mode::RustTopInsertion20) {
        if (n <= 20) { cur::highEntropyInsertionFinish(values.data(),n,less); return; }
    }
    if constexpr (M == Mode::RustInitialRun) {
        std::size_t run=2;
        const bool desc=less(values[1],values[0]);
        if (desc) while (run<n && less(values[run],values[run-1])) ++run;
        else while (run<n && !less(values[run],values[run-1])) ++run;
        if (run==n) { if (desc) std::reverse(values.begin(),values.end()); return; }
    }
    int depth;
    if constexpr (M == Mode::RustDepth) depth=2*static_cast<int>(std::bit_width(n|std::size_t{1})-1);
    else depth=2*static_cast<int>(std::bit_width(n));
    quicksort<M>(values.data(),n,depth,less,false,T{});
}
}
