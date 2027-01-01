#pragma once
#include <cstdint>

namespace GakuStage {
// Only a confirmed output can earn another recovery window. Polling alone
// must never keep an abandoned camera alive.
struct CameraWriteWatchdog {
    using Ms = std::uint64_t;
    Ms deadline{}, lastPoll{};
    bool confirmed{}, grace{};

    void Arm(Ms now) { *this = {now + 3000, now}; }
    void Written(Ms now) { Arm(now); confirmed = true; }
    bool Expired(Ms now) {
        const auto gap = now - lastPoll;
        lastPoll = now;
        if (confirmed && !grace && gap >= 1000 && now + 750 > deadline) {
            deadline = now + 750;
            grace = true;
        }
        return now >= deadline;
    }
};

// Coarse monotonic milliseconds. No allocation, formatting or CPU queries
// on normal frames. Keep the largest segment even on early returns.
struct StallSample {
    using Ms = std::uint64_t;
    Ms previousEnd{}, lastReport{}, start{}, boundary{}, longest{}, outside{};
    const char* phase{};
    void Begin(Ms entry) {
        outside = previousEnd ? entry - previousEnd : 0;
        start = boundary = entry;
        longest = 0;
        phase = "none";
    }
    void Mark(const char* name, Ms now) {
        if (now - boundary > longest) {
            longest = now - boundary;
            phase = name;
        }
        boundary = now;
    }
    bool Finish(Ms now, bool active) {
        Mark("tail", now);
        previousEnd = active ? now : 0;
        if (!active || (outside < 250 && now - start < 250)) return false;
        if (lastReport && now - lastReport < 2000 && outside < 1000 && now - start < 1000)
            return false;
        lastReport = now;
        return true;
    }
};
}
