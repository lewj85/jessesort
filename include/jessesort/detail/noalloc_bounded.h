#pragma once

// Maintained performance-oriented allocation-free live-phase pipeline.
// E728 rebased adaptive noalloc onto the E691->E701->E706->E723->E726
// live-phase front end. E729 historically added one size-gated, whole-input mature
// noalloc long-natural-run attempt before the live-phase loop; E767 disabled that
// adaptive prepass, and E803 removes its compile-time-dead maintained machinery.
// E797 propagates E796's post-fast-exit sorted-noise regime router to both
// maintained noalloc owners using allocation-free owner-specific realizations.
// Strict remains a separate public contract but shares this templated core.

#include <jessesort/detail/sort_engine.h>
#include <jessesort/detail/noalloc_direct.h>
#include <jessesort/detail/noalloc_fallback.h>
#include <jessesort/detail/noalloc_merge.h>
#include <jessesort/detail/sparse.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <functional>
#include <span>
#include <type_traits>
#include <vector>

namespace jessesort::allocation_free_live_phase_bounded {

inline constexpr std::size_t kMaxRegions = 64;
inline constexpr std::size_t kMaxRuns = 64;
template<class T,class Less,bool Adaptive>
void mergePair(std::span<T> s, std::size_t b, std::size_t m, std::size_t e, Less less);

// E797/E801 retained sorted-noise classifier. E801 keeps per-window counts from
// the existing eight-window probe so very-light distributed sparse disorder can
// take sparse128 before paying the later O(n) directional-count scan.
template<class T, class Less>
__attribute__((noinline)) int e797SortedNoiseRoute(const std::vector<T>& a, Less less) {
    const std::size_t n=a.size(); if(n<10000) return 0;
    unsigned probeDesc=0,probeAsc=0; std::array<unsigned,8> probeDescW{},probeAscW{};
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

template<class T,class Less,bool Adaptive>
void e797Sparse128Unchecked(std::vector<T>& a, Less less){
    constexpr std::size_t B=128; const std::size_t n=a.size();
    for(std::size_t begin=0;begin<n;begin+=B){const std::size_t end=std::min(n,begin+B);for(std::size_t i=begin+1;i<end;++i){T value=std::move(a[i]);std::size_t j=i;while(j>begin&&less(value,a[j-1])){a[j]=std::move(a[j-1]);--j;}a[j]=std::move(value);}}
    std::span<T> s(a.data(),a.size());
    for(std::size_t width=B;width<n;){for(std::size_t begin=0;begin<n;begin+=2*width){const std::size_t m=std::min(n,begin+width),e=std::min(n,begin+2*width);if(m<e)mergePair<T,Less,Adaptive>(s,begin,m,e,less);}if(width>n/2)break;width*=2;}
}

struct Run { std::size_t b{}, e{}; bool desc{}; };

template<class T, class Less>
void rawBoundedSort(std::span<T> s, Less less) {
    if (s.size() < 2) return;
    if constexpr (jessesort::simulated_legacy::specializedIntegralEligible<T, Less> &&
                  std::is_copy_constructible_v<T> && std::is_copy_assignable_v<T>) {
        jessesort::simulated_legacy::highEntropyQuickSortProduction(
            s.data(), s.size(), 2 * static_cast<int>(std::bit_width(s.size())),
            less, false, T{});
    } else {
        jessesort::simulated_legacy::highEntropyHeapSortFallback(s.data(), s.size(), less);
    }
}

template<class T, class Less>
bool discoverRuns(std::span<T> s, std::array<Run,kMaxRuns>& runs, std::size_t& rc, Less less) {
    rc=0; std::size_t i=0, n=s.size();
    while(i<n){
        if(rc==kMaxRuns) return false;
        std::size_t b=i;
        if(i+1==n){ runs[rc++]={b,n,false}; break; }
        bool d=less(s[i+1],s[i]); i+=2;
        if(d) while(i<n && less(s[i],s[i-1])) ++i;
        else while(i<n && !less(s[i],s[i-1])) ++i;
        runs[rc++]={b,i,d};
    }
    return true;
}

template<class T, class Less, bool Adaptive>
void mergePair(std::span<T> s, std::size_t b, std::size_t m, std::size_t e, Less less) {
    if(b==m||m==e) return;
    if(!less(s[m],s[m-1])) return;
    if(!less(s[b],s[e-1])) { std::rotate(s.begin()+b,s.begin()+m,s.begin()+e); return; }
    auto f=s.begin()+static_cast<std::ptrdiff_t>(b),
         mid=s.begin()+static_cast<std::ptrdiff_t>(m),
         l=s.begin()+static_cast<std::ptrdiff_t>(e);
    if constexpr (Adaptive) {
        constexpr std::size_t bytes=8192;
        constexpr std::size_t cap=bytes/sizeof(T);
        if constexpr (cap>=2) {
            using Storage=std::aligned_storage_t<sizeof(T),alignof(T)>;
            std::array<Storage,cap> storage;
            T* scratch=reinterpret_cast<T*>(storage.data());
            jessesort::allocation_free_direct::mergeRecursiveLeafBufferedNoAlloc(
                f,mid,l,less,scratch,cap,false);
        } else {
            jessesort::allocation_free_low_run::mergeRecursiveNoAlloc(f,mid,l,less);
        }
    } else {
        jessesort::allocation_free_low_run::mergeRecursiveNoAlloc(f,mid,l,less);
    }
}

template<class T, class Less, bool Adaptive>
void sortRegion(std::span<T> s, Less less) {
    if(s.size()<2) return;
    // Cheap monotone region guard.
    bool asc=true, desc=true;
    for(std::size_t i=1;i<s.size();++i){
        if(less(s[i],s[i-1])) asc=false;
        if(less(s[i-1],s[i])) desc=false;
        if(!asc&&!desc) break;
    }
    if(asc) return;
    if(desc){ std::reverse(s.begin(),s.end()); return; }

    std::array<Run,kMaxRuns> runs{}; std::size_t rc=0;
    if(!discoverRuns(s,runs,rc,less)){ rawBoundedSort(s,less); return; }
    for(std::size_t r=0;r<rc;++r) if(runs[r].desc)
        std::reverse(s.begin()+static_cast<std::ptrdiff_t>(runs[r].b),
                     s.begin()+static_cast<std::ptrdiff_t>(runs[r].e));
    while(rc>1){
        std::size_t out=0;
        for(std::size_t r=0;r<rc;r+=2){
            if(r+1==rc){ runs[out++]={runs[r].b,runs[r].e,false}; continue; }
            const auto b=runs[r].b,m=runs[r].e,e=runs[r+1].e;
            mergePair<T,Less,Adaptive>(s,b,m,e,less);
            runs[out++]={b,e,false};
        }
        rc=out;
    }
}

template<class T, class Less, bool Adaptive>
void mergeRegions(std::span<T> a, std::array<std::size_t,kMaxRegions+1>& bounds,
                  std::size_t bc, Less less) {
    while(bc>2){
        std::array<std::size_t,kMaxRegions+1> next{}; std::size_t nc=1; next[0]=0;
        const std::size_t runs=bc-1;
        for(std::size_t r=0;r<runs;r+=2){
            const std::size_t b=bounds[r],m=bounds[r+1];
            if(r+1==runs){ next[nc++]=m; continue; }
            const std::size_t e=bounds[r+2];
            mergePair<T,Less,Adaptive>(a,b,m,e,less);
            next[nc++]=e;
        }
        bounds=next; bc=nc;
    }
}


template<class T, class Less, bool Adaptive>
void sortImpl(std::vector<T>& values, Less less) {
    const std::size_t n=values.size(); if(n<2) return;
    if(jessesort::detail::tryTinyInsertionSort(values,less)) return;

    // E803 removes adaptive's compile-time-unreachable historical E729
    // whole-input prepass from maintained production. The exact pre-clean
    // historical implementation is omitted from the cleaned tree; strict retains
    // its separately validated, active E729-style prepass.

    // E797: adaptive preserves its mature E726 sparse admission here. Strict
    // defers its existing E726 fallback until after whole-input monotone and
    // E796-derived sorted-noise routing, so SN1/2 can use a bounded sparse128 backend.
    if constexpr (Adaptive) {
        if(n>=10000) {
            const auto sparseDirection = jessesort::detail::sparseMiddleDensityDirection<T,Less>(
                std::span<const T>(values.data(),values.size()),less);
            if(sparseDirection != jessesort::detail::SparseMiddleDensityDirection::None) {
                if(sparseDirection == jessesort::detail::SparseMiddleDensityDirection::Descending)
                    std::reverse(values.begin(),values.end());
                if(jessesort::allocation_free_direct::trySparseDistributedDisorderDirectNoAlloc(values,less)) return;
            }
        }
    }

    std::span<T> a(values.data(),values.size());
    constexpr std::size_t kMinGhost=32,kInitial=1024,kMaxStep=8192;
    std::array<std::size_t,kMaxRegions+1> bounds{}; std::size_t bc=1; bounds[0]=0;
    // E790 adaptive-only route-history suppressor. After enough route history,
    // if ghosts remain a tiny (<10%) share, Patience fragmentation is persistent,
    // and every observed consecutive ghost boundary overlaps, stop manufacturing
    // additional ghost boundaries. Strict compiles this bookkeeping away.
    std::size_t e790GhostElems=0,e790PatienceRegions=0,e790GhostPairs=0,e790OverlapPairs=0;
    bool e790PrevGhost=false; std::size_t e790PrevBegin=0,e790PrevEnd=0;
    auto e790AcceptGhost=[&](std::size_t gb,std::size_t ge){
        if constexpr (Adaptive) {
            e790GhostElems += ge-gb;
            if(e790PrevGhost){
                ++e790GhostPairs;
                const bool overlap = less(a[gb],a[e790PrevEnd-1]) && less(a[e790PrevBegin],a[ge-1]);
                if(overlap) ++e790OverlapPairs;
            }
            e790PrevGhost=true; e790PrevBegin=gb; e790PrevEnd=ge;
        }
    };
    auto e790ShouldSuppress=[&](std::size_t pos){
        if constexpr (!Adaptive) return false;
        return pos>=32768 && e790PatienceRegions>=8 && e790GhostPairs>=2 &&
               e790OverlapPairs==e790GhostPairs && e790GhostElems*10<pos;
    };
    auto pushBound=[&](std::size_t x)->bool{
        if(bounds[bc-1]==x) return true;
        if(bc==bounds.size()){
            // E806: the 64-region cap is an economic policy boundary, not just
            // metadata exhaustion. If it is reached very late and no prior
            // region dominates the prefix, merge the accumulated prefix, reset
            // the fixed boundary list, and continue. This preserves the 64-slot
            // noalloc metadata while avoiding a whole-array raw fallback on
            // late heterogeneous decompositions.
            if(n>=50000 && x*3>=n*2){
                std::size_t mx=0;
                for(std::size_t r=0;r+1<bc;++r) mx=std::max(mx,bounds[r+1]-bounds[r]);
                if(mx*5<n){
                    const std::size_t prev=bounds[bc-1];
                    mergeRegions<T,Less,Adaptive>(a,bounds,bc,less);
                    bc=2; bounds[0]=0; bounds[1]=prev;
                    bounds[bc++]=x; return true;
                }
            }
            return false;
        }
        bounds[bc++]=x; return true;
    };

    std::size_t i=0;
    std::size_t q=1; while(q<n && !less(a[q-1],a[q]) && !less(a[q],a[q-1])) ++q;
    if(q==n) return;
    bool initialDesc=less(a[q],a[q-1]);
    std::size_t initialEnd=initialDesc
      ? jessesort::simulated_direct_live_phase::extendDescending(a,0,less)
      : jessesort::simulated_direct_live_phase::extendAscending(a,0,less);
    if(initialEnd==n){ if(initialDesc) std::reverse(a.begin(),a.end()); return; }
    // E797: same free initial-run prerequisite as retained E796.
    if(initialEnd < 512) {
        const int route=e797SortedNoiseRoute(values,less);
        if(route==1 || route==3){ if(route==3) std::reverse(values.begin(),values.end()); e797Sparse128Unchecked<T,Less,Adaptive>(values,less); return; }
        if(route==2){ sortRegion<T,Less,Adaptive>(a,less); return; }
    }
    // Restore strict's existing E726 behavior only after E797 had the chance to
    // claim the very-light regime. Adaptive already handled this detector above.
    if constexpr (!Adaptive) {
        if(n>=10000) {
            const auto sparseDirection = jessesort::detail::sparseMiddleDensityDirection<T,Less>(
                std::span<const T>(values.data(),values.size()),less);
            if(sparseDirection != jessesort::detail::SparseMiddleDensityDirection::None) {
                jessesort::allocation_free_bounded::fallbackNoAlloc(values,less); return;
            }
        }
    }
    if(initialEnd>=kMinGhost){
        if(initialDesc) std::reverse(a.begin(),a.begin()+static_cast<std::ptrdiff_t>(initialEnd));
        e790AcceptGhost(0,initialEnd); i=initialEnd; if(!pushBound(i)){ rawBoundedSort(a,less); return; }
    }

    while(i<n){
        std::size_t firstEnd=std::min(n,i+kInitial);
        auto type=jessesort::simulated_direct_live_phase::classifyChunk<T,Less>(
          std::span<const T>(a.data()+static_cast<std::ptrdiff_t>(i),firstEnd-i),less);
        std::size_t actualEnd=firstEnd;
        if(type==jessesort::simulated_direct_live_phase::ChunkType::MonotoneAsc){
            std::size_t re=jessesort::simulated_direct_live_phase::extendAscending(a,i,less);
            if(re-i>=kMinGhost && !e790ShouldSuppress(i)){ actualEnd=re; e790AcceptGhost(i,re); }
            else { type=jessesort::simulated_direct_live_phase::ChunkType::Patience; if constexpr (Adaptive) e790PrevGhost=false; }
        } else if(type==jessesort::simulated_direct_live_phase::ChunkType::MonotoneDesc){
            std::size_t re=jessesort::simulated_direct_live_phase::extendDescending(a,i,less);
            if(re-i>=kMinGhost && !e790ShouldSuppress(i)){ std::reverse(a.begin()+static_cast<std::ptrdiff_t>(i),a.begin()+static_cast<std::ptrdiff_t>(re)); actualEnd=re; e790AcceptGhost(i,re); }
            else { type=jessesort::simulated_direct_live_phase::ChunkType::Patience; if constexpr (Adaptive) e790PrevGhost=false; }
        }
        if(type==jessesort::simulated_direct_live_phase::ChunkType::Direct ||
           type==jessesort::simulated_direct_live_phase::ChunkType::Patience){
            std::size_t regionEnd=firstEnd,step=kInitial;
            while(regionEnd<n){
                step=std::min(kMaxStep,step*2); std::size_t pe=std::min(n,regionEnd+step);
                auto nt=jessesort::simulated_direct_live_phase::classifyChunk<T,Less>(
                  std::span<const T>(a.data()+static_cast<std::ptrdiff_t>(regionEnd),pe-regionEnd),less);
                if(nt!=type){
                    bool persistent=true; constexpr std::size_t stride=256;
                    for(std::size_t c=1;c<=2;++c){
                        std::size_t cs=regionEnd+c*stride; if(cs>=n){persistent=false;break;}
                        std::size_t ce=std::min(n,cs+kInitial);
                        auto ct=jessesort::simulated_direct_live_phase::classifyChunk<T,Less>(
                          std::span<const T>(a.data()+static_cast<std::ptrdiff_t>(cs),ce-cs),less);
                        if(ct!=nt){persistent=false;break;}
                    }
                    if(persistent) break;
                }
                regionEnd=pe;
            }
            actualEnd=regionEnd;
            auto region=std::span<T>(a.data()+static_cast<std::ptrdiff_t>(i),actualEnd-i);
            if(type==jessesort::simulated_direct_live_phase::ChunkType::Direct) rawBoundedSort(region,less);
            else { sortRegion<T,Less,Adaptive>(region,less); if constexpr (Adaptive) ++e790PatienceRegions; }
            if constexpr (Adaptive) e790PrevGhost=false;
        }
        i=actualEnd;
        if(!pushBound(i)){ rawBoundedSort(a,less); return; }
    }
    if(bounds[bc-1]!=n && !pushBound(n)){ rawBoundedSort(a,less); return; }
    if constexpr (!Adaptive) {
        if (bc > 2) {
            std::array<jessesort::allocation_free_bounded::RunDesc,
                       jessesort::allocation_free_low_run::kMaxRuns> runs{};
            const std::size_t rc = bc - 1;
            for (std::size_t r = 0; r < rc; ++r)
                runs[r] = {bounds[r], bounds[r + 1], false};
            jessesort::rust_unstable_noalloc_detail::mergeNaturalRunsTopLevelTrimmedNoAlloc(
                values, runs, rc, less);
            return;
        }
    }
    mergeRegions<T,Less,Adaptive>(a,bounds,bc,less);
}

template<class T,class Less=std::less<T>>
void sort_bounded(std::vector<T>& v,Less less=Less{}) { sortImpl<T,Less,true>(v,less); }

} // namespace jessesort::allocation_free_live_phase_bounded
