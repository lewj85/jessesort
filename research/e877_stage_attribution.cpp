#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <random>
#include <span>
#include <string>
#include <vector>
#include "../benchmarks/inputs.h"
#include <jessesort/detail/sort_engine.h>

using Clock = std::chrono::steady_clock;
static volatile std::uint64_t sink877 = 0;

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

template<class F> static double time_us(F&& f) {
    auto a=Clock::now(); f(); auto b=Clock::now();
    return std::chrono::duration<double,std::micro>(b-a).count();
}
static inline void consume(const std::vector<int>& v) {
    if(!v.empty()) sink877 ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(v[v.size()/2]));
}

int main(int argc,char**argv){
    if(argc!=3){std::cerr<<"usage: e877_stage_attribution TRIAL POS\n";return 2;}
    const int trial=std::stoi(argv[1]); const int pos=std::stoi(argv[2]);
    constexpr std::size_t n=100000;
    constexpr int DET_REPS=64;
    constexpr int PRE_REPS=8;
    std::cout<<std::fixed<<std::setprecision(6);

    for(int pct: {1,2,5}) for(bool rev: {false,true}) {
        const auto src=make_noise(n,pct,trial,rev);
        bool uniform=false;
        const auto dir=jessesort::detail::sparseMiddleDensityDirection<int,std::less<int>>(
            std::span<const int>(src.data(),src.size()),std::less<int>{},&uniform);
        const int dircode = dir==jessesort::detail::SparseMiddleDensityDirection::Ascending?1:
                            dir==jessesort::detail::SparseMiddleDensityDirection::Descending?2:0;

        // Rotate measured operations to avoid giving a fixed cache/order advantage.
        std::array<int,6> order={0,1,2,3,4,5};
        std::rotate(order.begin(),order.begin()+(pos%6),order.end());
        std::array<double,6> t{};
        int preTrue=0;
        for(int op: order){
            if(op==0){ // full production owner
                auto v=src;
                t[op]=time_us([&]{ jessesort::simulated_direct_live_phase::sort(v,std::less<int>{}); consume(v); });
            } else if(op==1){ // E732 prepass only; repeat because it is much shorter than repair
                auto v=src;
                t[op]=time_us([&]{
                    for(int r=0;r<PRE_REPS;++r)
                        preTrue += jessesort::simulated_direct_live_phase::tryGlobalNaturalRunPrepassE732(v,std::less<int>{}) ? 1:0;
                    consume(v);
                })/PRE_REPS;
            } else if(op==2){ // E792 sparse detector only
                t[op]=time_us([&]{
                    int acc=0;
                    for(int r=0;r<DET_REPS;++r){
                        bool u=false;
                        auto d=jessesort::detail::sparseMiddleDensityDirection<int,std::less<int>>(
                            std::span<const int>(src.data(),src.size()),std::less<int>{},&u);
                        acc += static_cast<int>(d) + (u?4:0);
                    }
                    sink877 ^= static_cast<std::uint64_t>(acc);
                })/DET_REPS;
            } else if(op==3){ // normalized repair only: reverse outside timed section for descending
                auto v=src;
                if(rev) std::reverse(v.begin(),v.end());
                t[op]=time_us([&]{
                    jessesort::simulated_direct_live_phase::repairSparseSpan128E792<int,std::less<int>>(
                        std::span<int>(v.data(),v.size()),std::less<int>{}); consume(v);
                });
            } else if(op==4){ // E796 post-monotone router only
                t[op]=time_us([&]{
                    int acc=0;
                    for(int r=0;r<16;++r) acc += jessesort::simulated_direct_live_phase::e796PostMonotoneRoute(src,std::less<int>{});
                    sink877 ^= static_cast<std::uint64_t>(acc);
                })/16.0;
            } else if(op==5){ // exact production sparse tail: detector + conditional reverse + repair, no E732
                auto v=src;
                t[op]=time_us([&]{
                    bool u=false;
                    auto d=jessesort::detail::sparseMiddleDensityDirection<int,std::less<int>>(
                        std::span<const int>(v.data(),v.size()),std::less<int>{},&u);
                    if(d==jessesort::detail::SparseMiddleDensityDirection::Descending)
                        std::reverse(v.begin(),v.end());
                    if(d!=jessesort::detail::SparseMiddleDensityDirection::None && !u)
                        jessesort::simulated_direct_live_phase::repairSparseSpan128E792<int,std::less<int>>(
                            std::span<int>(v.data(),v.size()),std::less<int>{});
                    consume(v);
                });
            }
        }
        std::cout<<trial<<','<<pos<<','<<(rev?"Reverse":"Sorted")<<"Noise"<<pct
                 <<','<<dircode<<','<<(uniform?1:0)<<','<<preTrue
                 <<','<<t[0]<<','<<t[1]<<','<<t[2]<<','<<t[3]<<','<<t[4]<<','<<t[5]<<"\n";
    }
}
