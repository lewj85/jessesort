#include "../benchmarks/seed.h"
#include "../benchmarks/inputs.h"
#include "../benchmarks/families.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace inputs = jessesort::bench::inputs;

struct CanonicalSpec { const char* name; int ordinal; };
static constexpr CanonicalSpec kCanonical[] = {
    {"Random",0},{"Sorted",1},{"Reverse",2},{"SortedNoise5",3},{"RandomCardinalityK25",4},
    {"Diverging",5},{"Sawtooth1000",6},{"MixedDirectionRuns",13},{"OrganPipe",8},{"Rotated",9}
};

template <class URBG>
static bool generate_canonical(std::vector<int>& v, const std::string& name, URBG& rng, int& ordinal) {
    for (const auto& c : kCanonical) {
        if (name != c.name) continue;
        ordinal = c.ordinal;
        switch (ordinal) {
            case 0: inputs::random(v,rng); break;
            case 1: inputs::sorted(v); break;
            case 2: inputs::reverse(v); break;
            case 3: inputs::sorted_noise(v,rng,0.05); break;
            case 4: inputs::random_cardinality(v,rng,25); break;
            case 5: inputs::diverging(v); break;
            case 6: inputs::sawtooth(v,1000); break;
            case 13: inputs::mixed_direction_runs(v,rng); break;
            case 8: inputs::organ_pipe(v); break;
            case 9: inputs::rotated(v,rng); break;
            default: return false;
        }
        return true;
    }
    return false;
}

static int noise_percent(const std::string& name) {
    for (const std::string p : {std::string("SortedNoise"), std::string("ReverseNoise")}) {
        if (name.rfind(p,0)==0) {
            try { int x=std::stoi(name.substr(p.size())); return (x>0&&x<=100)?x:-1; }
            catch (...) { return -1; }
        }
    }
    return -1;
}
static std::uint64_t paired_noise_seed(std::size_t n, int pct, int trial) {
    std::uint64_t x = 0xE8684E4F495345ULL;
    x ^= static_cast<std::uint64_t>(n) * 0x9E3779B97F4A7C15ULL;
    x ^= static_cast<std::uint64_t>(pct) * 0xD1B54A32D192ED03ULL;
    x ^= static_cast<std::uint64_t>(trial + 2) * 0x94D049BB133111EBULL;
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ULL; x ^= x >> 27; x *= 0x94D049BB133111EBULL; x ^= x >> 31;
    return x;
}

static bool make_input(std::vector<int>& out, const std::string& suite, const std::string& name,
                       std::size_t n, int trial) {
    out.resize(n);
    if (suite=="canonical") {
        int ordinal=-1; std::mt19937 probe(0); if(!generate_canonical(out,name,probe,ordinal)) return false;
        const unsigned seed=jessesort::bench::trial_seed(jessesort::bench::kCanonicalBaseSeed,n,ordinal,trial);
        if (ordinal==3) { std::mt19937_64 r(paired_noise_seed(n,5,trial)); return generate_canonical(out,name,r,ordinal); }
        if (ordinal==4) { std::mt19937_64 r(seed); return generate_canonical(out,name,r,ordinal); }
        std::mt19937 r(seed); return generate_canonical(out,name,r,ordinal);
    }
    if (suite=="ood") {
        auto fs=jessesort::bench::ood::families(); std::size_t fi=0; while(fi<fs.size()&&fs[fi].name!=name) ++fi;
        if(fi==fs.size()) return false;
        const int pct=noise_percent(name);
        std::uint64_t seed = pct>0 ? paired_noise_seed(n,pct,trial)
            : 0xE679000000000000ULL ^ (std::uint64_t(fi)<<32) ^ (std::uint64_t(trial+2)*0x9E3779B97F4A7C15ULL);
        std::mt19937_64 r(seed); fs[fi].generate(out,r); return true;
    }
    return false;
}

struct Profile {
    std::size_t processed=0, segments=0, changes=0, min_segment=0, max_segment=0, first_segment=0;
    std::size_t asc_segments=0, desc_segments=0, equal_edges=0, strict_edges=0;
    std::size_t primary_count=0, primary_min=0, primary_max=0;
    double primary_sum=0.0, primary_sumsq=0.0;
    bool whole_monotone=false, all_equal=false;
};

// E882A bounded front-end profile. Direction is defined on adjacent edges.
// Equal edges inherit the current segment once direction is established and do
// not themselves consume the direction-change budget. This is deliberately
// different from natural-run decomposition: a sawtooth reset is a one-edge
// descending segment, so repeated resets rapidly consume the bounded budget.
static Profile profile(const std::vector<int>& a, std::size_t max_changes=8) {
    Profile p; const std::size_t n=a.size();
    if(n<2){p.processed=n;p.whole_monotone=true;p.all_equal=true;return p;}
    std::size_t edge=1;
    while(edge<n && a[edge]==a[edge-1]) { ++p.equal_edges; ++edge; }
    if(edge==n){p.processed=n;p.segments=1;p.first_segment=n;p.min_segment=n;p.max_segment=n;p.whole_monotone=true;p.all_equal=true;return p;}
    int dir = a[edge] < a[edge-1] ? -1 : 1;
    const int initial_dir=dir;
    std::size_t seg_begin=0;
    auto record_primary=[&](int d, std::size_t len){ if(d!=initial_dir) return; ++p.primary_count; p.primary_sum+=double(len); p.primary_sumsq+=double(len)*double(len); if(p.primary_count==1){p.primary_min=p.primary_max=len;} else {p.primary_min=std::min(p.primary_min,len);p.primary_max=std::max(p.primary_max,len);} };
    ++p.strict_edges;
    ++edge;
    while(edge<n) {
        int d=0;
        if(a[edge]<a[edge-1]) d=-1;
        else if(a[edge-1]<a[edge]) d=1;
        else { ++p.equal_edges; ++edge; continue; }
        ++p.strict_edges;
        if(d!=dir) {
            const std::size_t seg_len=edge-seg_begin;
            ++p.segments;
            if(dir>0) ++p.asc_segments; else ++p.desc_segments;
            if(p.segments==1){p.first_segment=seg_len;p.min_segment=seg_len;p.max_segment=seg_len;}
            else {p.min_segment=std::min(p.min_segment,seg_len);p.max_segment=std::max(p.max_segment,seg_len);}
            record_primary(dir,seg_len);
            ++p.changes;
            if(p.changes>=max_changes){p.processed=edge;return p;}
            seg_begin=edge-1;
            dir=d;
        }
        ++edge;
    }
    const std::size_t seg_len=n-seg_begin;
    ++p.segments;
    if(dir>0) ++p.asc_segments; else ++p.desc_segments;
    if(p.segments==1){p.first_segment=seg_len;p.min_segment=seg_len;p.max_segment=seg_len;}
    else {p.min_segment=std::min(p.min_segment,seg_len);p.max_segment=std::max(p.max_segment,seg_len);}
    record_primary(dir,seg_len);
    p.processed=n;
    p.whole_monotone=(p.segments==1);
    return p;
}

int main(int argc,char**argv){
    std::size_t n=100000; int trials=100; if(argc>1)n=std::stoull(argv[1]); if(argc>2)trials=std::stoi(argv[2]);
    std::cout<<"suite,family,n,trial,processed,processed_frac,segments,changes,first_segment,min_segment,max_segment,asc_segments,desc_segments,equal_edges,strict_edges,primary_count,primary_min,primary_max,primary_cv,whole_monotone,all_equal\n";
    auto emit=[&](const std::string&s,const std::string&name){
        for(int t=0;t<trials;++t){std::vector<int> v;if(!make_input(v,s,name,n,t)){std::cerr<<"gen fail "<<s<<" "<<name<<"\n";std::exit(2);}auto p=profile(v);
            std::cout<<s<<','<<name<<','<<n<<','<<t<<','<<p.processed<<','<<std::setprecision(10)<<(double(p.processed)/double(n))<<','<<p.segments<<','<<p.changes<<','<<p.first_segment<<','<<p.min_segment<<','<<p.max_segment<<','<<p.asc_segments<<','<<p.desc_segments<<','<<p.equal_edges<<','<<p.strict_edges<<','<<p.primary_count<<','<<p.primary_min<<','<<p.primary_max<<','<<([&](){if(p.primary_count<2)return 0.0;double m=p.primary_sum/double(p.primary_count);double v=std::max(0.0,p.primary_sumsq/double(p.primary_count)-m*m);return m?std::sqrt(v)/m:0.0;})()<<','<<p.whole_monotone<<','<<p.all_equal<<'\n';}
    };
    for(auto c:kCanonical) emit("canonical",c.name);
    for(auto const& f:jessesort::bench::ood::families()) emit("ood",f.name);
}
