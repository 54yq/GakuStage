#pragma once
#include <algorithm>
#include <cmath>

namespace GakuStage {
// Both editions can contain the same backing track. Complementary amplitude
// weights keep a shared waveform at unity throughout the handoff.
template<class Audio>
struct VocalCrossfade {
    Audio outgoing;
    double start{};
    float mix{1.f};
    static constexpr double duration = .60;
    bool Active() const { return outgoing.Ready(); }
    void Clear() {
        if (Active()) {
            outgoing.Volume(0.f);
            outgoing.Reset();
        }
        mix=1.f;
    }
    void Begin(Audio& old, double time) {
        outgoing.Swap(old);
        start=time;
        mix=0.f;
    }
    void Update(Audio& incoming, double time, float volume, bool playing, bool seek) {
        if (Active()) {
            if (!playing || seek || !std::isfinite(time) || time>=start+duration) {
                Clear();
            } else {
                const double t=std::clamp((time-start)/duration,0.,1.);
                mix=std::max(mix,float(t*t*(3.-2.*t)));
                const float next=volume*mix;
                // Reduce the old voice first, even when both are in one audio block.
                outgoing.Volume(volume-next);
                incoming.Volume(next);
                return;
            }
        }
        incoming.Volume(volume);
    }
};
}
