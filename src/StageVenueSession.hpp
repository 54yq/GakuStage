#pragma once
#include <string_view>
#include <array>
#include <cmath>

namespace GakuStage {

// One photography session owns its actors and controls. Only the background
// may be retired. A new session must never inherit an older restore request.
struct StageVenueSession {
    enum class Phase { Idle, Removing, Vacant, Environment, Live, Restoring, Broken };
    Phase phase{Phase::Idle};
    int owner{}, room{};
    bool wasActive{};
    int environment{};
    struct ProbeState {
        int count{-1}, cellsBefore{-1}, cellsAfter{-1};
        bool rebuilt{};
        const char* Status() const {
            if (!count) return "venue_empty";
            return rebuilt ? "venue_rebuilt" : "venue_unavailable";
        }
    } probes;
    static bool AcceptVisibility(bool independent, bool layers, bool known, bool hits) {
        // At this point the Live camera is not bound yet.
        return layers && (independent || !known || hits);
    }

    // One-shot restore before the native controller resumes. Never clamp later movement.
    static bool RestoreObserverPosition(const std::array<float,3>& saved, const std::array<float,3>& now) {
        bool changed=false;
        for (int i=0;i<3;++i) {
            if (!std::isfinite(saved[i]) || !std::isfinite(now[i])) return false;
            changed |= std::abs(saved[i]-now[i]) > .001f;
        }
        return changed;
    }

    static bool EnvironmentName(std::wstring_view name) {
        return name.starts_with(L"env_3d_") && name.size() > 7 &&
            name.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
                std::wstring_view::npos;
    }

    static bool MatchesRoomPath(std::wstring_view name, std::wstring_view path) {
        if (!EnvironmentName(name)) return false;
        const auto slash = path.find_last_of(L"/\\");
        if (slash != std::wstring_view::npos) path.remove_prefix(slash + 1);
        if (path.ends_with(L".unity")) path.remove_suffix(6);
        return path == name;
    }

    bool OwnsTransition() const { return phase != Phase::Idle; }
    bool SameOwner(int current) const { return current && current == owner; }
    bool AllowsVacancy(int current) const {
        return SameOwner(current) && (phase == Phase::Removing || phase == Phase::Vacant ||
            phase == Phase::Environment || phase == Phase::Live || phase == Phase::Restoring);
    }

    // Call this only after the Live bundle and its single scene path are ready.
    template<class Host>
    bool Begin(Host& host, std::wstring_view target, int session, int background, bool external = false) {
        // External scene names come from the selected bundle, never from the room restore path.
        const bool valid = external ? !target.empty() && target != L"Photography" &&
            target.find_first_of(L"/\\:") == std::wstring_view::npos : EnvironmentName(target);
        if (OwnsTransition() || !valid || !session || !background ||
            session == background || !host.Safe(session, background)) return false;
        const bool active = host.Active() == background;
        if (active && !host.Activate(session)) return false;
        if (!host.PauseObserver(session) || !host.Remove(background)) {
            host.ResumeObserver();
            if (active) host.Activate(background);
            return false;
        }
        owner = session;
        room = background;
        wasActive = active;
        phase = Phase::Removing;
        return true;
    }

    template<class Host>
    void Finish(Host& host) {
        host.ResumeObserver();
        *this = {};
    }

    // The runner waits for Unity's asynchronous operation before advancing.
    template<class Host>
    bool Removed(Host& host) {
        if (phase != Phase::Removing) return false;
        if (!SameOwner(host.Owner())) { Finish(host); return false; }
        if (host.Loaded(room)) {
            if (wasActive) host.Activate(room);
            Finish(host);
            return false; // A completed unload operation is not proof that the room is gone.
        }
        phase = Phase::Vacant;
        return host.OnlyEnvironment(0);
    }

    template<class Host>
    bool Commit(Host& host, int venue) {
        if (phase != Phase::Vacant || !SameOwner(host.Owner()) || !venue ||
            venue == owner || !host.OnlyEnvironment(venue) || !host.Activate(venue)) return false;
        phase = Phase::Environment;
        environment = venue;
        // The original room has been unloaded. Refresh Unity's combined probes,
        // never install the old room's probe object over the active venue.
        probes = host.RefreshProbes(venue);
        return true;
    }

    // A venue can exist without a performance. When the manifest declares
    // tracks, do not report Live readiness after just one successful binding.
    struct Bindings {
        bool stageTracks{}, actor{}, camera{}, needsActor{}, needsCamera{};
        bool Ready() const {
            return (stageTracks || actor || camera) && (!needsActor || actor) && (!needsCamera || camera);
        }
    };
    bool BindPerformance(int currentOwner, int stage, int timeline, Bindings bindings) {
        if (phase != Phase::Environment || !SameOwner(currentOwner) || !stage || stage != environment ||
            !timeline || timeline == stage || timeline == owner || !bindings.Ready()) return false;
        phase = Phase::Live;
        return true;
    }

    enum class Result { Done, Wait, Failed };
    template<class Host>
    Result Restore(Host& host) {
        if (!OwnsTransition()) return Result::Done;
        if (!SameOwner(host.Owner())) { Finish(host); return Result::Done; }
        // Never unload or replace a newer environment selected by the game.
        if (!host.OnlyEnvironment(0)) {
            const int restored = host.Room();
            if (!restored || !host.OnlyEnvironment(restored)) { Finish(host); return Result::Done; }
            // A Unity scene alone does not prove that the game's loader owns it.
            if ((phase==Phase::Restoring && !host.RestoredByOwner(restored)) ||
                (wasActive && !host.Activate(restored))) {
                host.ResumeObserver();
                phase = Phase::Broken;
                return Result::Failed;
            }
            if (phase == Phase::Restoring && !host.RoomReady(restored)) return Result::Wait;
            if (phase == Phase::Restoring) host.RefreshProbes(restored);
            Finish(host);
            return Result::Done;
        }
        if (phase == Phase::Restoring || phase == Phase::Broken || !host.Reload()) {
            host.ResumeObserver();
            phase = Phase::Broken;
            return Result::Failed;
        }
        phase = Phase::Restoring;
        return Result::Wait;
    }
};
} // namespace GakuStage

