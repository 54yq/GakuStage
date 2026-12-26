#pragma once
#include "UnityStageRuntime.hpp"
#include "EngineLiveTransport.hpp"
#include "NativeTimelineRuntime.hpp"

namespace GakuStage {
class RoarTimeline {
public:
    static constexpr std::array<std::wstring_view, 8> names{
        L"Light", L"EquipmentController", L"Effect", L"Environment", L"Gobo", L"PropPresentation", L"Monitor", L"Titan"};
    static constexpr unsigned equipmentTrack = 1u << 1;
    static constexpr unsigned goboTrack = 1u << 4;
    static constexpr unsigned nativeLightingTracks = (1u << 0) | equipmentTrack | goboTrack;
    static constexpr unsigned presentationTrack = 1u << 5;
    static constexpr unsigned monitorIndex = 6;
    static constexpr unsigned monitorTrack = 1u << monitorIndex;
    static constexpr unsigned titanTrack = 1u << 7;
    static constexpr unsigned optionalTracks = presentationTrack | monitorTrack | titanTrack;
    static constexpr unsigned allTracks = (1u << names.size()) - 1u;
private:
    NativeTimelineRuntime original;
    std::array<void*, names.size()> handles{};
    std::array<double, names.size()> childDurations{};
    std::vector<void*> audienceDirectors;
    bool engineLive{};
    unsigned masterAudience{};
    static unsigned AudienceBit(std::wstring_view name) {
        return name==L"Mob"?1u:name==L"Crowd"?2u:name==L"AudiencePenlight"?4u:0u;
    }
    bool OwnsAudience(UnityIl2CppBridge& il,void* director) const {
        if (!masterAudience || !director) return false;
        auto* go=il.Invoke(il.mComponentGetGo,director);
        return go && (masterAudience & AudienceBit(LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,go))));
    }
    std::vector<bool> audienceManaged;
    std::array<EngineLiveTransport,names.size()> childTransport{};
    std::vector<EngineLiveTransport> audienceTransport;
    size_t audienceSampled{}, audienceFailed{};
    void* setTime = nullptr;
    void* getTime = nullptr;
    void* evaluate = nullptr;
    void* stop = nullptr;
    void* rebuild = nullptr;
    void* play = nullptr;
    void *pause{}, *resume{}, *setUpdateMode{}, *getUpdateMode{}, *getState{}, *setInitialTime{};
    void *lightingMaster{}, *setMute{};
    void *gobo02Track{}, *getGobo02Muted{}, *setGobo02Muted{};
    bool gobo02OriginallyMuted{}, gobo02Enabled{}, masterGraphDirty{};
    std::array<void*, names.size()> masterControls{};
    unsigned masterMask = ~0u, masterOwnedTracks = 0;
    std::array<double, 3> lightingTimes{-1., -1., -1.};
    bool runEquipmentLifecycle = false;
    bool masterPlaying = false;
    bool lastRequestedPlaying = false;
    bool actorLightRefreshFailed = false;
    unsigned masterCorrectionCount{};
    LiveMasterDrift masterDrift;
    unsigned activeTracks = 0, availableTracks = 0, failedTracks = 0;
    double last = -1;
    double duration = 0;
    std::vector<void*> monitorPlayers;
    void *monitorGetFrame{}, *monitorGetPrepared{}, *monitorObjectAlive{};
    bool monitorPlaying{};

    void BindMonitorVideo(UnityIl2CppBridge& il, void* directorType, int32_t scene) {
        auto* player = il.FindClass("UnityEngine.Video", "VideoPlayer");
        if (!player || !play || !pause || !setInitialTime || !setUpdateMode || !getTime) return;
        auto* object = il.FindClass("UnityEngine", "Object");
        monitorObjectAlive = object ? il.classGetMethod(object, "op_Implicit", 1) : nullptr;
        auto* getClip = il.classGetMethod(player, "get_clip", 0);
        auto* timeline = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
        auto* director = il.gcTarget(handles[6]);
        if (!getClip || !timeline || !director) return;
        auto* getAsset = il.classGetMethod(directorType, "get_playableAsset", 0);
        auto* getBinding = il.classGetMethod(directorType, "GetGenericBinding", 1);
        auto* getCount = il.classGetMethod(timeline, "get_outputTrackCount", 0);
        auto* getOutput = il.classGetMethod(timeline, "GetOutputTrack", 1);
        auto* asset = getAsset ? il.Invoke(getAsset, director) : nullptr;
        if (!asset || !getBinding || !getCount || !getOutput) return;
        std::vector<void*> targets;
        const int count = il.ReadValue<int>(getCount, asset, 0);
        for (int index = 0; index < count; ++index) {
            void* indexArgs[]{&index};
            auto* track = il.Invoke(getOutput, asset, indexArgs);
            if (!track) continue;
            void* bindingArgs[]{track};
            if (auto* target = il.Invoke(getBinding, director, bindingArgs)) targets.push_back(target);
        }
        if (targets.empty()) return;
        bool includeInactive = true;
        void* args[]{il.typeGetObject(il.classGetType(player)), &includeInactive};
        if (!args[0]) return;
        auto* list = il.Invoke(il.mFindObjectsOfType, nullptr, args);
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return;
        auto** players = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        for (uintptr_t i = 0, size = il.arrayLength(list); i < size; ++i) {
            auto* instance = players[i];
            auto* go = instance ? il.Invoke(il.mComponentGetGo, instance) : nullptr;
            if (!go || il.ReadSceneHandle(go) != scene ||
                std::none_of(targets.begin(), targets.end(),
                    [&](void* target) { return target == go || target == instance; }) ||
                !il.Invoke(getClip, instance)) continue;
            if (auto* handle = il.gcNew(instance, false)) monitorPlayers.push_back(handle);
        }
        il.gcFree(pin);
        monitorGetFrame = il.classGetMethod(player, "get_frame", 0);
        monitorGetPrepared = il.classGetMethod(player, "get_isPrepared", 0);
    }

    bool EvaluateMonitor(UnityIl2CppBridge& il, void* director, double time, bool playing, bool seeking) {
        if (!director) return false;
        void* position[]{&time};
        if (playing && !monitorPlaying) {
            // The native video playable needs a running graph instead of repeated Evaluate calls.
            il.Invoke(stop, director);
            int unscaledTime = EngineLiveTransport::playbackClock;
            void* mode[]{&unscaledTime};
            monitorPlaying = il.InvokeSetter(setUpdateMode, director, mode) &&
                il.InvokeSetter(setInitialTime, director, position) &&
                il.InvokeSetter(rebuild, director, nullptr) && il.InvokeSetter(play, director, nullptr);
            return monitorPlaying;
        }
        if (!playing && monitorPlaying) {
            int manual = 3;
            void* mode[]{&manual};
            monitorPlaying = false;
            if (!il.InvokeSetter(pause, director, nullptr) || !il.InvokeSetter(setUpdateMode, director, mode))
                return false;
        }
        const auto clock = il.ReadValue<double>(getTime, director, NAN);
        if (playing && !seeking && std::isfinite(clock) &&
            (std::abs(clock - time) <= .25 || (time >= last &&
                LiveAtHeldEnd(time, clock, childTransport[monitorIndex].holdEnd)))) return true;
        return il.InvokeSetter(setTime, director, position) && il.InvokeSetter(evaluate, director, nullptr);
    }

    void BindGobo02(UnityIl2CppBridge& il, void* director, void* directorClass) {
        auto* timeline = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
        auto* animationTrack = il.FindClass("UnityEngine.Timeline", "AnimationTrack");
        if (!director || !timeline || !animationTrack) return;
        auto* getParent = il.classGetMethod(animationTrack, "get_parent", 0);
        getGobo02Muted = il.classGetMethod(animationTrack, "get_muted", 0);
        setGobo02Muted = il.classGetMethod(animationTrack, "set_muted", 1);
        auto* getCount = il.classGetMethod(timeline, "get_outputTrackCount", 0);
        auto* getOutput = il.classGetMethod(timeline, "GetOutputTrack", 1);
        auto* asset = il.Invoke(il.classGetMethod(directorClass, "get_playableAsset", 0), director);
        if (!asset || !getParent || !getGobo02Muted || !setGobo02Muted || !getCount || !getOutput) return;
        void* match = nullptr;
        const auto name = [&](void* item) {
            return LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, item));
        };
        const auto count = il.ReadValue<int>(getCount, asset);
        if (count < 1 || count > 512) return;
        for (int i = 0; i < count; ++i) {
            void* args[]{&i};
            auto* item = il.Invoke(getOutput, asset, args);
            if (!item || name(item) != L"Animation Track") continue;
            auto* parent = il.Invoke(getParent, item);
            if (!parent || name(parent) != L"Gobo_02") continue;
            if (match) return;
            match = item;
        }
        if (!match) return;
        auto* handle = il.gcNew(match, false);
        if (!handle) return;
        gobo02OriginallyMuted = il.ReadBool(getGobo02Muted, match);
        bool muted = true;
        void* args[]{&muted};
        if (il.InvokeSetter(setGobo02Muted, match, args) && il.ReadBool(getGobo02Muted, match))
            gobo02Track = handle;
        else {
            void* restore[]{&gobo02OriginallyMuted};
            il.InvokeSetter(setGobo02Muted, match, restore);
            il.gcFree(handle);
        }
    }

    bool BindMaster(UnityIl2CppBridge& il, void* director) {
        auto* directorClass = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        auto* timeline = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
        auto* track = il.FindClass("UnityEngine.Timeline", "TrackAsset");
        if (!director || !directorClass || !timeline || !track) return false;
        auto* asset = il.Invoke(il.classGetMethod(directorClass, "get_playableAsset", 0), director);
        auto* count = il.classGetMethod(timeline, "get_rootTrackCount", 0);
        auto* root = il.classGetMethod(timeline, "GetRootTrack", 1);
        auto* getMuted = il.classGetMethod(track, "get_muted", 0);
        setMute = il.FindMethodWithParams(track, "set_muted", 1, "Boolean");
        if (!asset || !count || !root || !setMute) return false;
        bool bpm = false;
        unsigned resolved = 0, audience = 0;
        const int size = std::clamp(il.ReadValue<int>(count, asset), 0, 64);
        for (int i = 0; i < size; ++i) {
            void* args[]{&i};
            auto* item = il.Invoke(root, asset, args);
            if (!item || (original.Active() && getMuted && il.ReadBool(getMuted, item))) continue;
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, item));
            bpm |= name == L"BPM";
            audience |= AudienceBit(name);
            const auto it = std::find(names.begin(), names.end(),
                                      name == L"Other" ? L"PropPresentation" : name);
            if (it == names.end()) continue;
            const size_t index = it - names.begin();
            const unsigned bit = 1u << index;
            if (!((nativeLightingTracks | presentationTrack | (1u<<2) | (1u<<3)) & bit) || masterControls[index]) continue;
            if (auto* handle = il.gcNew(item, false)) {
                masterControls[index] = handle;
                resolved |= bit;
            }
        }
        if (bpm && (resolved & nativeLightingTracks) == nativeLightingTracks &&
            (lightingMaster = il.gcNew(director, false))) {
            masterOwnedTracks = resolved;
            masterAudience = audience;
            return true;
        }
        for (auto& handle : masterControls) {
            if (handle) il.gcFree(handle);
            handle = nullptr;
        }
        return false;
    }

    bool EvaluateMaster(UnityIl2CppBridge& il, double time, unsigned tracks, bool playing, bool seeking) {
        auto* master = il.gcTarget(lightingMaster);
        if (!master) return false;
        const unsigned selected = tracks & masterOwnedTracks;
        const bool nativePlayback = playing && (engineLive ? selected : (selected & presentationTrack)) &&
            setUpdateMode && setInitialTime && pause && resume;
        if (!nativePlayback || seeking || !masterPlaying || masterMask != selected || masterGraphDirty)
            masterDrift = {};
        const bool restart = masterMask != selected || masterGraphDirty;
        if (restart) {
            if (masterMask != ~0u) {
                il.Invoke(stop, master);
                for (size_t i = 0; i < names.size(); ++i)
                    if (masterControls[i] && handles[i]) il.Invoke(stop, il.gcTarget(handles[i]));
            }
            if (setUpdateMode) {
                int updateMode = nativePlayback ? EngineLiveTransport::playbackClock : 3;
                void* mode[]{&updateMode};
                if (!il.InvokeSetter(setUpdateMode, master, mode)) return false;
            }
            for (size_t i = 0; i < names.size(); ++i) {
                if (!masterControls[i]) continue;
                bool muted = (selected & (1u << i)) == 0;
                void* args[]{&muted};
                if (!il.InvokeSetter(setMute, il.gcTarget(masterControls[i]), args)) return false;
            }
            if (selected) {
                // Build and start in the requested clock mode. An existing manual graph in
                // photography can remain idle after a mode write followed by Resume.
                void* initial[]{&time};
                if (setInitialTime && !il.InvokeSetter(setInitialTime, master, initial)) return false;
                if (!il.InvokeSetter(rebuild, master, nullptr) || !il.InvokeSetter(play, master, nullptr)) return false;
            }
            masterMask = selected;
            masterPlaying = nativePlayback;
            masterGraphDirty = false;
        }
        if (!selected) return true;
        // Native video playables distinguish regular playback from explicit Evaluate calls.
        // Preserve Evaluate for paused scrubbing while Unity ticks the running master graph.
        if (nativePlayback) {
            if (restart) return !seeking || il.InvokeSetter(evaluate, master, nullptr);
            if (!masterPlaying) {
                int unscaledGameTime = EngineLiveTransport::playbackClock;
                void* mode[]{&unscaledGameTime};
                void* position[]{&time};
                // Re-evaluate once at the same timestamp after changing clock mode.
                // Skipping this for a realtime movie leaves its decoder paused.
                const bool prepared = EngineLiveTransport::reuseMasterPose && !seeking &&
                    StageStartGate::Matches(last,time) &&
                    StageStartGate::Matches(il.ReadValue<double>(getTime,master,-1.),time);
                // Resume only after actually pausing. A manual graph can already report
                // Playing before it has been registered for automatic updates.
                if (!il.InvokeSetter(pause, master, nullptr) ||
                    !il.InvokeSetter(setUpdateMode, master, mode) ||
                    (!prepared && (!il.InvokeSetter(setTime, master, position) ||
                                   !il.InvokeSetter(evaluate, master, nullptr))) ||
                    !il.InvokeSetter(resume, master, nullptr)) return false;
                masterPlaying = true;
                return true;
            }
            const auto graphTime = il.ReadValue<double>(getTime, master, NAN);
            bool drifted = !std::isfinite(graphTime) || std::abs(graphTime - time) > .25;
            // Setting director.time alone can succeed even when an imported child never evaluates.
            // The presentation child can report a stale position while the CRI mixer updates.
            // Its position is not a clock source for the master graph.
            for (size_t i : {0u, 1u, 4u}) {
                if (drifted || !(selected & (1u << i))) continue;
                const auto childTime = LightingDirectorTime(il, i);
                drifted = LiveChildDrifted(time, childTime, childDurations[i]);
            }
            // The unscaled master can keep a sub-250ms offset after audio catch-up.
            if (masterDrift.Observe(last, time, graphTime, engineLive && !seeking && !drifted &&
                    !restart && EngineLiveTransport::playbackClock == 2))
                drifted = true;
            if (seeking || drifted) {
                void* args[]{&time};
                if (!il.InvokeSetter(setTime, master, args) || !il.InvokeSetter(evaluate, master, nullptr))
                    return false;
                if (!seeking) ++masterCorrectionCount;
            }
            return true;
        }
        if (masterPlaying) {
            int manual = 3;
            void* mode[]{&manual};
            if (!il.InvokeSetter(pause, master, nullptr) || !il.InvokeSetter(setUpdateMode, master, mode)) return false;
            masterPlaying = false;
        }
        void* args[]{&time};
        return il.InvokeSetter(setTime, master, args) && il.InvokeSetter(evaluate, master, nullptr);
    }

public:
    bool PrepareOriginal(UnityIl2CppBridge& il, int32_t scene,
                         const GakuMotion::jsonlite::Value& profile, GakuLogService* log,
                         const std::vector<void*>& dependencies) {
        if (original.Owns(scene)) return true;
        Reset(il);
        return original.Prepare(il, scene, profile, log, dependencies);
    }

    void Reset(UnityIl2CppBridge& il) {
        ResetGraph(il);
        original.Release(il);
    }

private:
    void ResetGraph(UnityIl2CppBridge& il) {
        for (auto& t:childTransport) t.RestoreRate(il);
        for (auto& t:audienceTransport) t.RestoreRate(il);
        pendingEffectTime=-1;
        earlyPresentation=-1;
        if (lightingMaster) {
            il.Invoke(stop, il.gcTarget(lightingMaster));
            il.gcFree(lightingMaster);
            lightingMaster = nullptr;
        }
        for (auto& handle : masterControls) {
            if (handle) il.gcFree(handle);
            handle = nullptr;
        }
        masterMask = ~0u;
        for (auto* player : monitorPlayers) il.gcFree(player);
        monitorPlayers.clear();
        monitorPlaying = false;
        masterPlaying = false;
        actorLightRefreshFailed = false;
        masterOwnedTracks = masterAudience = 0;
        audienceManaged.clear();
        masterCorrectionCount = 0;
        masterDrift = {};
        lightingTimes = {-1., -1., -1.};
        for (auto& handle : handles) {
            if (!handle) continue;
            il.Invoke(stop, il.gcTarget(handle));
            il.gcFree(handle);
            handle = nullptr;
        }
        if (gobo02Track) {
            if (auto* track = il.gcTarget(gobo02Track)) {
                void* args[]{&gobo02OriginallyMuted};
                il.InvokeSetter(setGobo02Muted, track, args);
            }
            il.gcFree(gobo02Track);
            gobo02Track = nullptr;
        }
        gobo02Enabled = masterGraphDirty = false;
        for (void* handle : audienceDirectors) {
            if (!handle) continue;
            il.Invoke(stop, il.gcTarget(handle));
            il.gcFree(handle);
        }
        audienceDirectors.clear();
        engineLive = false;
        childTransport = {};
        audienceTransport.clear();
        audienceSampled = audienceFailed = 0;
        duration = 0;
        childDurations = {};
        activeTracks = availableTracks = failedTracks = 0;
        last = -1;
    }

public:
    size_t MonitorVideoCount() const { return monitorPlayers.size(); }
    bool MonitorPlaying() const { return monitorPlaying; }
    int64_t MonitorVideoFrame(UnityIl2CppBridge& il) const {
        int64_t frame = -1;
        if (!monitorGetFrame || !monitorGetPrepared || !monitorObjectAlive) return frame;
        for (auto* handle : monitorPlayers) {
            auto* player = il.gcTarget(handle);
            void* args[]{player};
            if (player && il.ReadValue<bool>(monitorObjectAlive, nullptr, false, args) &&
                il.ReadBool(monitorGetPrepared, player))
                frame = std::max(frame, il.ReadValue<int64_t>(monitorGetFrame, player, -1));
        }
        return frame;
    }

    bool NativeLightingClock() const { return lightingMaster != nullptr; }
    bool ActorLightsEnabled() const { return engineLive && masterPlaying && (activeTracks & 1u); }
    bool ActorLightRefreshFailed() const { return actorLightRefreshFailed; }
    unsigned MasterCorrections() const { return masterCorrectionCount; }
    bool AtStageStart(UnityIl2CppBridge& il,double target) const {
        if (!engineLive || !activeTracks) return true;
        if (lightingMaster && (activeTracks & masterOwnedTracks) &&
            (masterPlaying || !StageStartGate::Matches(MasterTime(il),target))) return false;
        for (size_t i=0;i<handles.size();++i) {
            if (!(activeTracks & (1u<<i)) || !handles[i] || !childTransport[i].started ||
                (masterOwnedTracks & (1u<<i))) continue;
            auto* child=il.gcTarget(handles[i]);
            if (!child || childTransport[i].running ||
                !StageStartGate::Matches(il.ReadValue<double>(getTime,child,-1.),target)) return false;
        }
        return true;
    }
    double MasterTime(UnityIl2CppBridge& il) const {
        return lightingMaster ? il.ReadValue<double>(getTime, il.gcTarget(lightingMaster), -1.) : -1.;
    }
    int MasterClockMode(UnityIl2CppBridge& il) const {
        return lightingMaster ? il.ReadValue<int>(getUpdateMode, il.gcTarget(lightingMaster), -1) : -1;
    }
    int MasterPlayState(UnityIl2CppBridge& il) const {
        return lightingMaster ? il.ReadValue<int>(getState, il.gcTarget(lightingMaster), -1) : -1;
    }
    double LightingDirectorTime(UnityIl2CppBridge& il, size_t index) const {
        if (!getTime || !lightingMaster || index >= handles.size() || !masterControls[index] ||
            !handles[index] || !(masterMask & (1u << index))) return -1.;
        const auto time = il.ReadValue<double>(getTime, il.gcTarget(handles[index]), -1.);
        return std::isfinite(time) ? time : -1.;
    }
    const auto& LightingTimes() const { return lightingTimes; }
    double Duration() const { return duration; }
    unsigned AvailableTracks() const { return availableTracks; }
    unsigned FailedTracks() const { return failedTracks; }
    bool Gobo02TrackAvailable() const { return gobo02Track != nullptr; }
    bool Gobo02TrackEnabled() const { return gobo02Enabled; }
    bool SetGobo02TrackEnabled(UnityIl2CppBridge& il, bool enabled) {
        auto* track = gobo02Track ? il.gcTarget(gobo02Track) : nullptr;
        if (!track) return false;
        if (enabled == gobo02Enabled) return true;
        bool muted = !enabled;
        void* args[]{&muted};
        if (!il.InvokeSetter(setGobo02Muted, track, args) || il.ReadBool(getGobo02Muted, track) != muted)
            return false;
        gobo02Enabled = enabled;
        if (lightingMaster && (masterOwnedTracks & goboTrack)) masterGraphDirty = true;
        else activeTracks &= ~goboTrack;
        last = -1;
        return true;
    }
    unsigned MasterTracks() const { return masterOwnedTracks; }
    unsigned MasterAudience() const { return masterAudience; }
    size_t AudienceDirectors() const { return audienceDirectors.size(); }
    size_t AudienceSampled() const { return audienceSampled; }
    size_t AudienceFailed() const { return audienceFailed; }

    // Sample the standalone presentation director before the actor graph.
    // Master-driven graphs retain their native clock and ownership.
    double earlyPresentation = -1;
    double pendingEffectTime = -1;
    bool FinishCameraEffects(UnityIl2CppBridge& il) {
        double time=std::exchange(pendingEffectTime,-1.);
        if(time<0.) return true;
        auto* director=handles[2]?il.gcTarget(handles[2]):nullptr;
        void* args[]{&time};
        if(director && il.InvokeSetter(setTime,director,args) && il.InvokeSetter(evaluate,director,nullptr))
            return true;
        last=-1;
        return false;
    }
    // Borrow only the presentation director. Its caller restores the requested
    // time before rendering. Never seek the master, camera or audio here.
    void* WindPresentation(UnityIl2CppBridge& il) const {
        return handles[5] ? il.gcTarget(handles[5]) : nullptr;
    }
    bool SampleWindTrack(UnityIl2CppBridge& il, double time, unsigned tracks, bool playing, bool seeking) {
        earlyPresentation=-1;
        if (!handles[5] || duration<=0 || !std::isfinite(time)) return false;
        time=std::clamp(time,0.,duration);
        if (masterOwnedTracks & presentationTrack) {
            // A paused seek settles the character only once. Advance its
            // volume tracks before that step, not on the following frame.
            // Continuous playback remains owned by the Unity clock.
            if (!seeking && !masterGraphDirty && (tracks & availableTracks)==activeTracks &&
                playing==lastRequestedPlaying && (playing || last==time)) return true;
            if(!lightingMaster || !EvaluateMaster(il,time,tracks & availableTracks,playing,seeking)) return false;
            earlyPresentation=time;
            return true;
        }
        if (engineLive) {
            auto* director=il.gcTarget(handles[5]);
            const bool jump=seeking || !childTransport[5].started;
            if (!childTransport[5].Control(il,director,time,!playing,seeking)) return false;
            if (jump && playing) {
                void* stamp[]{&time};
                if (!il.InvokeSetter(setTime,director,stamp) || !il.InvokeSetter(evaluate,director,nullptr)) return false;
            }
            earlyPresentation=time;
            return true;
        }
        const bool running=(activeTracks & presentationTrack)!=0;
        if (running && !seeking && last==time) return true;
        auto* director=il.gcTarget(handles[5]);
        if(!director || (!running && !il.InvokeSetter(rebuild,director,nullptr))) return false;
        void* args[]{&time};
        if(!il.InvokeSetter(setTime,director,args) || !il.InvokeSetter(evaluate,director,nullptr)) return false;
        earlyPresentation=time;
        return true;
    }

    bool Seek(UnityIl2CppBridge& il, double time, unsigned tracks = allTracks, bool playing = false,
              bool seeking = false, bool actorLightPoseChanged = false, bool afterCamera = false) {
        if (duration <= 0 || !std::isfinite(time)) return false;
        tracks &= availableTracks;
        const auto early=std::exchange(earlyPresentation,-1.);
        time = std::clamp(time, 0.0, duration);
        if (time == last && tracks == activeTracks && !seeking && playing == lastRequestedPlaying &&
            masterPlaying == (playing && (tracks & masterOwnedTracks & (engineLive ? ~0u : presentationTrack)) &&
                setUpdateMode && setInitialTime && pause && resume)) {
            if (actorLightPoseChanged && !playing && (tracks & 1u) && handles[0]) {
                auto* light = il.gcTarget(handles[0]);
                actorLightRefreshFailed = !light || !il.InvokeSetter(evaluate, light, nullptr);
            }
            return true;
        }
        if (lightingMaster) {
            if (early!=time || !(masterOwnedTracks & presentationTrack)) {
                if (!EvaluateMaster(il, time, tracks, playing, seeking)) return false;
            } else if (actorLightPoseChanged && (tracks & 1u) && handles[0]) {
                // The actor anchors only become final after the physics pass.
                auto* light=il.gcTarget(handles[0]);
                actorLightRefreshFailed=!light || !il.InvokeSetter(evaluate,light,nullptr);
            }
            lightingTimes = {LightingDirectorTime(il, 0), LightingDirectorTime(il, 1), LightingDirectorTime(il, 4)};
        }
        for (size_t i = 0; i < handles.size(); ++i) {
            if (!handles[i]) continue;
            auto* director = il.gcTarget(handles[i]);
            const unsigned bit = 1u << i;
            if (lightingMaster && (bit & masterOwnedTracks)) continue;
            if (!(tracks & bit)) {
                if (activeTracks & bit) il.Invoke(stop, director);
                childTransport[i].RestoreRate(il);
                childTransport[i].Stopped();
                if (bit == monitorTrack) monitorPlaying = false;
                continue;
            }
            if (engineLive && bit==presentationTrack && early==time) continue;
            if (engineLive && !(bit == monitorTrack && !monitorPlayers.empty())) {
                // Prepared children outside MasterTimeline (including Wind on
                // PropPresentation) still have their original PlayableAssets.
                if (!childTransport[i].Control(il,director,time,!playing,seeking)) {
                    failedTracks |= bit;
                    return false;
                }
                continue;
            }
            void* args[]{&time};
            const bool ready = (bit==presentationTrack && early==time) || (activeTracks & bit) ||
                (il.InvokeSetter(rebuild, director, nullptr) &&
                 (!runEquipmentLifecycle || bit != equipmentTrack || il.InvokeSetter(play, director, nullptr)));
            // Keep one evaluation per sample. World-space particles must be
            // emitted after the overlay has followed the new camera on seeks.
            if(i==2 && ready && afterCamera) { pendingEffectTime=time; continue; }
            if(bit==presentationTrack && early==time && ready) continue;
            const bool videoMonitor = bit == monitorTrack && !monitorPlayers.empty();
            if (ready && (videoMonitor ? EvaluateMonitor(il, director, time, playing, seeking)
                                      : il.InvokeSetter(setTime, director, args) &&
                                        il.InvokeSetter(evaluate, director, nullptr))) continue;
            if (videoMonitor) monitorPlaying = false;
            if (!(bit & optionalTracks)) return false;
            il.Invoke(stop, director);
            il.gcFree(handles[i]);
            handles[i] = nullptr;
            failedTracks |= bit;
            availableTracks &= ~bit;
            tracks &= ~bit;
        }
        audienceSampled = audienceFailed = 0;
        for (size_t index = 0; index < audienceDirectors.size(); ++index) {
            auto* handle = audienceDirectors[index];
            auto* director = handle ? il.gcTarget(handle) : nullptr;
            if (audienceManaged[index]) {
                if (director && masterMask) ++audienceSampled;
                else ++audienceFailed;
                continue;
            }
            if (engineLive) {
                if (audienceTransport[index].Control(il,director,time,!playing,seeking)) ++audienceSampled;
                else ++audienceFailed;
                continue;
            }
            void* args[]{&time};
            if (director && il.InvokeSetter(setTime, director, args) && il.InvokeSetter(evaluate, director, nullptr))
                ++audienceSampled;
            else
                ++audienceFailed;
        }
        activeTracks = tracks;
        last = time;
        lastRequestedPlaying = playing;
        return true;
    }

    bool Bind(UnityIl2CppBridge& il, int32_t scene, unsigned tracks, bool receiverBound = false,
              bool wantsLightingMaster = false, bool muteGobo02OnMount = false, bool nativeLive = false) {
        // PrepareOriginal already retired the previous graph and acquired this
        // scene's controls. Do not release them again before the first Seek.
        if (original.Owns(scene)) ResetGraph(il);
        else Reset(il);
        auto* type = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        if (!type || !il.mObjectGetName) return false;
        auto* getDuration = il.classGetMethod(type, "get_duration", 0);
        auto* wrapMode = il.classGetMethod(type, "get_extrapolationMode", 0);
        auto holdsEnd = [&](void* director) {
            return nativeLive && wrapMode && il.ReadValue<int>(wrapMode, director, -1) == 0;
        };
        rebuild = il.classGetMethod(type, "RebuildGraph", 0);
        play = il.classGetMethod(type, "Play", 0);
        pause = il.classGetMethod(type, "Pause", 0);
        resume = il.classGetMethod(type, "Resume", 0);
        setInitialTime = il.classGetMethod(type, "set_initialTime", 1);
        setUpdateMode = il.classGetMethod(type, "set_timeUpdateMode", 1);
        getUpdateMode = il.classGetMethod(type, "get_timeUpdateMode", 0);
        getState = il.classGetMethod(type, "get_state", 0);
        engineLive = nativeLive;
        if (engineLive) {
            EngineLiveTransport transport;
            if (!transport.Resolve(il,type)) return false;
            transport.ResolveRate(il,type);
            childTransport.fill(transport);
        }
        runEquipmentLifecycle = !engineLive && receiverBound && play && getUpdateMode;
        auto* getEnabled = il.classGetMethod(type, "get_enabled", 0);
        setTime = il.classGetMethod(type, "set_time", 1);
        getTime = il.classGetMethod(type, "get_time", 0);
        evaluate = il.classGetMethod(type, "Evaluate", 0);
        stop = il.classGetMethod(type, "Stop", 0);
        if (!getDuration || !getEnabled || !rebuild || !setTime || !evaluate || !stop) return false;
        bool includeInactive = true;
        void* args[]{il.typeGetObject(il.classGetType(type)), &includeInactive};
        if (!args[0]) return false;
        auto* array = il.Invoke(il.mFindObjectsOfType, nullptr, args);
        void* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return false;
        auto** directors = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            auto* director = directors[i];
            auto* go = director ? il.Invoke(il.mComponentGetGo, director) : nullptr;
            if (!go || il.ReadSceneHandle(go) != scene || !il.ReadBool(getEnabled, director)) continue;
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go));
            if (wantsLightingMaster && name == L"MasterTimeline") {
                if (!lightingMaster && play && (engineLive || il.ReadValue<int>(getUpdateMode, director, -1) == 3))
                    BindMaster(il, director);
                continue;
            }
            if (name == L"AudiencePenlight" || name == L"Crowd" || name == L"Mob") {
                if (auto* h = il.gcNew(director, false)) audienceDirectors.push_back(h);
                continue;
            }
            const auto match = std::find(names.begin(), names.end(),
                original.Owns(scene) && name == L"Other" ? L"PropPresentation" : name);
            if (match == names.end()) continue;
            auto& handle = handles[match - names.begin()];
            if (!handle) handle = il.gcNew(director, false);
        }
        il.gcFree(pin);
        constexpr size_t goboIndex = 4;
        if (muteGobo02OnMount && handles[goboIndex]) BindGobo02(il, il.gcTarget(handles[goboIndex]), type);
        for (size_t index = 0; index < handles.size(); ++index) {
            auto& handle = handles[index];
            if (!handle) continue;
            auto* director = il.gcTarget(handle);
            const bool controlled = lightingMaster && (masterOwnedTracks & (1u << index));
            const bool rebuilt = director && (controlled || il.InvokeSetter(rebuild, director, nullptr));
            if (!controlled && runEquipmentLifecycle && (1u << index) == equipmentTrack)
                runEquipmentLifecycle = rebuilt && il.ReadValue<int>(getUpdateMode, director, -1) == 3 &&
                    il.InvokeSetter(play, director, nullptr);
            const double end = rebuilt ? il.ReadValue<double>(getDuration, director) : 0.0;
            if (!std::isfinite(end) || end <= 0.0) {
                failedTracks |= (1u << index) & optionalTracks;
                if (rebuilt) il.Invoke(stop, director);
                il.gcFree(handle);
                handle = nullptr;
                continue;
            }
            availableTracks |= 1u << index;
            childDurations[index] = end;
            if (!controlled && holdsEnd(director)) childTransport[index].holdEnd = end;
            duration = std::max(duration, end);
        }
        for (auto it = audienceDirectors.begin(); it != audienceDirectors.end();) {
            auto* director = il.gcTarget(*it);
            const bool managed=OwnsAudience(il,director);
            if (!director || (!managed && !il.InvokeSetter(rebuild, director, nullptr))) {
                il.gcFree(*it);
                it = audienceDirectors.erase(it);
            } else {
                audienceManaged.push_back(managed);
                if (engineLive) {
                    // Copy the resolved API, never the light director's endpoint.
                    audienceTransport.push_back(childTransport[0]);
                    audienceTransport.back().holdEnd = !managed && holdsEnd(director)
                        ? il.ReadValue<double>(getDuration, director, 0.) : 0.;
                }
                ++it;
            }
        }
        if (availableTracks & monitorTrack) BindMonitorVideo(il, type, scene);
        activeTracks = availableTracks;
        if (Seek(il, 0, tracks)) return true;
        // Actor/camera playback may still be valid without a lighting graph.
        // Keep the lease until that scene actually retires.
        ResetGraph(il);
        return false;
    }
};
}
