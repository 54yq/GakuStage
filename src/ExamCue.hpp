#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>

namespace GakuStage {
struct ExamCue {
    std::string_view name;
    int introSamples, totalSamples;
    double Length() const { return totalSamples/48000.; }
    double Loop() const { return introSamples/48000.; }
    double Position(double t,bool repeat) const {
        if (!std::isfinite(t) || t<=0) return 0;
        if (t<Length()) return t;
        return repeat ? Loop()+std::fmod(t-Loop(),Length()-Loop()) : Length();
    }
    int Block(double t) const { return t>=Loop() ? 1 : 0; }
    // PlayWithStartTime takes song time. GetTimeMs includes the seek
    // offset relative to the first selected block.
    int SeekMs(double t) const {
        return std::clamp(static_cast<int>(std::lround(t*1000.)),0,totalSamples/48-1);
    }
    double Readback(double start,long long ms) const {
        return (Block(start)?Loop():0.)+ms*.001;
    }
};
inline constexpr ExamCue ExamCues[] = {
#include "ExamMusicCues.inl"
};
inline const ExamCue* FindExamCue(std::string_view name) {
    for (auto& cue:ExamCues) if (cue.name==name) return &cue;
    return nullptr;
}
}
