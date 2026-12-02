#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>
#include <jessesort/detail/sort_engine.h>

namespace jessesort::experimental::e848_stable_u16_tags {

template<class Index>
inline void radixSortIndexRun(std::vector<Index>& order, std::size_t begin, std::size_t end,
                              std::vector<Index>& scratch) {
    const std::size_t n=end-begin; if(n<2)return;
    if(scratch.size()<n) scratch.resize(n);
    std::array<std::size_t,256> count{},pos{};
    constexpr unsigned passes=sizeof(Index);
    for(unsigned pass=0;pass<passes;++pass){
        count.fill(0); const unsigned shift=pass*8;
        if((pass&1U)==0){
            for(std::size_t i=begin;i<end;++i) ++count[(static_cast<std::uint64_t>(order[i])>>shift)&0xffU];
            std::size_t sum=0;for(std::size_t b=0;b<256;++b){pos[b]=sum;sum+=count[b];}
            for(std::size_t i=begin;i<end;++i){auto v=order[i];scratch[pos[(static_cast<std::uint64_t>(v)>>shift)&0xffU]++]=v;}
        }else{
            for(std::size_t i=0;i<n;++i) ++count[(static_cast<std::uint64_t>(scratch[i])>>shift)&0xffU];
            std::size_t sum=0;for(std::size_t b=0;b<256;++b){pos[b]=sum;sum+=count[b];}
            for(std::size_t i=0;i<n;++i){auto v=scratch[i];order[begin+pos[(static_cast<std::uint64_t>(v)>>shift)&0xffU]++]=v;}
        }
    }
}

template<class T,class Less>
inline bool equivalent(const T&a,const T&b,Less less){return !less(a,b)&&!less(b,a);}

template<class T,class Index,class Less>
inline void repairRuns(const std::vector<T>& values,std::size_t off,std::vector<Index>& order,Less less){
    constexpr std::size_t kRadixMin=128;
    std::vector<Index> scratch;
    std::size_t begin=0;
    while(begin<order.size()){
        std::size_t end=begin+1;
        while(end<order.size()&&equivalent(values[off+static_cast<std::size_t>(order[begin])],values[off+static_cast<std::size_t>(order[end])],less))++end;
        const std::size_t len=end-begin;
        if(len>1){
            bool inc=true;for(std::size_t i=begin+1;i<end;++i)if(order[i]<order[i-1]){inc=false;break;}
            if(!inc){if(len>=kRadixMin)radixSortIndexRun(order,begin,end,scratch);else std::sort(order.begin()+static_cast<std::ptrdiff_t>(begin),order.begin()+static_cast<std::ptrdiff_t>(end));}
        }
        begin=end;
    }
}

template<class T,class Index>
inline void realize(std::vector<T>& values,std::size_t off,std::vector<Index>& order){
    if constexpr(sizeof(T)<=8&&std::is_trivially_copyable_v<T>&&std::is_default_constructible_v<T>){
        std::unique_ptr<T[]> tmp(new T[order.size()]);
        for(std::size_t i=0;i<order.size();++i)tmp[i]=values[off+static_cast<std::size_t>(order[i])];
        std::copy_n(tmp.get(),order.size(),values.begin()+static_cast<std::ptrdiff_t>(off));
        return;
    }
    for(std::size_t i=0;i<order.size();++i){if(static_cast<std::size_t>(order[i])==i)continue;T saved=std::move(values[off+i]);std::size_t cur=i;
        while(static_cast<std::size_t>(order[cur])!=i){auto src=static_cast<std::size_t>(order[cur]);values[off+cur]=std::move(values[off+src]);order[cur]=static_cast<Index>(cur);cur=src;}values[off+cur]=std::move(saved);order[cur]=static_cast<Index>(cur);}
}

template<class T,class Index,class Less>
inline void sortTaggedAs(std::vector<T>& values,std::size_t first,std::size_t last,Less less){
    const std::size_t n=last-first;
    std::vector<Index> order(n);for(std::size_t i=0;i<n;++i)order[i]=static_cast<Index>(i);
    auto indirectLess=[&](Index a,Index b){return less(values[first+static_cast<std::size_t>(a)],values[first+static_cast<std::size_t>(b)]);};
    jessesort::simulated_direct_live_phase::sort(order,indirectLess);
    repairRuns(values,first,order,less);
    realize(values,first,order);
}

template<class T,class Less>
inline void sortTaggedSegment(std::vector<T>& values,std::size_t first,std::size_t last,Less less){
    const std::size_t n=last-first;if(n<2)return;
    if(n<=static_cast<std::size_t>(std::numeric_limits<std::uint16_t>::max())){
        sortTaggedAs<T,std::uint16_t>(values,first,last,less);return;
    }
    if(n<=static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())){
        sortTaggedAs<T,std::uint32_t>(values,first,last,less);return;
    }
    std::stable_sort(values.begin()+static_cast<std::ptrdiff_t>(first),values.begin()+static_cast<std::ptrdiff_t>(last),less);
}

template<class T,class Less=std::less<T>>
void sort(std::vector<T>& values,Less less=Less{}){
    const std::size_t n=values.size();if(n<2)return;
    std::size_t prefix=1;while(prefix<n&&!less(values[prefix],values[prefix-1]))++prefix;if(prefix==n)return;
    std::size_t suffix=n-1;while(suffix>0&&!less(values[suffix],values[suffix-1]))--suffix;
    const std::size_t minSpan=std::max<std::size_t>(32,n/4);const bool kp=prefix>=minSpan,ks=(n-suffix)>=minSpan;
    if(!kp&&!ks){sortTaggedSegment(values,0,n,less);return;}
    const std::size_t left=kp?prefix:0,right=ks?suffix:n;if(left<right)sortTaggedSegment(values,left,right,less);
    if(kp&&left<right)std::inplace_merge(values.begin(),values.begin()+static_cast<std::ptrdiff_t>(left),values.begin()+static_cast<std::ptrdiff_t>(right),less);
    if(ks)std::inplace_merge(values.begin(),values.begin()+static_cast<std::ptrdiff_t>(right),values.end(),less);
}
}
