#pragma once

// JesseSort simulated-direct live-phase production candidate.
//
// Unlike the earlier phase-map pipeline, phase boundaries are discovered,
// extended, classified, and routed locally during execution rather than
// precomputed as one whole-input map.
//
// Lineage: E691 architecture -> E701 classifier -> E706 endpoint shortcuts
//          -> E723 geometry-gated tier-0 gallop
//          -> E726 middle-density sparse-disorder bypass
//          -> E732 global natural-run prepass with endpoint preservation
//          -> E779 small all-overlap natural-run bailout
//          -> E738 dense-disorder large-object compact-index realization.
//          -> E750 selective 20% merge-boundary precompaction (target >=32).
//          -> E796 post-monotone sorted-noise regime router.
//          -> E866 exact Rust cyclic partition for Direct-region high-entropy fallback.
//
// E691 established the phase-local per-game T=9 pressure-overflow architecture.
// E701 replaced the chunk classifier with the M=16 / k=4 tails-only probe.
// E706 imported ordered and reverse-disjoint outer-merge endpoint shortcuts.
// E723 added conservative local-geometry-gated galloping at outer merge tier 0.
// E726 added the middle-density distributed sparse-disorder bypass using
// fixed 128-element local repair only inside its validated admission band.
// E732 added the size-gated whole-input natural-run prepass, preserving E706
// endpoint shortcuts and falling through to live-phase when admission rejects.
// E738 sorts 32-bit indices and realizes one final in-place permutation when
// sizeof(T)>=32 and distributed local probes find dense direction switching.
// E750 selectively precompacts a small excess of realized runs down to the
// lower power-of-two merge boundary when that target is at least 32.

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <type_traits>
#include <vector>

#include <jessesort/detail/classify.h>
#include <jessesort/detail/phase_range.h>
#include <jessesort/detail/sparse.h>
#include <jessesort/detail/fallback_rust_partition.h>

namespace jessesort::experimental::e879f_merge_isolation {
inline thread_local bool g_enable_t9_valve = true;
inline thread_local bool g_e879_virtual_desc = false;
inline thread_local int g_e879_merge_mode = 1; // 1=reverse iterators, 2=raw decrement indices, 3=deferred materialize

enum class ChunkType : unsigned char { MonotoneAsc, MonotoneDesc, Direct, Patience };

struct RouteStats {
    std::size_t monotoneAscRegions = 0;
    std::size_t monotoneDescRegions = 0;
    std::size_t directRegions = 0;
    std::size_t patienceRegions = 0;
    std::size_t gallopDoublings = 0;
};

inline thread_local RouteStats* g_route_stats = nullptr;
inline void setRouteStats(RouteStats* stats) { g_route_stats = stats; }

template<class T, class Less>
ChunkType classifyChunk(std::span<const T> x, Less less) {
    if (x.size() < 2) return ChunkType::Patience;
    const std::size_t probe8 = std::min<std::size_t>(8, x.size());
    bool asc = true, desc = true;
    for (std::size_t i = 1; i < probe8; ++i) {
        if (less(x[i], x[i-1])) asc = false;
        if (less(x[i-1], x[i])) desc = false;
    }
    if (probe8 >= 4 && asc && !desc) return ChunkType::MonotoneAsc;
    if (probe8 >= 4 && desc && !asc) return ChunkType::MonotoneDesc;
    if (asc && desc) return ChunkType::MonotoneAsc; // equal prefix; exact extension decides.

    // E701 classifier: tiny tails-only dual-Patience viability probe.
    // Preserve E691 local-direction assignment, but classify from total tail
    // count only.  The E700 1000-trial sweep selected M=16, k=4.
    constexpr std::size_t M = 16;
    constexpr std::size_t kPatienceTailThreshold = 4;
    const std::size_t m = std::min<std::size_t>(M, x.size());
    std::array<std::size_t, M> at{}, dt{};
    std::size_t na = 0, nd = 0;
    bool useDesc = m >= 2 && less(x[1], x[0]);

    auto ap = [&](std::size_t vi) {
        std::size_t lo = 0, hi = na;
        while (lo < hi) {
            const std::size_t mid = lo + (hi - lo) / 2;
            if (less(x[vi], x[at[mid]])) lo = mid + 1;
            else hi = mid;
        }
        return lo;
    };
    auto dp = [&](std::size_t vi) {
        std::size_t lo = 0, hi = nd;
        while (lo < hi) {
            const std::size_t mid = lo + (hi - lo) / 2;
            if (less(x[dt[mid]], x[vi])) lo = mid + 1;
            else hi = mid;
        }
        return lo;
    };

    for (std::size_t i = 0; i < m; ++i) {
        if (i) {
            if (less(x[i-1], x[i])) useDesc = false;
            else if (less(x[i], x[i-1])) useDesc = true;
        }
        if (useDesc) {
            const std::size_t p = dp(i);
            if (p == nd) ++nd;
            dt[p] = i;
        } else {
            const std::size_t p = ap(i);
            if (p == na) ++na;
            at[p] = i;
        }
    }
    return (na + nd) <= kPatienceTailThreshold ? ChunkType::Patience
                                                : ChunkType::Direct;
}

template<class T, class Less>
std::size_t extendAscending(std::span<T> a, std::size_t i, Less less) {
    std::size_t j = i + 1;
    while (j < a.size() && !less(a[j], a[j-1])) ++j;
    return j;
}

template<class T, class Less>
std::size_t extendDescending(std::span<T> a, std::size_t i, Less less) {
    std::size_t j = i + 1;
    while (j < a.size() && !less(a[j-1], a[j])) ++j;
    return j;
}

template<class T, class Less>
void directSort(std::span<T> a, Less less) {
    if (a.size() < 2) return;
    if constexpr (std::is_default_constructible_v<T>) {
        jessesort::experimental::e867_rust_diff_common::quicksort<
            jessesort::experimental::e867_rust_diff_common::Mode::RustPartitionNoInline>(
                a.data(), a.size(),
                2 * static_cast<int>(std::bit_width(a.size())),
                less, false, T{});
    } else {
        std::sort(a.begin(), a.end(), less);
    }
}

template<class T, class Less>
bool patienceWithPressure(std::span<T> a, Less less, bool enableValve=true) {
    using namespace jessesort::simulated_phase_range_engine_e691;
    if (a.size() < 2) return false;

    SimulatedInsertionResult<T> sim;
    sim.blueprint.resize(a.size());
    const std::size_t reservePiles = estimatePileReserve(a.size());
    sim.ascCounts.reserve(reservePiles); sim.descCounts.reserve(reservePiles);
    sim.ascTails.reserve(reservePiles); sim.descTails.reserve(reservePiles);

    std::size_t lastAsc=0, lastDesc=0;
    bool descMode=false;
    sim.ascTails.push_back(a[0]); sim.ascCounts.push_back(1);
    sim.blueprint[0] = makeAscTag(0);

    std::uint32_t ascBits=0, descBits=0;
    std::size_t ascSeen=0, descSeen=0;
    std::size_t prefixLen=a.size();
    bool tripped=false;

    for (std::size_t i=1;i<a.size();++i) {
        const T& prev=a[i-1]; const T& value=a[i];
        if (less(prev,value)) descMode=false;
        else if (less(value,prev)) descMode=true;
        else {
            simulateInsertAdjacentEquivalent(sim, descMode, lastAsc, lastDesc, i);
            if (descMode) { descBits <<= 1; ++descSeen; }
            else { ascBits <<= 1; ++ascSeen; }
            continue;
        }

        bool created=false;
        if (descMode) {
            const std::size_t before=sim.descCounts.size();
            simulateInsertValueDescendingPiles(sim.descTails,lastDesc,value,i,sim.blueprint,sim.descCounts,less);
            created=sim.descCounts.size()>before;
            descBits=(descBits<<1)|(created?1u:0u); ++descSeen;
            if (enableValve && sim.descCounts.size()>=32 && descSeen>=32 && std::popcount(descBits)>=9) { prefixLen=i+1; tripped=true; break; }
        } else {
            const std::size_t before=sim.ascCounts.size();
            simulateInsertValueAscendingPiles(sim.ascTails,lastAsc,value,i,sim.blueprint,sim.ascCounts,less);
            created=sim.ascCounts.size()>before;
            ascBits=(ascBits<<1)|(created?1u:0u); ++ascSeen;
            if (enableValve && sim.ascCounts.size()>=32 && ascSeen>=32 && std::popcount(ascBits)>=9) { prefixLen=i+1; tripped=true; break; }
        }
    }

    sim.blueprint.resize(prefixLen);
    std::vector<T> prefixTmp;
    auto runStart = reconstructTaggedBlueprintNormalizedForSimulated(
        std::span<const T>(a.data(), prefixLen), std::move(sim.blueprint),
        std::move(sim.ascCounts), std::move(sim.descCounts), prefixTmp,
        false,true,true,true);

    std::vector<T> tmp;
    if constexpr (std::is_default_constructible_v<T>) tmp.resize(a.size());
    else tmp.assign(a.begin(),a.end());
    std::move(prefixTmp.begin(),prefixTmp.end(),tmp.begin());

    std::vector<std::size_t> ends(runStart.begin()+1,runStart.end());
    if (tripped && prefixLen < a.size()) {
        auto suffix=a.subspan(prefixLen);
        directSort(suffix,less);
        std::move(suffix.begin(),suffix.end(),tmp.begin()+static_cast<std::ptrdiff_t>(prefixLen));
        ends.push_back(a.size());
    }
    mergeRunsAdjacentPairsEndsToSpan(tmp,a,ends,less,false,true);
    return tripped;
}

template<class T, class Less>
void patienceOnly(std::span<T> a, Less less) {
    (void)patienceWithPressure(a,less,g_enable_t9_valve);
}

// E723: local outer-merge gallop admission. The E722 blanket transplant was
// strongly bimodal, so only tier 0 may use galloping, and only when two cheap
// local probes indicate a blocky merge: one side wins the first 1024 positions
// against the other head, and a 32+32 evenly-spaced quantile sample changes
// winning side at most twice. Later tiers retain std::merge.
template<class T, class Less>
inline bool outerTier0Prefix1024(const std::vector<T>& x,std::size_t b,std::size_t m,std::size_t e,Less less){
    const std::size_t nl=m-b,nr=e-m;
    if(nl>=1024 && !less(x[m],x[b+1023])) return true;
    if(nr>=1024 && less(x[m+1023],x[b])) return true;
    return false;
}

template<class T, class Less>
inline unsigned outerSampledSwitches32(const std::vector<T>& x,std::size_t b,std::size_t m,std::size_t e,Less less){
    const std::size_t nl=m-b,nr=e-m;
    if(!nl||!nr) return 99;
    std::size_t li[32],ri[32];
    for(unsigned q=0;q<32;++q){
        li[q]=b+((2*q+1)*nl)/64; if(li[q]>=m) li[q]=m-1;
        ri[q]=m+((2*q+1)*nr)/64; if(ri[q]>=e) ri[q]=e-1;
    }
    unsigned i=0,j=0,last=0,switches=0;
    while(i<32&&j<32){
        unsigned winner;
        if(less(x[ri[j]],x[li[i]])){++j;winner=2;}else{++i;winner=1;}
        if(last&&winner!=last) ++switches;
        last=winner;
        if(switches>2) break;
    }
    return switches;
}

template<class T, class Less>
inline bool outerTier0UseGallop(const std::vector<T>& x,std::size_t b,std::size_t m,std::size_t e,Less less){
    return outerTier0Prefix1024(x,b,m,e,less) && outerSampledSwitches32(x,b,m,e,less)<=2;
}

template<class T, class Less>
inline void outerGallopMergeToBack(std::vector<T>& a,std::vector<T>& out,std::size_t b,std::size_t m,std::size_t e,Less less){
    std::size_t i=b,j=m; unsigned lw=0,rw=0; constexpr unsigned GT=7;
    while(i<m && j<e){
        if(less(a[j],a[i])){
            out.push_back(std::move(a[j++])); ++rw; lw=0;
            if(rw>=GT && i<m && j<e){
                std::size_t step=1;
                while(j+step<e && less(a[j+step],a[i])) step<<=1;
                std::size_t lo=j,hi=std::min(e,j+step+1);
                while(lo<hi){auto q=lo+(hi-lo)/2;if(less(a[q],a[i]))lo=q+1;else hi=q;}
                out.insert(out.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(j)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(lo)));
                j=lo;rw=0;
            }
        }else{
            out.push_back(std::move(a[i++])); ++lw; rw=0;
            if(lw>=GT && i<m && j<e){
                std::size_t step=1;
                while(i+step<m && !less(a[j],a[i+step])) step<<=1;
                std::size_t lo=i,hi=std::min(m,i+step+1);
                while(lo<hi){auto q=lo+(hi-lo)/2;if(!less(a[j],a[q]))lo=q+1;else hi=q;}
                out.insert(out.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(i)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(lo)));
                i=lo;lw=0;
            }
        }
    }
    if(i<m) out.insert(out.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(i)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(m)));
    else if(j<e) out.insert(out.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(j)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)));
}

template<class T, class Less>
void mergeOuterRunsDirectRecursiveE817(std::vector<T>& a, const std::vector<std::size_t>& bounds,
                                       std::size_t loRun, std::size_t hiRun, Less less) {
    if (hiRun - loRun <= 1) return;
    const std::size_t midRun = loRun + (hiRun - loRun) / 2;
    mergeOuterRunsDirectRecursiveE817(a, bounds, loRun, midRun, less);
    mergeOuterRunsDirectRecursiveE817(a, bounds, midRun, hiRun, less);
    const std::size_t b = bounds[loRun];
    const std::size_t m = bounds[midRun];
    const std::size_t e = bounds[hiRun];
    if (m == b || m == e || !less(a[m], a[m-1])) return;
    std::inplace_merge(a.begin()+static_cast<std::ptrdiff_t>(b),
                       a.begin()+static_cast<std::ptrdiff_t>(m),
                       a.begin()+static_cast<std::ptrdiff_t>(e), less);
}

template<class T, class Less>
void mergeOuterRunsEndpointAware(std::vector<T>& a,const std::vector<std::size_t>& initial,Less less){
    if(initial.size()<=2)return;
    std::vector<std::size_t> starts=initial;
    std::vector<T> tmp;
    tmp.reserve(a.size());
    {
        const std::size_t runs=starts.size()-1;
        std::vector<std::size_t> next; next.reserve((starts.size()+1)/2); next.push_back(0);
        for(std::size_t r=0;r<runs;r+=2){
            const std::size_t b=starts[r],mid=starts[r+1];
            if(r+1<runs){
                const std::size_t e=starts[r+2];
                if(!less(a[mid],a[mid-1])){
                    tmp.insert(tmp.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)));
                }else if(!less(a[b],a[e-1])){
                    tmp.insert(tmp.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)));
                    tmp.insert(tmp.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)));
                }else{
                    if(outerTier0UseGallop(a,b,mid,e,less))
                        outerGallopMergeToBack(a,tmp,b,mid,e,less);
                    else
                        std::merge(std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)),std::back_inserter(tmp),less);
                }
                next.push_back(e);
            }else{
                tmp.insert(tmp.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)));
                next.push_back(mid);
            }
        }
        starts.swap(next);
    }
    bool srcTmp=true;
    while(starts.size()>2){
        auto& src=srcTmp?tmp:a; auto& dst=srcTmp?a:tmp;
        std::vector<std::size_t> next;next.reserve((starts.size()+1)/2);next.push_back(0);
        const std::size_t runs=starts.size()-1;
        for(std::size_t r=0;r<runs;r+=2){
            const std::size_t b=starts[r],mid=starts[r+1];
            if(r+1<runs){
                const std::size_t e=starts[r+2];
                if(!less(src[mid],src[mid-1])){
                    std::move(src.begin()+static_cast<std::ptrdiff_t>(b),src.begin()+static_cast<std::ptrdiff_t>(e),dst.begin()+static_cast<std::ptrdiff_t>(b));
                }else if(!less(src[b],src[e-1])){
                    const std::size_t rl=e-mid;
                    std::move(src.begin()+static_cast<std::ptrdiff_t>(mid),src.begin()+static_cast<std::ptrdiff_t>(e),dst.begin()+static_cast<std::ptrdiff_t>(b));
                    std::move(src.begin()+static_cast<std::ptrdiff_t>(b),src.begin()+static_cast<std::ptrdiff_t>(mid),dst.begin()+static_cast<std::ptrdiff_t>(b+rl));
                }else{
                    std::merge(std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(b)),std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(mid)),std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(mid)),std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(e)),dst.begin()+static_cast<std::ptrdiff_t>(b),less);
                }
                next.push_back(e);
            }else{
                std::move(src.begin()+static_cast<std::ptrdiff_t>(b),src.begin()+static_cast<std::ptrdiff_t>(mid),dst.begin()+static_cast<std::ptrdiff_t>(b));
                next.push_back(mid);
            }
        }
        starts.swap(next);srcTmp=!srcTmp;
    }
    if(srcTmp)std::move(tmp.begin(),tmp.end(),a.begin());
}


template<class T, class Less>
void premergeAdjacentPairE750(std::vector<T>& a, std::size_t b, std::size_t mid,
                              std::size_t e, Less less, std::vector<T>& scratch) {
    if (!less(a[mid], a[mid-1])) return;
    scratch.clear();
    scratch.reserve(std::max(scratch.capacity(), e-b));
    if (!less(a[b], a[e-1])) {
        scratch.insert(scratch.end(),
                       std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)),
                       std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)));
        scratch.insert(scratch.end(),
                       std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),
                       std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)));
    } else {
        std::merge(std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),
                   std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)),
                   std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(mid)),
                   std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)),
                   std::back_inserter(scratch), less);
    }
    std::move(scratch.begin(), scratch.end(),
              a.begin()+static_cast<std::ptrdiff_t>(b));
}

template<class T>
inline T& e879LogicalAt(std::vector<T>& a, std::size_t b, std::size_t e, bool desc, std::size_t k) {
    return desc ? a[e - 1 - k] : a[b + k];
}

template<class T, class Less>
inline bool outerTier0Prefix1024LogicalE879(const std::vector<T>& x,
                                            std::size_t b, std::size_t m, std::size_t e,
                                            bool ld, bool rd, Less less) {
    const std::size_t nl = m-b, nr = e-m;
    auto L = [&](std::size_t k) -> const T& { return ld ? x[m-1-k] : x[b+k]; };
    auto R = [&](std::size_t k) -> const T& { return rd ? x[e-1-k] : x[m+k]; };
    if (nl >= 1024 && !less(R(0), L(1023))) return true;
    if (nr >= 1024 && less(R(1023), L(0))) return true;
    return false;
}

template<class T, class Less>
inline unsigned outerSampledSwitches32LogicalE879(const std::vector<T>& x,
                                                   std::size_t b, std::size_t m, std::size_t e,
                                                   bool ld, bool rd, Less less) {
    const std::size_t nl=m-b,nr=e-m;
    if(!nl||!nr) return 99;
    auto L = [&](std::size_t k) -> const T& { return ld ? x[m-1-k] : x[b+k]; };
    auto R = [&](std::size_t k) -> const T& { return rd ? x[e-1-k] : x[m+k]; };
    std::size_t li[32],ri[32];
    for(unsigned q=0;q<32;++q){
        li[q]=((2*q+1)*nl)/64; if(li[q]>=nl) li[q]=nl-1;
        ri[q]=((2*q+1)*nr)/64; if(ri[q]>=nr) ri[q]=nr-1;
    }
    unsigned i=0,j=0,last=0,switches=0;
    while(i<32&&j<32){
        unsigned winner;
        if(less(R(ri[j]),L(li[i]))){++j;winner=2;}else{++i;winner=1;}
        if(last&&winner!=last) ++switches;
        last=winner;
        if(switches>2) break;
    }
    return switches;
}

template<class T, class Less>
inline bool outerTier0UseGallopLogicalE879(const std::vector<T>& x,
                                            std::size_t b, std::size_t m, std::size_t e,
                                            bool ld, bool rd, Less less) {
    return outerTier0Prefix1024LogicalE879(x,b,m,e,ld,rd,less) &&
           outerSampledSwitches32LogicalE879(x,b,m,e,ld,rd,less)<=2;
}

template<class T, class Less>
inline void outerGallopMergeLogicalToBackE879(std::vector<T>& a, std::vector<T>& out,
                                               std::size_t b, std::size_t m, std::size_t e,
                                               bool ld, bool rd, Less less) {
    const std::size_t nl=m-b,nr=e-m;
    std::size_t i=0,j=0; unsigned lw=0,rw=0; constexpr unsigned GT=7;
    auto L = [&](std::size_t k) -> T& { return e879LogicalAt(a,b,m,ld,k); };
    auto R = [&](std::size_t k) -> T& { return e879LogicalAt(a,m,e,rd,k); };
    while(i<nl && j<nr){
        if(less(R(j),L(i))){
            out.push_back(std::move(R(j++))); ++rw; lw=0;
            if(rw>=GT && i<nl && j<nr){
                std::size_t step=1;
                while(j+step<nr && less(R(j+step),L(i))) step<<=1;
                std::size_t lo=j,hi=std::min(nr,j+step+1);
                while(lo<hi){auto q=lo+(hi-lo)/2;if(less(R(q),L(i)))lo=q+1;else hi=q;}
                for(;j<lo;++j) out.push_back(std::move(R(j)));
                rw=0;
            }
        }else{
            out.push_back(std::move(L(i++))); ++lw; rw=0;
            if(lw>=GT && i<nl && j<nr){
                std::size_t step=1;
                while(i+step<nl && !less(R(j),L(i+step))) step<<=1;
                std::size_t lo=i,hi=std::min(nl,i+step+1);
                while(lo<hi){auto q=lo+(hi-lo)/2;if(!less(R(j),L(q)))lo=q+1;else hi=q;}
                for(;i<lo;++i) out.push_back(std::move(L(i)));
                lw=0;
            }
        }
    }
    while(i<nl) out.push_back(std::move(L(i++)));
    while(j<nr) out.push_back(std::move(R(j++)));
}

template<class T, class Less>
void mergeOuterRunsEndpointAwareVirtualE879(std::vector<T>& a,const std::vector<std::size_t>& initial,
                                 const std::vector<unsigned char>& initialDesc,Less less){
    if(initial.size()<=2)return;
    std::vector<std::size_t> starts=initial;
    std::vector<T> tmp;
    tmp.reserve(a.size());
    auto appendLogical=[&](std::size_t b,std::size_t e,bool desc){
        if(!desc) tmp.insert(tmp.end(),std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),
                                      std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)));
        else tmp.insert(tmp.end(),std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(e))),
                                 std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(b))));
    };
    auto mergeLogical=[&](std::size_t b,std::size_t m,std::size_t e,bool ld,bool rd){
        // E879D: ordinary asc/asc pairs must remain on the exact production
        // tier-0 implementation even when another run in this merge tier is virtual.
        if(!ld && !rd) {
            if(outerTier0UseGallop(a,b,m,e,less))
                outerGallopMergeToBack(a,tmp,b,m,e,less);
            else
                std::merge(std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),
                           std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(m)),
                           std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(m)),
                           std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)),
                           std::back_inserter(tmp),less);
        } else if(outerTier0UseGallopLogicalE879(a,b,m,e,ld,rd,less)) {
            outerGallopMergeLogicalToBackE879(a,tmp,b,m,e,ld,rd,less);
        } else if(ld && !rd) {
            std::merge(std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(m))),
                       std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(b))),
                       std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(m)),
                       std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(e)),
                       std::back_inserter(tmp),less);
        } else if(!ld && rd) {
            std::merge(std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(b)),
                       std::make_move_iterator(a.begin()+static_cast<std::ptrdiff_t>(m)),
                       std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(e))),
                       std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(m))),
                       std::back_inserter(tmp),less);
        } else {
            if (g_e879_merge_mode == 2) {
                std::size_t i=m, j=e;
                while(i>b && j>m) {
                    if (less(a[j-1], a[i-1])) tmp.push_back(std::move(a[--j]));
                    else tmp.push_back(std::move(a[--i]));
                }
                while(i>b) tmp.push_back(std::move(a[--i]));
                while(j>m) tmp.push_back(std::move(a[--j]));
            } else {
                std::merge(std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(m))),
                           std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(b))),
                           std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(e))),
                           std::make_move_iterator(std::make_reverse_iterator(a.begin()+static_cast<std::ptrdiff_t>(m))),
                           std::back_inserter(tmp),less);
            }
        }
    };
    {
        const std::size_t runs=starts.size()-1;
        std::vector<std::size_t> next; next.reserve((starts.size()+1)/2); next.push_back(0);
        for(std::size_t r=0;r<runs;r+=2){
            const std::size_t b=starts[r],mid=starts[r+1];
            const bool ld = r < initialDesc.size() && initialDesc[r];
            if(r+1<runs){
                const std::size_t e=starts[r+2];
                const bool rd = (r+1) < initialDesc.size() && initialDesc[r+1];
                const T& lf = ld ? a[mid-1] : a[b];
                const T& ll = ld ? a[b] : a[mid-1];
                const T& rf = rd ? a[e-1] : a[mid];
                const T& rl = rd ? a[mid] : a[e-1];
                if(!less(rf,ll)){
                    appendLogical(b,mid,ld); appendLogical(mid,e,rd);
                }else if(!less(lf,rl)){
                    appendLogical(mid,e,rd); appendLogical(b,mid,ld);
                }else mergeLogical(b,mid,e,ld,rd);
                next.push_back(e);
            }else{
                appendLogical(b,mid,ld);
                next.push_back(mid);
            }
        }
        starts.swap(next);
    }
    bool srcTmp=true;
    while(starts.size()>2){
        auto& src=srcTmp?tmp:a; auto& dst=srcTmp?a:tmp;
        std::vector<std::size_t> next;next.reserve((starts.size()+1)/2);next.push_back(0);
        const std::size_t runs=starts.size()-1;
        for(std::size_t r=0;r<runs;r+=2){
            const std::size_t b=starts[r],mid=starts[r+1];
            if(r+1<runs){
                const std::size_t e=starts[r+2];
                if(!less(src[mid],src[mid-1])){
                    std::move(src.begin()+static_cast<std::ptrdiff_t>(b),src.begin()+static_cast<std::ptrdiff_t>(e),dst.begin()+static_cast<std::ptrdiff_t>(b));
                }else if(!less(src[b],src[e-1])){
                    const std::size_t rl=e-mid;
                    std::move(src.begin()+static_cast<std::ptrdiff_t>(mid),src.begin()+static_cast<std::ptrdiff_t>(e),dst.begin()+static_cast<std::ptrdiff_t>(b));
                    std::move(src.begin()+static_cast<std::ptrdiff_t>(b),src.begin()+static_cast<std::ptrdiff_t>(mid),dst.begin()+static_cast<std::ptrdiff_t>(b+rl));
                }else{
                    std::merge(std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(b)),std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(mid)),std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(mid)),std::make_move_iterator(src.begin()+static_cast<std::ptrdiff_t>(e)),dst.begin()+static_cast<std::ptrdiff_t>(b),less);
                }
                next.push_back(e);
            }else{
                std::move(src.begin()+static_cast<std::ptrdiff_t>(b),src.begin()+static_cast<std::ptrdiff_t>(mid),dst.begin()+static_cast<std::ptrdiff_t>(b));
                next.push_back(mid);
            }
        }
        starts.swap(next);srcTmp=!srcTmp;
    }
    if(srcTmp)std::move(tmp.begin(),tmp.end(),a.begin());
}

template<class T, class Less>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void mergeOuterRunsBoundaryE750(std::vector<T>& a,
                                const std::vector<std::size_t>& initial,
                                Less less) {
    std::vector<std::size_t> starts = initial;
    std::size_t runs = starts.size()-1;
    const std::size_t target = std::bit_floor(runs);
    std::size_t need = runs-target;
    std::vector<T> scratch;
    std::vector<std::size_t> next;
    next.reserve(starts.size());
    while (need) {
        runs = starts.size()-1;
        next.clear();
        next.push_back(starts[0]);
        std::size_t r=0;
        while (r<runs) {
            if (need && r+2<runs) {
                const std::size_t len0=starts[r+1]-starts[r];
                const std::size_t len2=starts[r+3]-starts[r+2];
                if (len0<=len2) {
                    premergeAdjacentPairE750(a,starts[r],starts[r+1],starts[r+2],less,scratch);
                    next.push_back(starts[r+2]);
                    next.push_back(starts[r+3]);
                } else {
                    next.push_back(starts[r+1]);
                    premergeAdjacentPairE750(a,starts[r+1],starts[r+2],starts[r+3],less,scratch);
                    next.push_back(starts[r+3]);
                }
                --need;
                r+=3;
            } else {
                next.push_back(starts[r+1]);
                ++r;
            }
        }
        starts.swap(next);
    }
    mergeOuterRunsEndpointAware(a, starts, less);
}

// E726: generic middle-density sparse-disorder bypass.
// E725 showed the E661 sparse-disorder route explains most of the Noise5/10
// gap, but E726A also showed that unconditional fixed-128 repair is unsafe on
// very sparse (e.g. BlockShuffle32/64) and too-dense (e.g. SortedNoise10)
// disorder. Admit only a distributed middle-density band, then reuse the
// proven 128-element insertion-block realization followed by mature merging.
template<class T, class Less>
bool trySparseMiddleDensity128(std::vector<T>& values, Less less) {
    constexpr std::size_t kBlock = 128;
    const std::size_t n = values.size();
    const auto sparseDirection = jessesort::detail::sparseMiddleDensityDirection<T, Less>(
        std::span<const T>(values.data(), values.size()), less);
    if (sparseDirection == jessesort::detail::SparseMiddleDensityDirection::None)
        return false;
    // E764: the fixed-128 realization is ascending-oriented. Normalize a
    // descending sparse candidate once so block insertion sees the same cheap
    // near-sorted geometry as its ascending analogue.
    if (sparseDirection == jessesort::detail::SparseMiddleDensityDirection::Descending)
        std::reverse(values.begin(), values.end());

    std::span<T> a(values.data(), values.size());
    std::vector<std::size_t> ends;
    ends.reserve((n + kBlock - 1) / kBlock);
    for (std::size_t b = 0; b < n; b += kBlock) {
        const std::size_t e = std::min(n, b + kBlock);
        for (std::size_t i = b + 1; i < e; ++i) {
            T value = std::move(a[i]);
            std::size_t j = i;
            while (j > b && less(value, a[j-1])) {
                a[j] = std::move(a[j-1]);
                --j;
            }
            a[j] = std::move(value);
        }
        ends.push_back(e);
    }
    jessesort::simulated_phase_range_engine_e691::mergePreparedRunsFromSpanE283(a, ends, less);
    return true;
}



template<class T, class Less>
void repairSparseSpan128E792(std::span<T> a, Less less) {
    constexpr std::size_t kBlock = 128;
    const std::size_t n = a.size();
    if (n < 2) return;
    std::vector<std::size_t> ends;
    ends.reserve((n + kBlock - 1) / kBlock);
    for (std::size_t b = 0; b < n; b += kBlock) {
        const std::size_t e = std::min(n, b + kBlock);
        for (std::size_t i = b + 1; i < e; ++i) {
            T value = std::move(a[i]);
            std::size_t j = i;
            while (j > b && less(value, a[j-1])) {
                a[j] = std::move(a[j-1]);
                --j;
            }
            a[j] = std::move(value);
        }
        ends.push_back(e);
    }
    jessesort::simulated_phase_range_engine_e691::mergePreparedRunsFromSpanE283(a, ends, less);
}

// E732: size-gated whole-input natural-run prepass retained for the allocating
// live-phase production candidate. This is intentionally conservative: it
// admits at most 64 natural runs, rejects repeated short-overlap geometry
// early, and preserves E706 ordered/reverse-disjoint endpoint shortcuts before
// handing remaining runs to the allocating mature merger.
struct GlobalRunDescE732 { std::size_t begin{}, end{}; bool descending{}; };
constexpr std::size_t kGlobalMaxRunsE732 = 64;

template<class T, class Less>
bool globalRunsOverlapE732(const std::vector<T>& a,
                           const GlobalRunDescE732& L,
                           const GlobalRunDescE732& R,
                           Less less) {
    const T& l0=a[L.begin], &l1=a[L.end-1], &r0=a[R.begin], &r1=a[R.end-1];
    const T& lmin=less(l1,l0)?l1:l0; const T& lmax=less(l1,l0)?l0:l1;
    const T& rmin=less(r1,r0)?r1:r0; const T& rmax=less(r1,r0)?r0:r1;
    return less(rmin,lmax) && less(lmin,rmax);
}

template<class T, class Less>
bool repeatedGlobalOverlapGeometryE732(
        const std::vector<T>& a,
        const std::array<GlobalRunDescE732,kGlobalMaxRunsE732>& runs,
        std::size_t rc, Less less) {
    // E779: E778 exposed a blind spot in the original repeated-overlap guard:
    // fully overlapping 3-7-run inputs were admitted because overlap analysis
    // started only at eight runs.  Reject any >=3-run set when every adjacent
    // range overlaps; retain the older >=8-run 90%-overlap density rule below.
    if(rc<3) return false;
    std::size_t oc=0;
    for(std::size_t r=0;r+1<rc;++r)
        if(globalRunsOverlapE732(a,runs[r],runs[r+1],less)) ++oc;
    const std::size_t boundaries=rc-1;
    if(oc==boundaries) return true;
    if(rc<8) return false;
    constexpr std::size_t kMinAverageRunForNearOverlapMerge=512;
    if(a.size() >= rc*kMinAverageRunForNearOverlapMerge) return false;
    return oc*10 >= boundaries*9;
}

template<class T, class Less>
void mergePreparedGlobalRunsE732(std::span<T> arr,
                                 std::vector<std::size_t>& ends,
                                 Less less) {
    if (ends.size() <= 1) return;
    const std::size_t n = arr.size();
    std::vector<T> tmp;
    if constexpr (std::is_default_constructible_v<T>) tmp.resize(n);
    else tmp.assign(arr.begin(), arr.end());

    std::vector<std::size_t> next;
    next.reserve((ends.size()+1)/2);
    std::size_t left=0;
    for(std::size_t r=0;r<ends.size();r+=2){
        const std::size_t mid=ends[r];
        if(r+1==ends.size()){
            std::move(arr.begin()+static_cast<std::ptrdiff_t>(left),
                      arr.begin()+static_cast<std::ptrdiff_t>(mid),
                      tmp.begin()+static_cast<std::ptrdiff_t>(left));
            next.push_back(mid); left=mid; continue;
        }
        const std::size_t right=ends[r+1];
        if(!less(arr[mid],arr[mid-1])){
            std::move(arr.begin()+static_cast<std::ptrdiff_t>(left),
                      arr.begin()+static_cast<std::ptrdiff_t>(right),
                      tmp.begin()+static_cast<std::ptrdiff_t>(left));
        } else if(!less(arr[left],arr[right-1])){
            const std::size_t rightLen=right-mid;
            std::move(arr.begin()+static_cast<std::ptrdiff_t>(mid),
                      arr.begin()+static_cast<std::ptrdiff_t>(right),
                      tmp.begin()+static_cast<std::ptrdiff_t>(left));
            std::move(arr.begin()+static_cast<std::ptrdiff_t>(left),
                      arr.begin()+static_cast<std::ptrdiff_t>(mid),
                      tmp.begin()+static_cast<std::ptrdiff_t>(left+rightLen));
        } else {
            std::merge(std::make_move_iterator(arr.begin()+static_cast<std::ptrdiff_t>(left)),
                       std::make_move_iterator(arr.begin()+static_cast<std::ptrdiff_t>(mid)),
                       std::make_move_iterator(arr.begin()+static_cast<std::ptrdiff_t>(mid)),
                       std::make_move_iterator(arr.begin()+static_cast<std::ptrdiff_t>(right)),
                       tmp.begin()+static_cast<std::ptrdiff_t>(left), less);
        }
        next.push_back(right); left=right;
    }
    ends.swap(next);
    if(ends.size()<=1){ std::move(tmp.begin(),tmp.end(),arr.begin()); return; }
    jessesort::simulated_phase_range_engine_e691::mergeRunsAdjacentPairsEndsToSpan(
        tmp,arr,ends,less,false,true);
}

template<class T, class Less>
bool tryGlobalNaturalRunPrepassE732(std::vector<T>& a, Less less) {
    constexpr std::size_t kPrefix=64;
    const std::size_t n=a.size();
    if(n<50000) return false;
    // E766: retain E761's ascending gate as the first, structurally simple path.
    bool prefixDescending=false;
    bool prefixAscending=true;
    for(std::size_t i=1;i<kPrefix;++i){
        if(less(a[i],a[i-1])){prefixAscending=false;break;}
    }
    if(!prefixAscending){
        bool prefixDesc=true;
        for(std::size_t i=1;i<kPrefix;++i){
            if(less(a[i-1],a[i])){prefixDesc=false;break;}
        }
        if(!prefixDesc) return false;
        prefixDescending=true;
        if(jessesort::detail::sparseMiddleDensityDirection<T, Less>(
                std::span<const T>(a.data(), a.size()), less) ==
                jessesort::detail::SparseMiddleDensityDirection::Descending)
            return false;
    }
    bool coarseBreak=false; std::size_t previous=0;
    if(!prefixDescending){
        for(std::size_t sample=1;sample<9;++sample){
            const std::size_t index=((n-1)*sample)/8;
            if(less(a[index],a[previous])){coarseBreak=true;break;}
            previous=index;
        }
    }else{
        for(std::size_t sample=1;sample<9;++sample){
            const std::size_t index=((n-1)*sample)/8;
            if(less(a[previous],a[index])){coarseBreak=true;break;}
            previous=index;
        }
    }
    if(!coarseBreak) return false;

    std::array<GlobalRunDescE732,kGlobalMaxRunsE732> runs{};
    std::size_t rc=0,i=0; bool firstTwoOverlap=true;
    while(i<n){
        if(rc==runs.size()) return false;
        const std::size_t begin=i;
        if(i+1==n){runs[rc++]={begin,n,false};break;}
        const bool d=less(a[i+1],a[i]); i+=2;
        if(d) while(i<n&&less(a[i],a[i-1])) ++i;
        else while(i<n&&!less(a[i],a[i-1])) ++i;
        runs[rc++]={begin,i,d};
        if(rc>=2 && rc<=3){
            firstTwoOverlap &= globalRunsOverlapE732(a,runs[rc-2],runs[rc-1],less);
            if(rc==3 && firstTwoOverlap && i<=8192) return false;
        }
    }
    if(rc<=1) return false;
    if(repeatedGlobalOverlapGeometryE732(a,runs,rc,less)) return false;

    std::vector<std::size_t> ends; ends.reserve(rc);
    for(std::size_t r=0;r<rc;++r){
        if(runs[r].descending)
            std::reverse(a.begin()+static_cast<std::ptrdiff_t>(runs[r].begin),
                         a.begin()+static_cast<std::ptrdiff_t>(runs[r].end));
        ends.push_back(runs[r].end);
    }
    if(rc==2){
        const std::size_t mid=runs[0].end;
        if(!less(a[mid],a[mid-1])) return true;
        if(!less(a.front(),a.back())){
            std::rotate(a.begin(),a.begin()+static_cast<std::ptrdiff_t>(mid),a.end());
            return true;
        }
    }
    std::span<T> s(a.data(),a.size());
    mergePreparedGlobalRunsE732(s,ends,less);
    return true;
}

template<class T, class Less>
bool denseLocalDirectionSwitchingE738(const std::vector<T>& values, Less less) {
    constexpr std::size_t kWindows = 8;
    constexpr std::size_t kEdges = 16;
    if (values.size() <= kEdges) return false;
    const std::size_t maxStart = values.size() - (kEdges + 1);
    for (std::size_t w = 0; w < kWindows; ++w) {
        const std::size_t begin = (w * maxStart) / (kWindows - 1);
        bool previousDesc = less(values[begin + 1], values[begin]);
        std::size_t switches = 0;
        for (std::size_t edge = 1; edge < kEdges; ++edge) {
            const bool desc = less(values[begin + edge + 1], values[begin + edge]);
            switches += desc != previousDesc;
            previousDesc = desc;
        }
        if (switches >= 8) return true;
    }
    return false;
}

template<class T, class Index>
void realizePermutationE738(std::vector<T>& values, std::vector<Index>& order) {
    for (std::size_t i = 0; i < order.size(); ++i) {
        if (static_cast<std::size_t>(order[i]) == i) continue;
        T saved = std::move(values[i]);
        std::size_t current = i;
        while (static_cast<std::size_t>(order[current]) != i) {
            const std::size_t source = static_cast<std::size_t>(order[current]);
            values[current] = std::move(values[source]);
            order[current] = static_cast<Index>(current);
            current = source;
        }
        values[current] = std::move(saved);
        order[current] = static_cast<Index>(current);
    }
}


// E796/E801 retained sorted-noise regime router. It runs only after E792's existing
// sparse detector and whole-input monotone/equality exit, and only when the
// already-computed initial natural run is shorter than 512. Route 1/3 =
// sparse128 ascending/descending; route 2 = direct Patience; 0 = continue E792.
template<class T, class Less>
__attribute__((noinline)) int e796PostMonotoneRoute(const std::vector<T>& a, Less less) {
    const std::size_t n=a.size(); if(n<10000) return 0;
    // E801: retain per-window minority counts from the existing E796 probe so
    // very-light distributed sparse disorder can be admitted without paying
    // E796's later O(n) directional-count scan. The mx>=2 condition rejects
    // the regular BlockShuffle128 lookalike that occupies the old 6-17 band.
    unsigned probeDesc=0,probeAsc=0; std::array<unsigned,8> probeDescW{}, probeAscW{};
    for(unsigned w=0;w<8;++w){std::size_t st=((n-64)*(2u*w+1u))/16u;for(std::size_t i=st+1;i<st+64;++i){const unsigned d=(unsigned)less(a[i],a[i-1]);const unsigned u=(unsigned)less(a[i-1],a[i]);probeDesc+=d;probeAsc+=u;probeDescW[w]+=d;probeAscW[w]+=u;}}
    const unsigned probeMinor=std::min(probeDesc,probeAsc); if(probeDesc+probeAsc<450) return 0; if(probeMinor>160) return 0;
    if(probeMinor>=4 && probeMinor<=17){
        const bool descendingProbe=probeAsc<probeDesc; const auto& mw=descendingProbe?probeAscW:probeDescW;
        unsigned nz=0,mx=0,mn=999; for(unsigned x:mw){nz+=x!=0;mx=std::max(mx,x);mn=std::min(mn,x);}
        if(nz>=4 && mx>=2 && mx>mn && mx<=16) return descendingProbe?3:1;
    }
    if(probeMinor>=18&&probeMinor<=68) return 0;
    // E807: probeMinor<=3 cannot satisfy either positive late-route condition: the sparse route requires n8>=4 and high-noise requires n8==8 on these same eight probe windows. Avoid the otherwise wasted O(n) directional scan.
    if(probeMinor<=3) return 0;
    std::size_t asc=0,desc=0;for(std::size_t i=1;i<n;++i){asc+=less(a[i],a[i-1]);desc+=less(a[i-1],a[i]);}
    const bool descending=desc<asc; const std::size_t minority=std::min(asc,desc); const double d=double(minority)/double(n-1); if(d<0.0025||d>0.30)return 0;
    auto viol=[&](const T&p,const T&c){return descending?less(p,c):less(c,p);};
    auto sample=[&](unsigned wn,unsigned&tot,unsigned&nz,unsigned&mn,unsigned&mx){tot=nz=mx=0;mn=999;for(unsigned w=0;w<wn;++w){std::size_t st=((n-64)*(2u*w+1u))/(2u*wn);unsigned x=0;for(std::size_t i=st+1;i<st+64;++i)x+=(unsigned)viol(a[i-1],a[i]);tot+=x;nz+=x!=0;mn=std::min(mn,x);mx=std::max(mx,x);}};
    unsigned t8,n8,mn8,mx8,t32,n32,mn32,mx32,t64,n64,mn64,mx64;sample(8,t8,n8,mn8,mx8);sample(32,t32,n32,mn32,mx32);sample(64,t64,n64,mn64,mx64);
    if(d<=0.04){if(n8>=4&&t32>=15&&mx32>=2&&mx8<=5&&mx64>=3)return descending?3:1;return 0;}
    if(d<0.13)return 0; const unsigned spread=mx8-mn8; if(n8==8&&spread<=1)return 0; if(n8==8&&mx8<=24&&spread<=16)return 2; return 0;
}

template<class T, class Less=std::less<T>>
void sort_impl(std::vector<T>& values, Less less=Less{}) {
    const std::size_t n = values.size();
    if (n < 2) return;
    if constexpr (sizeof(T) >= 64) {
        if (n <= static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) &&
            denseLocalDirectionSwitchingE738(values, less)) {
            std::vector<std::uint32_t> order(n);
            for (std::size_t i = 0; i < n; ++i) order[i] = static_cast<std::uint32_t>(i);
            const auto indirectLess = [&](std::uint32_t lhs, std::uint32_t rhs) {
                return less(values[lhs], values[rhs]);
            };
            // Recursive instantiation is on 4-byte indices, so the E738 gate is
            // compile-time disabled and recursion terminates in the normal path.
            sort_impl(order, indirectLess);
            realizePermutationE738(values, order);
            return;
        }
    }
    if (tryGlobalNaturalRunPrepassE732(values, less)) return;
    // E792: E726's fixed-128 whole-array repair remains the default for
    // irregular distributed sparse disorder.  When all eight detector windows
    // have the same nonzero inversion count, the disorder is periodic rather
    // than irregular; preserve the live-phase decomposition and apply the same
    // fixed-128 repair only inside Patience-owned regions.  This avoids turning
    // regular sparse block boundaries into a whole-array repair commitment.
    bool e792PhaseLocalSparse = false;
    if (n >= 10000) {
        bool uniformSparseWindows = false;
        const auto sparseDirection = jessesort::detail::sparseMiddleDensityDirection<T, Less>(
            std::span<const T>(values.data(), values.size()), less, &uniformSparseWindows);
        if (sparseDirection != jessesort::detail::SparseMiddleDensityDirection::None) {
            if (sparseDirection == jessesort::detail::SparseMiddleDensityDirection::Descending)
                std::reverse(values.begin(), values.end());
            if (uniformSparseWindows) {
                e792PhaseLocalSparse = true;
            } else {
                repairSparseSpan128E792(std::span<T>(values.data(), values.size()), less);
                return;
            }
        }
    }
    std::span<T> a(values.data(), values.size());
    constexpr std::size_t kMinGhost = 32;
    constexpr std::size_t kInitialStep = 1024;
    constexpr std::size_t kMaxStep = 8192;

    std::vector<std::size_t> bounds;
    std::vector<unsigned char> e879RunDesc;
    bounds.reserve(n / kInitialStep + 8);
    bounds.push_back(0);
    auto e879RecordDir = [&](bool desc) {
        if (desc) {
            if (e879RunDesc.empty()) e879RunDesc.resize(bounds.size() >= 2 ? bounds.size() - 2 : 0, 0);
            e879RunDesc.push_back(1);
        } else if (!e879RunDesc.empty()) {
            e879RunDesc.push_back(0);
        }
    };

    std::size_t i = 0;
    // Initial whole-input natural-run precheck. Determine direction from the
    // first unequal edge, then extend only that direction.
    std::size_t q = 1;
    while (q < n && !less(a[q-1],a[q]) && !less(a[q],a[q-1])) ++q;
    if (q == n) return;
    const bool initialDesc = less(a[q], a[q-1]);
    const std::size_t initialEnd = initialDesc ? extendDescending(a,0,less)
                                                : extendAscending(a,0,less);
    if (initialEnd == n) {
        if (initialDesc) std::reverse(a.begin(), a.end());
        return;
    }
    // E796: only after E792's sparse route and the whole-input natural-run exit.
    if (initialEnd < 512) {
        const int e796Route=e796PostMonotoneRoute(values,less);
        if(e796Route==1||e796Route==3){if(e796Route==3)std::reverse(values.begin(),values.end());repairSparseSpan128E792(std::span<T>(values.data(),values.size()),less);return;}
        if(e796Route==2){patienceOnly(std::span<T>(values.data(),values.size()),less);return;}
    }
    if (initialEnd >= kMinGhost) {
        if (initialDesc && !g_e879_virtual_desc)
            std::reverse(a.begin(), a.begin()+static_cast<std::ptrdiff_t>(initialEnd));
        i = initialEnd;
        bounds.push_back(i);
        if (g_e879_virtual_desc) e879RecordDir(initialDesc);
        if (g_route_stats) {
            if (initialDesc) ++g_route_stats->monotoneDescRegions;
            else ++g_route_stats->monotoneAscRegions;
        }
    }

    while (i < n) {
        const std::size_t firstEnd = std::min(n, i + kInitialStep);
        ChunkType type = classifyChunk<T,Less>(
            std::span<const T>(a.data()+static_cast<std::ptrdiff_t>(i), firstEnd-i), less);
        std::size_t actualEnd = firstEnd;

        if (type == ChunkType::MonotoneAsc) {
            const std::size_t runEnd = extendAscending(a, i, less);
            if (runEnd - i >= kMinGhost) {
                actualEnd = runEnd;
                if (g_route_stats) ++g_route_stats->monotoneAscRegions;
            } else {
                // A tiny monotone prefix is weak evidence. Treat it as part of a
                // normal Patience region instead of manufacturing a run boundary.
                type = ChunkType::Patience;
            }
        } else if (type == ChunkType::MonotoneDesc) {
            const std::size_t runEnd = extendDescending(a, i, less);
            if (runEnd - i >= kMinGhost) {
                if (!g_e879_virtual_desc)
                    std::reverse(a.begin()+static_cast<std::ptrdiff_t>(i),
                                 a.begin()+static_cast<std::ptrdiff_t>(runEnd));
                actualEnd = runEnd;
                if (g_route_stats) ++g_route_stats->monotoneDescRegions;
            } else {
                type = ChunkType::Patience;
            }
        }

        if (type == ChunkType::Direct || type == ChunkType::Patience) {
            // Discover the whole coherent region first. Do not sort each probe
            // chunk independently; that would turn phase discovery into a merge
            // tax on homogeneous Random/Alternating inputs.
            std::size_t regionEnd = firstEnd;
            std::size_t probeStep = kInitialStep;
            while (regionEnd < n) {
                probeStep = std::min(kMaxStep, probeStep * 2);
                const std::size_t probeEnd = std::min(n, regionEnd + probeStep);
                const ChunkType nextType = classifyChunk<T,Less>(
                    std::span<const T>(a.data()+static_cast<std::ptrdiff_t>(regionEnd), probeEnd-regionEnd), less);
                if (nextType != type) {
                    // Do not let one anomalous tiny probe fracture an otherwise
                    // coherent region. A route transition must persist at two
                    // additional forward probes before it becomes a boundary.
                    bool persistent = true;
                    constexpr std::size_t kConfirmStride = 256;
                    for (std::size_t c = 1; c <= 2; ++c) {
                        const std::size_t cs = regionEnd + c * kConfirmStride;
                        if (cs >= n) { persistent = false; break; }
                        const std::size_t ce = std::min(n, cs + kInitialStep);
                        const ChunkType ct = classifyChunk<T,Less>(
                            std::span<const T>(a.data()+static_cast<std::ptrdiff_t>(cs), ce-cs), less);
                        if (ct != nextType) { persistent = false; break; }
                    }
                    if (persistent) break;
                }
                regionEnd = probeEnd;
                if (g_route_stats) ++g_route_stats->gallopDoublings;
            }
            actualEnd = regionEnd;
            auto region = std::span<T>(a.data()+static_cast<std::ptrdiff_t>(i), actualEnd-i);
            if (type == ChunkType::Direct) {
                directSort(region, less);
                if (g_route_stats) ++g_route_stats->directRegions;
            } else {
                if (e792PhaseLocalSparse) repairSparseSpan128E792(region, less);
                else patienceOnly(region, less);
                if (g_route_stats) ++g_route_stats->patienceRegions;
            }
        }

        i = actualEnd;
        if (bounds.back() != i) {
            bounds.push_back(i);
            if (g_e879_virtual_desc) e879RecordDir(type == ChunkType::MonotoneDesc);
        }
    }

    if (bounds.back() != n) { bounds.push_back(n); if (g_e879_virtual_desc) e879RecordDir(false); }

    // E750: when the realized run count is only slightly above a lower
    // power-of-two merge boundary, selectively precompact one adjacent pair
    // from each untouched triple until that boundary is reached. Restrict the
    // optimization to targets >=32 and excess <=20%; smaller boundaries were
    // rejected by E749/E750 acceptance.
    const std::size_t e750Runs = bounds.size() - 1;

    if (g_e879_virtual_desc && g_e879_merge_mode == 3) {
        for (std::size_t r = 0; r < e879RunDesc.size(); ++r)
            if (e879RunDesc[r])
                std::reverse(values.begin()+static_cast<std::ptrdiff_t>(bounds[r]),
                             values.begin()+static_cast<std::ptrdiff_t>(bounds[r+1]));
        e879RunDesc.clear();
    }

    auto e879MaterializeVirtualDesc = [&]() {
        if (e879RunDesc.empty()) return;
        for (std::size_t r = 0; r < e879RunDesc.size(); ++r)
            if (e879RunDesc[r])
                std::reverse(values.begin()+static_cast<std::ptrdiff_t>(bounds[r]),
                             values.begin()+static_cast<std::ptrdiff_t>(bounds[r+1]));
        e879RunDesc.clear();
    };
    if (!e879RunDesc.empty() && n >= 32768 && e750Runs >= 2 && e750Runs <= 4)
        e879MaterializeVirtualDesc();
    if (n >= 32768 && e750Runs >= 2 && e750Runs <= 4) {
        const std::size_t boundaries = e750Runs - 1;
        std::size_t overlap = 0;
        std::size_t minRun = n, maxRun = 0;
        for (std::size_t r = 0; r < e750Runs; ++r) {
            const std::size_t len = bounds[r+1] - bounds[r];
            minRun = std::min(minRun, len);
            maxRun = std::max(maxRun, len);
            if (r && less(values[bounds[r]], values[bounds[r]-1])) ++overlap;
        }
        if (overlap * 2 > boundaries && maxRun && minRun >= 512 && minRun * 3 <= maxRun) {
            mergeOuterRunsDirectRecursiveE817(values, bounds, 0, e750Runs, less);
            return;
        }
    }
    const std::size_t e750Target = std::bit_floor(e750Runs);
    const std::size_t e750Need = e750Runs - e750Target;
    const bool e750Eligible = e750Need >= 1 && e750Target >= 32 && e750Need * 100 <= e750Target * 20;
    if (e750Eligible) {
        e879MaterializeVirtualDesc();
        mergeOuterRunsBoundaryE750(values, bounds, less);
    } else if (e879RunDesc.empty()) {
        mergeOuterRunsEndpointAware(values, bounds, less);
    } else {
        mergeOuterRunsEndpointAwareVirtualE879(values, bounds, e879RunDesc, less);
    }
}

template<class T, class Less=std::less<T>>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void sort_control(std::vector<T>& values, Less less=Less{}) {
    g_e879_virtual_desc = false; g_e879_merge_mode = 1;
    sort_impl(values, less);
}

template<class T, class Less=std::less<T>>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void sort_virtual_iter(std::vector<T>& values, Less less=Less{}) {
    g_e879_virtual_desc = true; g_e879_merge_mode = 1;
    sort_impl(values, less);
}

template<class T, class Less=std::less<T>>
__attribute__((noinline))
void sort_virtual_ptr(std::vector<T>& values, Less less=Less{}) {
    g_e879_virtual_desc = true; g_e879_merge_mode = 2;
    sort_impl(values, less);
}

template<class T, class Less=std::less<T>>
__attribute__((noinline))
void sort_deferred_materialize(std::vector<T>& values, Less less=Less{}) {
    g_e879_virtual_desc = true; g_e879_merge_mode = 3;
    sort_impl(values, less);
}

} // namespace jessesort::experimental::e879f_merge_isolation
