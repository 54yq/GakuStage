#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace GakuStage::external {
// Shared across all actor tracks. Only legacy manual steps need frequency compensation.
struct StageWindClock {
    using Sample=std::array<float,17>;
    struct Span { double start,end; };
    template<class Ranges>
    static bool Active(const Ranges& ranges,double t) {
        return std::any_of(ranges.begin(),ranges.end(),[&](const Span& x){
            return x.start<=t && t<x.end;
        });
    }
    static bool Align(Sample& sample, float endTime, double songTime) {
        if(!std::isfinite(endTime) || endTime<=0 || !std::isfinite(songTime) || songTime<0) return false;
        Sample result=sample;
        for(int i:{7,9,13,16}) {
            result[i]=static_cast<float>(double(sample[i])*songTime/endTime);
            if(!std::isfinite(result[i])) return false;
        }
        sample=result;
        return true;
    }
    static double StepTime(double seconds,int remaining,float delta) {
        return std::max(0.,seconds-double(remaining)*delta);
    }
};
}
