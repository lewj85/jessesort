
#include <algorithm>
#include <cstdint>
#include <functional>
#include <iostream>
#include <random>
#include <span>
#include <vector>
#include "../benchmarks/inputs.h"
#include <jessesort/detail/sort_engine.h>
static std::uint64_t seed(std::size_t n,int pct,int trial){std::uint64_t x=0xE8684E4F495345ULL;x^=(std::uint64_t)n*0x9E3779B97F4A7C15ULL;x^=(std::uint64_t)pct*0xD1B54A32D192ED03ULL;x^=(std::uint64_t)(trial+2)*0x94D049BB133111EBULL;x^=x>>30;x*=0xBF58476D1CE4E5B9ULL;x^=x>>27;x*=0x94D049BB133111EBULL;x^=x>>31;return x;}
static std::vector<int> make(std::size_t n,int pct,int trial,bool rev){std::vector<int>v(n);std::mt19937_64 r(seed(n,pct,trial));if(rev)jessesort::bench::inputs::reverse_noise(v,r,pct/100.0);else jessesort::bench::inputs::sorted_noise(v,r,pct/100.0);return v;}
int main(){constexpr size_t n=100000;for(int t=0;t<100;t++)for(int p:{1,2,5})for(bool rev:{false,true}){auto v=make(n,p,t,rev);bool u=false;auto d=jessesort::detail::sparseMiddleDensityDirection<int,std::less<int>>(std::span<const int>(v.data(),v.size()),std::less<int>{},&u);std::span<int>a(v.data(),v.size());size_t q=1;while(q<n&&!std::less<int>{}(a[q-1],a[q])&&!std::less<int>{}(a[q],a[q-1]))++q;bool id=std::less<int>{}(a[q],a[q-1]);size_t end=id?jessesort::simulated_direct_live_phase::extendDescending(a,0,std::less<int>{}):jessesort::simulated_direct_live_phase::extendAscending(a,0,std::less<int>{});int r=-1;if(end<512)r=jessesort::simulated_direct_live_phase::e796PostMonotoneRoute(v,std::less<int>{});std::cout<<t<<','<<p<<','<<rev<<','<<(int)d<<','<<u<<','<<end<<','<<r<<'\n';}}
