#pragma once
#include "UnityStageRuntime.hpp"
#include "NativeLiveOverride.hpp"

namespace GakuStage {

// Only the additive Live scene is leased. No serialized object, game file or
// profile is rewritten. The transport owns the time on the same live graphs.
class NativeTimelineRuntime {
    struct Change {
        void* target;
        void* setter;
        int previous;
        bool isBool;
    };
    std::vector<Change> changes;
    NativeLiveOverride adjustment;
    unsigned appearanceTracks{};
    int32_t owner{};
    void *getEnabled{}, *setEnabled{}, *getMuted{}, *setMuted{};
    void *getAsset{}, *getRoots{}, *getRoot{};

    static std::wstring Name(UnityIl2CppBridge& il, void* value) {
        return LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, value));
    }

    template<class T>
    bool Apply(UnityIl2CppBridge& il, void* target, void* get, void* set, T value, bool retain = false) {
        if (!target || !get || !set) return false;
        auto* boxed = il.Invoke(get, target);
        auto* raw = boxed ? il.objectUnbox(boxed) : nullptr;
        if (!raw) return false;
        T before{};
        std::memcpy(&before, raw, sizeof(T));
        if (before == value && !retain) return true;
        auto* handle = il.gcNew(target, false);
        if (!handle) return false;
        changes.push_back({handle, set, static_cast<int>(before), sizeof(T) == sizeof(bool)});
        if (before == value) return true;
        void* args[]{&value};
        return il.InvokeSetter(set, target, args) &&
               il.ReadValue<T>(get, target, static_cast<T>(!value)) == value;
    }

    template<class Callback>
    static bool Visit(UnityIl2CppBridge& il, int32_t scene, void* type, Callback visit) {
        bool all = true;
        void* args[]{il.typeGetObject(il.classGetType(type)), &all};
        auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return false;
        bool ok = true;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(list); ok && i < count; ++i) {
            auto* component = items[i];
            auto* go = component ? il.Invoke(il.mComponentGetGo, component) : nullptr;
            if (go && il.ReadSceneHandle(go) == scene)
                ok = visit(component, go);
        }
        il.gcFree(pin);
        return ok;
    }

    // Other/Actor is a mixed group. Its virtual Animators animate both
    // _color and _outlineColor. Muting the group freezes the serialized tint.
    // Leave the native curves on the presentation clock, with their own mute
    // flags. Stage still owns prop branches and explicit sweat overrides.
    bool AppearanceGroup(UnityIl2CppBridge& il, void* director, void* group, int scene) {
        if (!il.objectGetClass || il.ReadBool(getMuted,group)) return false;
        auto* animation = il.FindClass("UnityEngine.Timeline","AnimationTrack");
        auto* animator = il.FindClass("UnityEngine","Animator");
        auto* actor = il.FindClass("Campus.Common","CampusVirtualActorController");
        auto* goType = il.FindClass("UnityEngine","GameObject");
        auto* component = il.FindMethodWithParams(goType,"GetComponent",1,"System.Type");
        auto* binding = il.classGetMethod(il.objectGetClass(director),"GetGenericBinding",1);
        if (!animation || !animator || !actor || !component || !binding) return false;
        std::vector<void*> others;
        unsigned matched = 0;
        const bool complete = adjustment.VisitChildren(il,group,[&](void* track) {
            void* args[]{track};
            auto* target = il.objectGetClass(track)==animation ? il.Invoke(binding,director,args) : nullptr;
            auto* go = target && il.objectGetClass(target)==animator ? il.Invoke(il.mComponentGetGo,target) : nullptr;
            void* type[]{il.typeGetObject(il.classGetType(actor))};
            if (go && il.ReadSceneHandle(go)==scene && type[0] && il.Invoke(component,go,type))
                ++matched;
            else others.push_back(track);
            return true;
        });
        if (!complete || !matched) return false;
        for (auto* track : others)
            if (!Apply(il,track,getMuted,setMuted,true)) return false;
        appearanceTracks += matched;
        return true;
    }

    bool AssignTracks(UnityIl2CppBridge& il, void* director, bool master, int scene) {
        auto* asset = il.Invoke(getAsset, director);
        const auto count = asset ? il.ReadValue<int>(getRoots, asset, -1) : -1;
        if (count < 0 || count > 512) return false;
        for (int i = 0; i < count; ++i) {
            void* args[]{&i};
            auto* track = il.Invoke(getRoot, asset, args);
            if (!track) return false;
            const auto name = Name(il, track);
            if (SeparateTrack(master, name)) {
                if (!master && AppearanceGroup(il,director,track,scene)) continue;
                if (!Apply(il, track, getMuted, setMuted, true)) return false;
            } else if (master && Switchable(name)) {
                // The lighting and presentation toggles can also change this
                // flag later. Remember the authored value even at first load.
                bool muted = il.ReadBool(getMuted, track);
                if (!Apply(il, track, getMuted, setMuted, muted, true)) return false;
            }
        }
        return true;
    }

public:
    static constexpr bool SeparateTrack(bool master, std::wstring_view name) {
        // Actor and camera run on the native, independently seekable Stage
        // transports. Other/Actor is separated child by child when possible.
        return name == L"Actor" || (master && (name == L"Camera" || name == L"Audio" ||
            name == L"Subtitle" || name == L"Monitor" || name == L"Titan"));
    }
    static constexpr bool Switchable(std::wstring_view name) {
        return name == L"Light" || name == L"EquipmentController" || name == L"Gobo" ||
               name == L"Other" || name == L"PropPresentation" || name == L"Effect" ||
               name == L"Environment";
    }
    static constexpr bool Presentation(std::wstring_view name) {
        return name == L"Other" || name == L"PropPresentation";
    }
    static constexpr bool ManagedDirector(std::wstring_view name) {
        return name == L"MasterTimeline" || SeparateTrack(true, name) || Switchable(name) ||
               name == L"Mob" || name == L"Crowd" || name == L"AudiencePenlight";
    }
    bool Owns(int32_t scene) const { return scene && owner == scene; }
    bool Active() const { return owner != 0; }

    void Release(UnityIl2CppBridge& il) {
        adjustment.Release(il);
        for (auto it = changes.rbegin(); it != changes.rend(); ++it) {
            if (auto* target = il.gcTarget(it->target)) {
                bool enabled = it->previous != 0;
                void* args[]{it->isBool ? static_cast<void*>(&enabled) : static_cast<void*>(&it->previous)};
                il.InvokeSetter(it->setter, target, args);
            }
            il.gcFree(it->target);
        }
        changes.clear();
        owner = 0;
        appearanceTracks = 0;
    }

    bool Prepare(UnityIl2CppBridge& il, int32_t scene, const GakuMotion::jsonlite::Value& profile,
                 GakuLogService* log, const std::vector<void*>& dependencies = {}) {
        Release(il);
        auto* director = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        auto* behaviour = il.FindClass("UnityEngine", "Behaviour");
        auto* timeline = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
        auto* track = il.FindClass("UnityEngine.Timeline", "TrackAsset");
        if (!scene || !director || !behaviour || !timeline || !track || !il.mFindObjectsOfType ||
            !il.mObjectGetName || !il.gcNew || !il.gcFree || !il.gcTarget || !il.objectUnbox) return false;
        getEnabled = il.classGetMethod(behaviour, "get_enabled", 0);
        setEnabled = il.classGetMethod(behaviour, "set_enabled", 1);
        getMuted = il.classGetMethod(track, "get_muted", 0);
        setMuted = il.classGetMethod(track, "set_muted", 1);
        getAsset = il.classGetMethod(director, "get_playableAsset", 0);
        getRoots = il.classGetMethod(timeline, "get_rootTrackCount", 0);
        getRoot = il.classGetMethod(timeline, "GetRootTrack", 1);
        auto* stop = il.classGetMethod(director, "Stop", 0);
        auto* getMode = il.classGetMethod(director, "get_timeUpdateMode", 0);
        auto* setMode = il.classGetMethod(director, "set_timeUpdateMode", 1);
        auto* state = il.classGetMethod(director, "get_state", 0);
        if (!getEnabled || !setEnabled || !getMuted || !setMuted || !getAsset || !getRoots ||
            !getRoot || !stop || !getMode || !setMode || !state) return false;
        const bool master = profile.BoolPath("nativeLightingMaster", false);
        const bool variant = profile.StringPath("timeline", "").ends_with("-change-stage-performance.bundle");
        // LoadSceneAsync may have let playOnAwake start a graph before Stage
        // received the scene. Stop the master first, before taking child clocks.
        unsigned stopped = 0, directors = 0;
        const auto take = [&](void* item, void* go, bool parent) {
            const auto name = Name(il, go);
            if (parent != (name == L"MasterTimeline") || !ManagedDirector(name) ||
                !il.ReadBool(getEnabled, item)) return true;
            ++directors;
            if (il.ReadValue<int>(state, item, -1) > 0) {
                if (!il.InvokeSetter(stop, item, nullptr)) return false;
                ++stopped;
            }
            if (name == L"Audio" || name == L"Subtitle" || (parent && !master))
                return Apply(il, item, getEnabled, setEnabled, false);
            if (!Apply(il, item, getMode, setMode, 3, true)) return false;
            if (!adjustment.Bind(il, item, name, getAsset, getRoots, getRoot, [&](void* target, bool muted) {
                    return Apply(il, target, getMuted, setMuted, muted);
                })) return false;
            return !(parent || Presentation(name)) || AssignTracks(il, item, parent, scene);
        };
        bool ok = adjustment.Load(il, dependencies, variant) &&
                  Visit(il, scene, director, [&](void* item, void* go) { return take(item, go, true); }) &&
                  Visit(il, scene, director, [&](void* item, void* go) { return take(item, go, false); }) &&
                  directors && adjustment.Complete();
        const auto overlay = profile.StringPath("nativeOverlayCanvas", "");
        const auto background = profile.StringPath("backgroundCanvas", "");
        const std::wstring overlayName(overlay.begin(), overlay.end()), backgroundName(background.begin(), background.end());
        const auto disable = [&](const char* ns, const char* cls, auto exclude) {
            if (!ok) return;
            auto* type = il.FindClass(ns, cls);
            if (!type) return;
            ok = Visit(il, scene, type, [&](void* item, void* go) {
                return exclude(item, go) || Apply(il, item, getEnabled, setEnabled, false);
            });
        };
        const auto none = [](void*, void*) { return false; };
        disable("UnityEngine", "AudioSource", none);
        disable("UnityEngine", "AudioListener", none);
        // Keep authored render-to-texture cameras, including the Live monitor.
        auto* camera = il.FindClass("UnityEngine", "Camera");
        auto* texture = camera ? il.classGetMethod(camera, "get_targetTexture", 0) : nullptr;
        if (!texture) ok = false;
        disable("UnityEngine", "Camera", [&](void* item, void*) {
            return il.Invoke(texture, item) != nullptr;
        });
        // NativePerformance enables only the selected lenses on its output
        // Brain. Focus targets and virtual actor transforms must stay readable.
        disable("Cinemachine", "CinemachineVirtualCamera", none);
        disable("VL", "VLCinemachineFocusPoint", none);
        if (!background.empty() || !overlay.empty()) {
            disable("UnityEngine", "Canvas", [&](void*, void* go) {
                auto name = Name(il, go);
                return name.empty() || (name != overlayName && name != backgroundName);
            });
            if (!background.empty())
                disable("Common.Live", "CampusLiveCanvasProjection", [&](void*, void* go) {
                    return Name(il, go) != backgroundName;
                });
        }
        if (log && log->write)
            log->write(log->context, ok ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
                (std::string("[GakuStage] original timeline scene=") + std::to_string(scene) +
                 " directors=" + std::to_string(directors) + " autoStarted=" + std::to_string(stopped) +
                 " leases=" + std::to_string(changes.size()) + " appearanceTracks=" + std::to_string(appearanceTracks) +
                 " variant=" + std::to_string(variant) +
                 (ok ? " ready" : " failed")).c_str());
        if (!ok) Release(il);
        else owner = scene;
        return ok;
    }
};
}
