#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <random>
#include <span>
#include <vector>
#include "../benchmarks/inputs.h"
#include <jessesort/detail/sort_engine.h>
#include <jessesort/detail/phase_range.h>
using Clock=std::chrono::steady_clock;
static volatile std::uint64_t sink=0;
static std::uint64_t seed(std::size_t n,int pct,int trial){std::uint64_t x=0xE8684E4F495345ULL;x^=(std::uint64_t)n*0x9E3779B97F4A7C15ULL;x^=(std::uint64_t)pct*0xD1B54A32D192ED03ULL;x^=(std::uint64_t)(trial+2)*0x94D049BB133111EBULL;x^=x>>30;x*=0xBF58476D1CE4E5B9ULL;x^=x>>27;x*=0x94D049BB133111EBULL;x^=x>>31;return x;}
static std::vector<int> makev(int pct,int trial,bool rev){std::vector<int>v(100000);std::mt19937_64 r(seed(v.size(),pct,trial));if(rev)jessesort::bench::inputs::reverse_noise(v,r,pct/100.0);else jessesort::bench::inputs::sorted_noise(v,r,pct/100.0);return v;}
template<class F> double us(F&&f){auto a=Clock::now();f();auto b=Clock::now();return std::chrono::duration<double,std::micro>(b-a).count();}
static void consume(const std::vector<int>&v){sink^=(std::uint32_t)v[v.size()/2];}
static void mirrorRepair(std::span<int>a){constexpr std::size_t B=128;size_t n=a.size(),b=0;std::vector<size_t>ends;ends.reserve((n+B-1)/B);auto one=[&](size_t s,size_t e){for(size_t i=s+1;i<e;++i){int value=std::move(a[i]);size_t j=i;while(j>s&&value<a[j-1]){a[j]=std::move(a[j-1]);--j;}a[j]=std::move(value);}ends.push_back(e);};if(n%B){one(0,n%B);b=n%B;}for(;b<n;b+=B)one(b,std::min(n,b+B));jessesort::simulated_phase_range_engine_e691::mergePreparedRunsFromSpanE283(a,ends,std::less<int>{});}
int main(int argc,char**argv){int trial=std::stoi(argv[1]),pos=std::stoi(argv[2]);std::cout<<std::fixed<<std::setprecision(6);for(int pct:{1,2,5}){auto a0=makev(pct,trial,false);auto r0=makev(pct,trial,true);std::reverse(r0.begin(),r0.end());std::array<int,3>ord={0,1,2};std::rotate(ord.begin(),ord.begin()+(pos%3),ord.end());double t[3]{};for(int op:ord){auto v=(op==0?a0:r0);if(op==0||op==1)t[op]=us([&]{jessesort::simulated_direct_live_phase::repairSparseSpan128E792<int,std::less<int>>(std::span<int>(v.data(),v.size()),std::less<int>{});consume(v);});else t[op]=us([&]{mirrorRepair(std::span<int>(v.data(),v.size()));consume(v);});}std::cout<<trial<<','<<pos<<','<<pct<<','<<t[0]<<','<<t[1]<<','<<t[2]<<'\n';}}
