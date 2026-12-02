#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>
#include <vector>
#include <jessesort/detail/stable_u16.h>
#include <jessesort/detail/stable_arena.h>

namespace jessesort::stable_tagged {

// Maintained stable production owner (E863 promotion, 2026-09-23).
// E850 representation split plus locality-aware structural stability repair.

struct ArenaState { std::byte* base{}; std::size_t bytes{}; bool used{}; };

template<class T>
struct OneShotAllocator {
    using value_type=T;
    ArenaState* state{};
    OneShotAllocator()=default;
    explicit OneShotAllocator(ArenaState* s):state(s){}
    template<class U> OneShotAllocator(const OneShotAllocator<U>& o):state(o.state){}
    T* allocate(std::size_t n){
        const std::size_t need=n*sizeof(T);
        if(state && !state->used && need<=state->bytes){ state->used=true; return reinterpret_cast<T*>(state->base); }
        return static_cast<T*>(::operator new(need));
    }
    void deallocate(T* p,std::size_t) noexcept {
        if(state && reinterpret_cast<std::byte*>(p)==state->base) return;
        ::operator delete(p);
    }
    template<class U> bool operator==(const OneShotAllocator<U>& o)const noexcept{return state==o.state;}
    template<class U> bool operator!=(const OneShotAllocator<U>& o)const noexcept{return !(*this==o);}
    template<class> friend struct OneShotAllocator;
};

template<class T,class Less>
inline bool equivalent(const T&a,const T&b,Less less){return !less(a,b)&&!less(b,a);}

template<class OrderVec>
inline void radixSortUint32Run(OrderVec& order,std::size_t begin,std::size_t end,std::uint32_t* scratch){
    const std::size_t n=end-begin; if(n<2)return;
    std::array<std::size_t,256> count{},pos{};
    for(unsigned pass=0;pass<4;++pass){
        count.fill(0); const unsigned shift=pass*8;
        if((pass&1U)==0){
            for(std::size_t i=begin;i<end;++i) ++count[(order[i]>>shift)&0xffU];
            std::size_t sum=0;for(std::size_t b=0;b<256;++b){pos[b]=sum;sum+=count[b];}
            for(std::size_t i=begin;i<end;++i){auto v=order[i];scratch[pos[(v>>shift)&0xffU]++]=v;}
        }else{
            for(std::size_t i=0;i<n;++i) ++count[(scratch[i]>>shift)&0xffU];
            std::size_t sum=0;for(std::size_t b=0;b<256;++b){pos[b]=sum;sum+=count[b];}
            for(std::size_t i=0;i<n;++i){auto v=scratch[i];order[begin+pos[(v>>shift)&0xffU]++]=v;}
        }
    }
}

template<class T,class OrderVec,class Less>
__attribute__((noinline)) void repairRunsBaseline(const std::vector<T>& values,std::size_t off,OrderVec& order,Less less,std::uint32_t* scratch){
    constexpr std::size_t kRadixMin=128; std::size_t begin=0;
    while(begin<order.size()){
        std::size_t end=begin+1;
        while(end<order.size()&&equivalent(values[off+order[begin]],values[off+order[end]],less))++end;
        const std::size_t len=end-begin;
        if(len>1){bool inc=true;for(std::size_t i=begin+1;i<end;++i)if(order[i]<order[i-1]){inc=false;break;}
            if(!inc){if(len>=kRadixMin)radixSortUint32Run(order,begin,end,scratch);else std::sort(order.begin()+begin,order.begin()+end);}}
        begin=end;
    }
}

// Structural stability repair:
// An equal-key block needs repair iff its original-index sequence contains an
// adjacent descent. Build descent masks in fixed blocks without a data-dependent
// branch per pair, then comparator-check only the descent candidates. If a
// candidate is truly inside an equivalence block, expand to that full block and
// restore source-index order once.
template<class T,class OrderVec,class Less>
__attribute__((noinline)) void repairRunsBlockMask(const std::vector<T>& values,std::size_t off,OrderVec& order,Less less,std::uint32_t* scratch){
    constexpr std::size_t kRadixMin=128;
    const std::size_t n=order.size();
    if(n<2) return;
    std::size_t coveredUntil=0; // positions < coveredUntil belong to an already repaired block
    for(std::size_t base=1;base<n;base+=64){
        const std::size_t count=std::min<std::size_t>(64,n-base);
        std::uint64_t mask=0;
        for(std::size_t j=0;j<count;++j){
            const std::size_t p=base+j;
            mask |= static_cast<std::uint64_t>(order[p] < order[p-1]) << j;
        }
        while(mask){
            const unsigned bit=static_cast<unsigned>(__builtin_ctzll(mask));
            mask &= mask-1;
            const std::size_t p=base+bit;
            if(p<coveredUntil) continue;
            const auto leftTag=order[p-1], rightTag=order[p];
            if(!equivalent(values[off+leftTag],values[off+rightTag],less)) continue;

            std::size_t begin=p-1;
            while(begin>0 && equivalent(values[off+order[begin-1]],values[off+order[p]],less)) --begin;
            std::size_t end=p+1;
            while(end<n && equivalent(values[off+order[p]],values[off+order[end]],less)) ++end;

            const std::size_t len=end-begin;
            if(len>=kRadixMin) radixSortUint32Run(order,begin,end,scratch);
            else std::sort(order.begin()+static_cast<std::ptrdiff_t>(begin),order.begin()+static_cast<std::ptrdiff_t>(end));
            coveredUntil=end;
        }
    }
}

template<class T,class OrderVec,class Less>
inline void repairRunsAdaptive(const std::vector<T>& values,std::size_t off,OrderVec& order,Less less,std::uint32_t* scratch){
    const std::size_t n=order.size();
    if(n<2) return;
    constexpr std::size_t kSamples=16;
    const std::size_t samples=std::min<std::size_t>(kSamples,n-1);
    std::size_t desc=0, eq=0, local=0;
    constexpr std::size_t kCacheLineBytes=64;
    const std::size_t localSpan=std::max<std::size_t>(1,kCacheLineBytes/sizeof(T));
    for(std::size_t s=0;s<samples;++s){
        const std::size_t p=1 + (s*(n-1))/samples;
        const std::size_t a=static_cast<std::size_t>(order[p-1]);
        const std::size_t b=static_cast<std::size_t>(order[p]);
        desc += static_cast<std::size_t>(b<a);
        const std::size_t delta=(a>b)?(a-b):(b-a);
        local += static_cast<std::size_t>(delta<=localSpan);
        eq += static_cast<std::size_t>(equivalent(values[off+a],values[off+b],less));
    }
    // Cost-model gates: dense equality favors the linear equality-block scan;
    // near-universal descents leave structural repair nothing to skip; and
    // scattered source tags make its indirect candidate probes cache-unfriendly.
    if(eq*8>=samples || desc*8>=samples*7 || local*4<samples)
        repairRunsBaseline(values,off,order,less,scratch);
    else
        repairRunsBlockMask(values,off,order,less,scratch);
}

template<class T,class OrderVec>
inline void realize(std::vector<T>& values,std::size_t off,OrderVec& order,T* tmp){
    if constexpr(sizeof(T)<=8&&std::is_trivially_copyable_v<T>){
        for(std::size_t i=0;i<order.size();++i) tmp[i]=values[off+order[i]];
        std::copy_n(tmp,order.size(),values.begin()+static_cast<std::ptrdiff_t>(off));
    }else{
        for(std::size_t i=0;i<order.size();++i){if((std::size_t)order[i]==i)continue;T saved=std::move(values[off+i]);std::size_t cur=i;
            while((std::size_t)order[cur]!=i){auto src=(std::size_t)order[cur];values[off+cur]=std::move(values[off+src]);order[cur]=(std::uint32_t)cur;cur=src;}values[off+cur]=std::move(saved);order[cur]=(std::uint32_t)cur;}
    }
}

template<class T,class Less>
inline void sortTaggedSegment(std::vector<T>& values,std::size_t first,std::size_t last,Less less){
    const std::size_t n=last-first;if(n<2)return;
    if(n>(std::size_t)std::numeric_limits<std::uint32_t>::max()){std::stable_sort(values.begin()+first,values.begin()+last,less);return;}
    if constexpr(sizeof(T)<=8&&std::is_trivially_copyable_v<T>){
        const std::size_t tagBytes=n*sizeof(std::uint32_t);
        const std::size_t align=alignof(T);
        const std::size_t scratchOff=(tagBytes+align-1)&~(align-1);
        const std::size_t scratchBytes=std::max(n*sizeof(T),n*sizeof(std::uint32_t));
        std::unique_ptr<std::byte[]> block(new std::byte[scratchOff+scratchBytes]);
        ArenaState st{block.get(),tagBytes,false};
        using A=OneShotAllocator<std::uint32_t>;
        std::vector<std::uint32_t,A> order((A(&st)));
        order.resize(n);
        for(std::size_t i=0;i<n;++i)order[i]=(std::uint32_t)i;
        auto indirectLess=[&](std::uint32_t a,std::uint32_t b){return less(values[first+a],values[first+b]);};
        jessesort::experimental::e841_backend_arena::sort(order,indirectLess);
        auto* scratch32=reinterpret_cast<std::uint32_t*>(block.get()+scratchOff);
        repairRunsAdaptive(values,first,order,less,scratch32);
        auto* tmp=reinterpret_cast<T*>(block.get()+scratchOff);
        realize(values,first,order,tmp);
    }else{
        // Keep the generic/nontrivial-record path conservative for this experiment.
        std::vector<std::uint32_t> order(n);for(std::size_t i=0;i<n;++i)order[i]=(std::uint32_t)i;
        auto indirectLess=[&](std::uint32_t a,std::uint32_t b){return less(values[first+a],values[first+b]);};
        jessesort::experimental::e841_backend_arena::sort(order,indirectLess);
        std::vector<std::uint32_t> scratch(n);
        repairRunsAdaptive(values,first,order,less,scratch.data());
        realize(values,first,order,(T*)nullptr);
    }
}

template<class T,class Less=std::less<T>>
void sort(std::vector<T>& values,Less less=Less{}){
    const std::size_t n=values.size();if(n<2)return;
    // Preserve E850's proven 16-bit path exactly at small n.
    if(n<=65535){jessesort::experimental::e848_stable_u16_tags::sort(values,less);return;}
    std::size_t prefix=1;while(prefix<n&&!less(values[prefix],values[prefix-1]))++prefix;if(prefix==n)return;
    std::size_t suffix=n-1;while(suffix>0&&!less(values[suffix],values[suffix-1]))--suffix;
    const std::size_t minSpan=std::max<std::size_t>(32,n/4);const bool kp=prefix>=minSpan,ks=(n-suffix)>=minSpan;
    if(!kp&&!ks){sortTaggedSegment(values,0,n,less);return;}
    const std::size_t left=kp?prefix:0,right=ks?suffix:n;if(left<right)sortTaggedSegment(values,left,right,less);
    if(kp&&left<right)std::inplace_merge(values.begin(),values.begin()+left,values.begin()+right,less);
    if(ks)std::inplace_merge(values.begin(),values.begin()+right,values.end(),less);
}

} // namespace jessesort::stable_tagged
