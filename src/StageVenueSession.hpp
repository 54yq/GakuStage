#pragma once
#include <string_view>

namespace GakuStage {

// One photography session owns its actors and controls. Only the background
// may be retired. A new session must never inherit an older restore request.
struct StageVenueSession {
    enum class Phase { Overlay, Removing, Vacant, Live, Restoring, Broken };
    Phase phase{Phase::Overlay};
    int owner{}, room{};
    bool wasActive{};
    static constexpr auto roomName = L"env_3d_adv_danceroom-00-00-night";
    static constexpr auto liveName = L"env_3d_live_unit002-00-night";

    bool OwnsTransition() const { return phase != Phase::Overlay; }
    bool SameOwner(int current) const { return current && current == owner; }
    bool AllowsVacancy(int current) const {
        return SameOwner(current) && (phase == Phase::Removing || phase == Phase::Vacant ||
            phase == Phase::Live || phase == Phase::Restoring);
    }

    // Call this only after the Live bundle and its single scene path are ready.
    template<class Host>
    bool Begin(Host& host, std::wstring_view target, int session, int background) {
        if (OwnsTransition() || target != liveName || !session || !background ||
            session == background || !host.Safe(session, background)) return false;
        const bool active = host.Active() == background;
        if (active && !host.Activate(session)) return false;
        if (!host.Remove(background)) {
            if (active) host.Activate(background);
            return false;
        }
        owner = session;
        room = background;
        wasActive = active;
        phase = Phase::Removing;
        return true;
    }

    // The runner waits for Unity's asynchronous operation before advancing.
    template<class Host>
    bool Removed(Host& host) {
        if (phase != Phase::Removing) return false;
        if (!SameOwner(host.Owner())) { *this = {}; return false; }
        if (host.Loaded(room)) {
            if (wasActive) host.Activate(room);
            *this = {};
            return true; // unchanged room, use the normal overlay
        }
        phase = Phase::Vacant;
        return host.OnlyEnvironment(0);
    }

    template<class Host>
    bool Commit(Host& host, int venue) {
        if (phase != Phase::Vacant || !SameOwner(host.Owner()) || !venue ||
            venue == owner || !host.OnlyEnvironment(venue) || !host.Activate(venue)) return false;
        phase = Phase::Live;
        return true;
    }

    enum class Result { Done, Wait, Failed };
    template<class Host>
    Result Restore(Host& host) {
        if (!OwnsTransition()) return Result::Done;
        if (!SameOwner(host.Owner())) { *this = {}; return Result::Done; }
        // Never unload or replace a newer environment selected by the game.
        if (!host.OnlyEnvironment(0)) {
            const int restored = host.Room();
            if (!restored || !host.OnlyEnvironment(restored)) { *this = {}; return Result::Done; }
            if (wasActive && !host.Activate(restored)) {
                phase = Phase::Broken;
                return Result::Failed;
            }
            *this = {};
            return Result::Done;
        }
        if (phase == Phase::Restoring || phase == Phase::Broken || !host.Reload()) {
            phase = Phase::Broken;
            return Result::Failed;
        }
        phase = Phase::Restoring;
        return Result::Wait;
    }
};
} // namespace GakuStage

