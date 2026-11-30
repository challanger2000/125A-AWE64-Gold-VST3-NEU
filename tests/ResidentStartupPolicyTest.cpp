#include "ResidentStartupPolicy.hpp"
#include <cstdio>
using awe64::guest::ResidentStartup;
using awe64::guest::selectResidentStartup;
int main(){
    using S=ResidentStartup;
    // Independently enumerate the required decisions, not the implementation.
    const S expected[4][8]={
        {S::Legacy,S::Invalid,S::Invalid,S::Resident,S::Legacy,S::Legacy,S::Legacy,S::Legacy},
        {S::Legacy,S::Legacy,S::Legacy,S::Legacy,S::Legacy,S::Legacy,S::Legacy,S::Legacy},
        {S::Invalid,S::Invalid,S::Invalid,S::Resident,S::Invalid,S::Invalid,S::Invalid,S::Invalid},
        {S::Invalid,S::Invalid,S::Invalid,S::Invalid,S::Invalid,S::Invalid,S::Invalid,S::Invalid}};
    const char* modes[]={nullptr,"0","1","unexpected"};
    for(unsigned m=0;m<4;++m)for(unsigned n=0;n<8;++n)
        if(selectResidentStartup(modes[m],(n&4)!=0,(n&2)!=0,(n&1)!=0)!=expected[m][n])return 1;
    if(selectResidentStartup("",false,true,true)!=S::Invalid)return 2;
    // Independent boundary oracle: 0/64/128/256 retain their exact old
    // prime; the guard for larger blocks absorbs the observed 209-frame
    // deficit with 111 frames left. No unbounded size arithmetic.
    const std::size_t blocks[]={0,1,64,128,255,256,257,511,512,1024,8192,8193,static_cast<std::size_t>(-1)};
    const std::size_t expectedFrames[]={576,576,576,576,576,576,897,1151,1152,1664,8832,8832,8832};
    for(unsigned i=0;i<sizeof(blocks)/sizeof(blocks[0]);++i)
        if(awe64::guest::legacyPrimeFrames(blocks[i])!=expectedFrames[i])return 3;
    if(awe64::guest::legacyPrimeFrames(512)-832!=320)return 4;
    std::puts("RESIDENT_STARTUP_POLICY_33_CASES_PASS; LEGACY_PRIME_13_BOUNDARIES_PASS");
}
