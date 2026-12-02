#include <algorithm>
#include <cstdint>
#include <iostream>
#include <iomanip>
#include <memory>
#include <random>
#include <span>
#include <vector>
#include "../benchmarks/inputs.h"
#include <jessesort/detail/phase_range.h>

static std::uint64_t paired_noise_seed(std::size_t n, int pct, int trial) {
    std::uint64_t x = 0xE8684E4F495345ULL;
    x ^= static_cast<std::uint64_t>(n) * 0x9E3779B97F4A7C15ULL;
    x ^= static_cast<std::uint64_t>(pct) * 0xD1B54A32D192ED03ULL;
    x ^= static_cast<std::uint64_t>(trial + 2) * 0x94D049BB133111EBULL;
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ULL;
    x ^= x >> 27; x *= 0x94D049BB133111EBULL;
    x ^= x >> 31;
    return x;
}

static std::vector<int> make_noise(std::size_t n, int pct, int trial, bool rev) {
    std::vector<int> v(n);
    std::mt19937_64 rng(paired_noise_seed(n,pct,trial));
    if (rev) jessesort::bench::inputs::reverse_noise(v,rng,pct/100.0);
    else jessesort::bench::inputs::sorted_noise(v,rng,pct/100.0);
    return v;
}

struct CountLess {
    std::uint64_t* c;
    bool operator()(const int&a,const int&b) const { ++*c; return a<b; }
};

struct Stats { std::uint64_t insCmp=0, shifts=0, mergeCmp=0; };

static Stats repair_count(std::vector<int>& v, bool mirror_partition) {
    constexpr std::size_t B=128;
    const std::size_t n=v.size();
    Stats s{};
    std::vector<std::size_t> ends;
    ends.reserve((n+B-1)/B);
    std::size_t b=0;
    if (mirror_partition && n%B) {
        const std::size_t e=n%B;
        for(std::size_t i=1;i<e;++i){
            int value=std::move(v[i]); std::size_t j=i;
            while(j>0){ ++s.insCmp; if(!(value<v[j-1])) break; v[j]=std::move(v[j-1]); --j; ++s.shifts; }
            v[j]=std::move(value);
        }
        ends.push_back(e); b=e;
    }
    for(;b<n;b+=B){
        const std::size_t e=std::min(n,b+B);
        for(std::size_t i=b+1;i<e;++i){
            int value=std::move(v[i]); std::size_t j=i;
            while(j>b){ ++s.insCmp; if(!(value<v[j-1])) break; v[j]=std::move(v[j-1]); --j; ++s.shifts; }
            v[j]=std::move(value);
        }
        ends.push_back(e);
    }
    std::uint64_t mc=0;
    jessesort::simulated_phase_range_engine_e691::mergePreparedRunsFromSpanE283<int,CountLess>(
      std::span<int>(v.data(),v.size()), ends, CountLess{&mc});
    s.mergeCmp=mc;
    return s;
}

int main(){
    std::cout << "n,pct,trial,kind,ins_cmp,shifts,merge_cmp,total_cmp,ok\n";
    for(std::size_t n: {99840u,100000u,100096u}) for(int pct: {1,2,5}) for(int trial=0;trial<100;++trial){
        auto a=make_noise(n,pct,trial,false);
        auto r=make_noise(n,pct,trial,true);
        std::reverse(r.begin(),r.end());
        auto rm=r;
        auto sa=repair_count(a,false);
        auto sr=repair_count(r,false);
        auto sm=repair_count(rm,true);
        auto emit=[&](const char* kind,const Stats&s,const std::vector<int>&v){
            std::cout<<n<<','<<pct<<','<<trial<<','<<kind<<','<<s.insCmp<<','<<s.shifts<<','<<s.mergeCmp<<','<<(s.insCmp+s.mergeCmp)<<','<<(std::is_sorted(v.begin(),v.end())?1:0)<<'\n';
        };
        emit("ascending_current",sa,a); emit("reverse_current",sr,r); emit("reverse_mirror_partition",sm,rm);
    }
}
