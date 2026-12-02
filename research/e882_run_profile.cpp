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
    std::size_t processed=0, runs=0, min_run=0, max_run=0, first_run=0;
    std::size_t asc_runs=0, desc_runs=0, equal_only_runs=0, equal_edges=0, strict_edges=0;
    double run_sum=0.0, run_sumsq=0.0;
    bool whole_monotone=false, all_equal=false, exhausted_budget=false;
};

// E882A-v4: bounded PARTITIONED maximal monotone-run profile.
// Runs do not overlap.  If a run breaks on element j, j begins the next run.
// This allows repeated same-direction runs separated by a violating boundary
// (e.g. Sawtooth25) to consume the run budget correctly.
static Profile profile(const std::vector<int>& a, std::size_t max_runs=8) {
    Profile p; const std::size_t n=a.size();
    if(n==0){p.whole_monotone=true;p.all_equal=true;return p;}
    if(n==1){p.processed=1;p.runs=1;p.first_run=p.min_run=p.max_run=1;p.whole_monotone=true;p.all_equal=true;return p;}

    std::size_t i=0;
    bool saw_strict=false;
    while(i<n && p.runs<max_runs) {
        const std::size_t begin=i;
        // Find the first unequal edge inside this run; leading equals can
        // belong to either direction without shortening the run.
        std::size_t j=i+1;
        while(j<n && a[j]==a[j-1]) { ++p.equal_edges; ++j; }

        int dir=0;
        if(j<n) {
            dir = a[j] < a[j-1] ? -1 : 1;
            ++p.strict_edges;
            saw_strict=true;
            ++j;
            while(j<n) {
                if(a[j]==a[j-1]) { ++p.equal_edges; ++j; continue; }
                ++p.strict_edges;
                const bool ok = dir>0 ? (a[j-1] < a[j]) : (a[j] < a[j-1]);
                if(!ok) break;
                ++j;
            }
        }
        // If there was no unequal edge to the end, the equal suffix is one run.
        const std::size_t end=j;
        const std::size_t len=end-begin;
        ++p.runs;
        p.run_sum += double(len); p.run_sumsq += double(len)*double(len);
        if(p.runs==1){p.first_run=p.min_run=p.max_run=len;}
        else {p.min_run=std::min(p.min_run,len);p.max_run=std::max(p.max_run,len);}
        if(dir>0) ++p.asc_runs; else if(dir<0) ++p.desc_runs; else ++p.equal_only_runs;

        i=end;
        if(i>=n) break;
    }
    p.processed=i;
    p.exhausted_budget=(p.runs>=max_runs && i<n);
    p.whole_monotone=(p.runs==1 && p.processed==n);
    p.all_equal=(p.whole_monotone && !saw_strict);
    return p;
}

int main(int argc,char**argv){
    std::size_t n=100000; int trials=100; if(argc>1)n=std::stoull(argv[1]); if(argc>2)trials=std::stoi(argv[2]);
    std::cout<<"suite,family,n,trial,processed,processed_frac,runs,first_run,min_run,max_run,mean_run,run_cv,asc_runs,desc_runs,equal_only_runs,equal_edges,strict_edges,exhausted_budget,whole_monotone,all_equal\n";
    auto emit=[&](const std::string&s,const std::string&name){
        for(int t=0;t<trials;++t){std::vector<int> v;if(!make_input(v,s,name,n,t)){std::cerr<<"gen fail "<<s<<" "<<name<<"\n";std::exit(2);}auto p=profile(v);
            std::cout<<s<<','<<name<<','<<n<<','<<t<<','<<p.processed<<','<<std::setprecision(10)<<(double(p.processed)/double(n))<<','<<p.runs<<','<<p.first_run<<','<<p.min_run<<','<<p.max_run<<','<<(p.runs? p.run_sum/double(p.runs):0.0)<<','<<([&](){if(p.runs<2)return 0.0;double m=p.run_sum/double(p.runs);double v=std::max(0.0,p.run_sumsq/double(p.runs)-m*m);return m?std::sqrt(v)/m:0.0;})()<<','<<p.asc_runs<<','<<p.desc_runs<<','<<p.equal_only_runs<<','<<p.equal_edges<<','<<p.strict_edges<<','<<p.exhausted_budget<<','<<p.whole_monotone<<','<<p.all_equal<<'\n';}
    };
    for(auto c:kCanonical) emit("canonical",c.name);
    for(auto const& f:jessesort::bench::ood::families()) emit("ood",f.name);
}
