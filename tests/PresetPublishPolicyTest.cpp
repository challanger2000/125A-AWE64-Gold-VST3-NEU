#include "PresetPublishPolicy.hpp"
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
using awe64::guest::publishedProgram;
int main(){
    unsigned cases=0;
    for(unsigned first=0;first<128;++first){
        for(unsigned current=0;current<128;++current){
            // Valid sorted bank: numbers below first cannot be present.
            for(bool available : {false,true}){
                if((available&&current<first)||(!available&&current==first))continue;
                for(bool manual : {false,true}){
                    const unsigned expected=manual?first:(available?current:first);
                    if(publishedProgram(static_cast<unsigned char>(current),static_cast<unsigned char>(first),available,manual)!=expected)
                        return 1;
                    ++cases;
                }
            }
        }
    }
    if(publishedProgram(28,0,true,true)!=0 || publishedProgram(28,17,true,true)!=17 ||
       publishedProgram(28,17,true,false)!=28 || publishedProgram(28,17,false,false)!=17) return 2;
    std::printf("PRESET_PUBLISH_POLICY_PASS cases=%u plus 4 targeted cases\n",cases);
}
