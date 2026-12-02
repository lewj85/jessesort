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
static volatile std::uint64_t sink = 0;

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

static inline void reflect_values(std::vector<int>& v) {
    const int mx = static_cast<int>(v.size()) - 1;
    for (int &x: v) x = mx - x;
}
static inline void xor_sweep(std::vector<int>& v) {
    constexpr int mask = static_cast<int>(0x5A5A5A5Au);
    for (int &x: v) x ^= mask;
}
static inline void consume(const std::vector<int>& v) {
    if (!v.empty()) sink ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(v[v.size()/2]));
}

template<class F>
static double time_us(F&& f) {
    auto t0=Clock::now(); f(); auto t1=Clock::now();
    return std::chrono::duration<double,std::micro>(t1-t0).count();
}

int main(int argc,char**argv){
    if(argc!=3){std::cerr<<"usage: e870_gh TRIAL POS(0..4)\n"; return 2;}
    int trial=std::stoi(argv[1]); int pos=std::stoi(argv[2]);
    constexpr std::size_t n=100000;
    constexpr int G_PAIRS=16; // 32 full-array passes; divide by 32 for per-pass cost.
    std::cout<<std::fixed<<std::setprecision(6);
    for(int pct: {1,2,5,10}) for(bool rev: {false,true}) {
        auto src=make_noise(n,pct,trial,rev);
        const char* dir=rev?"Reverse":"Sorted";
        // Five-position schedule rotates the operation order to avoid one fixed cache/order owner.
        std::array<int,6> order={0,1,2,3,4,5};
        std::rotate(order.begin(), order.begin()+(pos%6), order.end());
        std::array<double,6> t{};
        for(int op:order){
            auto v=src; // untimed setup, identical source for every probe
            if(op==0) t[op]=time_us([&]{ for(int r=0;r<G_PAIRS;r++){std::reverse(v.begin(),v.end()); std::reverse(v.begin(),v.end());} consume(v); });
            if(op==1) t[op]=time_us([&]{ for(int r=0;r<G_PAIRS;r++){xor_sweep(v); xor_sweep(v);} consume(v); });
            if(op==2) t[op]=time_us([&]{ std::reverse(v.begin(),v.end()); consume(v); });
            if(op==3) t[op]=time_us([&]{ reflect_values(v); consume(v); });
            if(op==4) t[op]=time_us([&]{ std::reverse(v.begin(),v.end()); jessesort::simulated_direct_live_phase::repairSparseSpan128E792<int,std::less<int>>(std::span<int>(v.data(),v.size()),std::less<int>{}); consume(v); });
            if(op==5) t[op]=time_us([&]{ reflect_values(v); jessesort::simulated_direct_live_phase::repairSparseSpan128E792<int,std::less<int>>(std::span<int>(v.data(),v.size()),std::less<int>{}); consume(v); });
        }
        std::cout<<trial<<','<<pos<<','<<dir<<"Noise"<<pct
                 <<','<<(t[0]/(2.0*G_PAIRS))<<','<<(t[1]/(2.0*G_PAIRS))
                 <<','<<t[2]<<','<<t[3]<<','<<t[4]<<','<<t[5]<<"\n";
    }
    return 0;
}
