#pragma once
#include "UnityStageRuntime.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {

class HifActorTimeline {
    std::vector<void*> owned;
    void* destroy{};
    void* setPlayableAsset{};
    bool attached{};

    void* Own(UnityIl2CppBridge& il, void* object) {
        if (!object) return nullptr;
        auto* handle = il.gcNew(object, false);
        if (!handle) {
            void* args[]{object};
            il.Invoke(destroy, nullptr, args);
            return nullptr;
        }
        owned.push_back(handle);
        return object;
    }

    static void* FindMotion(UnityIl2CppBridge& il, const std::vector<void*>& dependencies,
                            void* loadAll, void* type, const std::string& name) {
        const std::wstring expected(name.begin(), name.end());
        for (auto* handle : dependencies) {
            auto* bundle = il.gcTarget(handle);
            if (!bundle) continue;
            const auto label = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, bundle));
            if (label != expected && label != expected + L".bundle") continue;
            void* args[]{type};
            auto* assets = il.Invoke(loadAll, bundle, args);
            const auto count = assets ? il.arrayLength(assets) : 0;
            auto* pin = count && count <= 64 ? il.gcNew(assets, true) : nullptr;
            if (!pin) continue;
            auto** items = reinterpret_cast<void**>(static_cast<char*>(assets) + 32);
            void* motion = nullptr;
            for (uintptr_t i = 0; i < count; ++i) {
                if (items[i] && LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, items[i])) == expected) {
                    motion = items[i];
                    break;
                }
            }
            il.gcFree(pin);
            if (motion) return motion;
        }
        return nullptr;
    }

public:
    void Clear(UnityIl2CppBridge& il, void* director) {
        if (attached && director) {
            void* args[]{nullptr};
            il.InvokeSetter(setPlayableAsset, director, args);
        }
        attached = false;
        for (auto it = owned.rbegin(); it != owned.rend(); ++it) {
            if (auto* object = il.gcTarget(*it)) {
                void* args[]{object};
                il.Invoke(destroy, nullptr, args);
            }
            il.gcFree(*it);
        }
        owned.clear();
    }

    const char* Build(UnityIl2CppBridge& il, void* director, const GakuMotion::jsonlite::Value& profile,
                      const std::vector<void*>& dependencies) {
        const auto* motions = profile.Find("hifActorMotions");
        const double duration = profile.FloatPath("hifActorDuration", 0.f);
        if (!director || !motions || !motions->IsArray() || motions->Size() != 4 || duration <= 0)
            return "角色动作轨配置或挂载点缺失";
        auto* object = il.FindClass("UnityEngine", "Object");
        auto* scriptable = il.FindClass("UnityEngine", "ScriptableObject");
        auto* directorClass = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        auto* timeline = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
        auto* track = il.FindClass("UnityEngine.Timeline", "TrackAsset");
        auto* clip = il.FindClass("UnityEngine.Timeline", "TimelineClip");
        auto* motionTrack = il.FindClass("VL.Animation.Timeline", "MotionDefinePlayerTimelineTrack");
        auto* motionClip = il.FindClass("VL.Animation.Timeline", "MotionDefinePlayerTimelineAsset");
        auto* motion = il.FindClass("VL", "ActorMotionDefine");
        const auto type = [&](void* klass) { return klass ? il.typeGetObject(il.classGetType(klass)) : nullptr; };
        auto* timelineType = type(timeline);
        auto* trackType = type(motionTrack);
        auto* clipType = type(motionClip);
        auto* motionType = type(motion);
        auto* create = il.FindMethodWithParams(scriptable, "CreateInstance", 1, "System.Type");
        auto* createTrack = il.FindMethodWithParams(timeline, "CreateTrack", 3, "System.Type", "TrackAsset");
        auto* createClip = il.FindMethodWithParams(track, "CreateClip", 1, "System.Type");
        auto* setDuration = il.FindMethodWithParams(clip, "set_duration", 1, "Double");
        auto* getClipAsset = clip ? il.classGetMethod(clip, "get_asset", 0) : nullptr;
        setPlayableAsset = il.FindMethodWithParams(directorClass, "set_playableAsset", 1, "PlayableAsset");
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        const auto getField = reinterpret_cast<void*(*)(void*, const char*)>(GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        const auto writeObject = reinterpret_cast<void(*)(void*, void*, void*)>(GetProcAddress(module, "il2cpp_field_set_value_object"));
        auto* motionField = motionClip && getField ? getField(motionClip, "motion") : nullptr;
        auto* loadAll = il.FindMethodWithParams(il.cAssetBundle, "LoadAllAssets", 1, "System.Type");
        if (!timelineType || !trackType || !clipType || !motionType || !create || !createTrack || !createClip ||
            !setDuration || !getClipAsset || !setPlayableAsset || !destroy || !motionField || !writeObject || !loadAll)
            return "原生时间轴接口不完整";
        void* timelineArgs[]{timelineType};
        auto* asset = Own(il, il.Invoke(create, nullptr, timelineArgs));
        if (!asset) return "无法创建原生时间轴";
        for (size_t i = 0; i < motions->Size(); ++i) {
            auto* definition = FindMotion(il, dependencies, loadAll, motionType, motions->At(i)->AsString(""));
            if (!definition) { Clear(il, director); return "原生动作文件未加载"; }
            char name[] = "HIF Motion A";
            name[sizeof(name) - 2] += static_cast<char>(i);
            void* trackArgs[]{trackType, nullptr, il.stringNew(name)};
            auto* output = Own(il, il.Invoke(createTrack, asset, trackArgs));
            void* clipArgs[]{clipType};
            auto* nativeClip = output ? il.Invoke(createClip, output, clipArgs) : nullptr;
            auto* clipAsset = nativeClip ? Own(il, il.Invoke(getClipAsset, nativeClip)) : nullptr;
            double length = duration;
            void* lengthArgs[]{&length};
            if (!clipAsset || !il.InvokeSetter(setDuration, nativeClip, lengthArgs)) {
                Clear(il, director);
                return "无法创建原生角色动作片段";
            }
            writeObject(clipAsset, motionField, definition);
        }
        void* assetArgs[]{asset};
        attached = il.InvokeSetter(setPlayableAsset, director, assetArgs);
        if (!attached) {
            Clear(il, director);
            return "无法接入角色时间轴";
        }
        return nullptr;
    }
};

}
