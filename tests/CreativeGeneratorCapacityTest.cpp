#include "CreativeGeneratorCapacity.hpp"
#include <cstdio>
#include <cstdlib>
using awe64::guest::expandCreativeGeneratorCapacity;
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);std::abort();} } while(false)
int main(){
    for(bool resident : {false,true}){
        const std::size_t n=resident?74708u:40197u;
        const std::size_t guard1=resident?23145u:8225u, guard2=resident?24216u:8492u;
        const std::size_t frame=resident?22845u:7921u;
        const std::size_t displaced=resident?23131u:7942u;
        std::vector<std::uint8_t> v(n,0);
        v[guard1]=v[guard2]=40u;
        auto base=v;
        CHECK(expandCreativeGeneratorCapacity(v,resident));
        CHECK(v.size()==n && v[guard1]==127u && v[guard2]==127u);
        CHECK(v[frame]==0x60u && v[frame+1]==1u);
        CHECK(v[displaced]==0xa0u && v[displaced+1]==0xfeu);
        CHECK(v[0]==0 && v[n-1]==0);
        auto changed=v;
        CHECK(!expandCreativeGeneratorCapacity(v,resident) && v==changed);
        for(auto g:{guard1,guard2}){
            v=base;v[g]=39u;auto invalid=v;
            CHECK(!expandCreativeGeneratorCapacity(v,resident)&&v==invalid);
        }
        v=base;v.pop_back();auto shortImage=v;
        CHECK(!expandCreativeGeneratorCapacity(v,resident)&&v==shortImage);
        v=base;v.push_back(0);auto longImage=v;
        CHECK(!expandCreativeGeneratorCapacity(v,resident)&&v==longImage);
    }
    std::puts("CREATIVE_GENERATOR_CAPACITY_ARITHMETIC_AND_REJECTION_PASS");
}
