#pragma once
#include <array>
#include <cmath>

namespace GakuStage {
struct ShotPhysicsSample {
    std::array<float,2> values{};
    unsigned mask{};
};
struct ShotPhysicsLease {
    std::array<float,2> base{}, last{};
    unsigned owned{};
    bool Plan(std::array<float,2>& values,const ShotPhysicsSample& shot) {
        bool changed=false;
        for(unsigned i=0;i<values.size();++i){
            const unsigned bit=1u<<i;
            const float current=values[i];
            if(!std::isfinite(current)){owned&=~bit;continue;}
            if((owned&bit) && current!=last[i]) owned&=~bit;
            if((shot.mask&bit) && std::isfinite(shot.values[i])){
                const float target=shot.values[i];
                if(current==target) continue;
                if(!(owned&bit)) base[i]=current;
                last[i]=target;owned|=bit;values[i]=target;changed=true;
            }else if(owned&bit){
                values[i]=base[i];owned&=~bit;changed=true;
            }
        }
        return changed;
    }
};
}
