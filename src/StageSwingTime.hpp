#pragma once
#include "StageActorRuntime.hpp"
#include <optional>

namespace GakuStage {
// A song position is a sample, not a frame counter. Seek, duplicate and
// backward samples must never contribute a large physics step.
class StageSwingTime {
    std::optional<double> lastTime;
    float step{};
public:
    void CastChanged(){ lastTime.reset(); step=0; }
    float Delta(double seconds,bool paused,bool jump) {
        if(!std::isfinite(seconds)){CastChanged();return 0;}
        step=lastTime && !paused && !jump ? StageActorRuntime::Delta(seconds-*lastTime) : 0.f;
        lastTime=seconds;
        return step;
    }
    std::string Report() const {
        return std::string(R"({"source":"stage","delta":)")+std::to_string(step)+"}";
    }
};
}
