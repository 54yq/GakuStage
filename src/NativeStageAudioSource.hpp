#pragma once

#include "UnityStageRuntime.hpp"

namespace GakuStage {
class NativeStageAudioSource {
    UnityIl2CppBridge* bridge = nullptr;
    void* owner = nullptr;
    void* source = nullptr;
    void* ownedBundle = nullptr;
    void* borrowedBundle = nullptr;
    void* destroy = nullptr;
    void* play = nullptr;
    void* pause = nullptr;
    void* setSamples = nullptr;
    void* getSamples = nullptr;
    void* setVolume = nullptr;
    void *getClip{}, *loadState{}, *loadData{};
    bool requestedData{};
    void *dspTime{}, *scheduledPlay{}, *scheduledEnd{}, *stop{};
    double start = 0;
    double trim = 0;
    double end = 0;
    int frequency = 0;
    bool active = false;
    float gain = 1;

    bool Write(void* method, void** args = nullptr) {
        return bridge->InvokeSetter(method, bridge->gcTarget(source), args);
    }

public:
    // An alias can reuse the outgoing clip bundle. Keep its owner alive
    // until the last playback source using it is released.
    void InheritBundle(NativeStageAudioSource& old) {
        if (bridge && bridge==old.bridge && !ownedBundle && old.ownedBundle && borrowedBundle &&
            bridge->gcTarget(old.ownedBundle)==borrowedBundle) {
            ownedBundle=old.ownedBundle;
            old.ownedBundle=nullptr;
        }
        borrowedBundle=nullptr;
    }
    bool Ready() const { return source != nullptr; }

    void Reset() {
        if (bridge) {
            if (active) Write(pause);
            if (owner) {
                void* args[]{bridge->gcTarget(owner)};
                bridge->Invoke(destroy, nullptr, args);
            }
            if (source) bridge->gcFree(source);
            if (owner) bridge->gcFree(owner);
            if (ownedBundle) {
                bool unload = true;
                void* args[]{&unload};
                bridge->Invoke(bridge->mUnloadBundle, bridge->gcTarget(ownedBundle), args);
                bridge->gcFree(ownedBundle);
            }
        }
        *this = {};
    }

    bool Open(UnityIl2CppBridge& il, void* bundle, bool owned, const std::string& resource,
              double windowStart, double clipIn, double duration, float authoredGain) {
        bridge = &il;
        if (owned && !(ownedBundle = il.gcNew(bundle, false))) {
            bool unload = true;
            void* args[]{&unload};
            il.Invoke(il.mUnloadBundle, bundle, args);
            return false;
        }
        auto* clipClass = il.FindClass("UnityEngine", "AudioClip");
        auto* audio = il.FindClass("UnityEngine", "AudioSource");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* obj = il.FindClass("UnityEngine", "Object");
        if (!clipClass || !audio || !go || !obj) return false;
        auto* load = il.FindMethodWithParams(il.cAssetBundle, "LoadAsset", 2, "String", "System.Type");
        void* clipArgs[]{il.stringNew(resource.c_str()), il.typeGetObject(il.classGetType(clipClass))};
        auto* clip = il.Invoke(load, bundle, clipArgs);
        if (!clip) {
            auto* loadAll = il.FindMethodWithParams(il.cAssetBundle, "LoadAllAssets", 1, "System.Type");
            auto* clips = il.Invoke(loadAll, bundle, clipArgs + 1);
            if (clips && il.arrayLength(clips) == 1)
                clip = *reinterpret_cast<void**>(static_cast<char*>(clips) + 32);
        }
        if (!clip) return false;
        auto* clipPin = il.gcNew(clip, false);
        if (!clipPin) return false;
        frequency = il.ReadValue<int>(il.classGetMethod(clipClass, "get_frequency", 0), clip);
        const int samples = il.ReadValue<int>(il.classGetMethod(clipClass, "get_samples", 0), clip);
        start = windowStart;
        trim = clipIn;
        end = start + (frequency > 0 ? std::min(duration, double(samples) / frequency - trim) : 0);
        gain = authoredGain;
        borrowedBundle = owned ? nullptr : bundle;
        const auto allocate = reinterpret_cast<void*(*)(void*)>(
            GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_object_new"));
        auto* ctor = il.FindMethodWithParams(go, ".ctor", 1, "String");
        auto* add = il.FindMethodWithParams(go, "AddComponent", 1, "System.Type");
        destroy = il.FindMethodWithParams(obj, "Destroy", 1, "UnityEngine.Object");
        play = il.classGetMethod(audio, "Play", 0);
        pause = il.classGetMethod(audio, "Pause", 0);
        setSamples = il.classGetMethod(audio, "set_timeSamples", 1);
        getSamples = il.classGetMethod(audio, "get_timeSamples", 0);
        setVolume = il.classGetMethod(audio, "set_volume", 1);
        if (auto* settings=il.FindClass("UnityEngine","AudioSettings"))
            dspTime=il.classGetMethod(settings,"get_dspTime",0);
        scheduledPlay=il.classGetMethod(audio,"PlayScheduled",1);
        scheduledEnd=il.classGetMethod(audio,"SetScheduledEndTime",1);
        stop=il.classGetMethod(audio,"Stop",0);
        getClip=il.classGetMethod(audio,"get_clip",0);
        loadState=il.classGetMethod(clipClass,"get_loadState",0);
        loadData=il.classGetMethod(clipClass,"LoadAudioData",0);
        bool initialized = false;
        if (end > start && allocate && ctor && add && destroy && play && pause && setSamples && getSamples && setVolume) {
            auto* gameObject = allocate(go);
            void* name[]{il.stringNew("GakuStage Live Audio")};
            if (gameObject && name[0] && il.InvokeSetter(ctor, gameObject, name)) {
                owner = il.gcNew(gameObject, false);
                if (owner) {
                    void* type[]{il.typeGetObject(il.classGetType(audio))};
                    if (auto* component = il.Invoke(add, gameObject, type))
                        source = il.gcNew(component, false);
                } else {
                    void* args[]{gameObject};
                    il.Invoke(destroy, nullptr, args);
                }
            }
            if (source) {
                bool disabled = false;
                float zero = 0;
                bool enabled = true;
                void* ignoreVolume[]{&enabled};
                void* off[]{&disabled};
                void* spatial[]{&zero};
                void* asset[]{il.gcTarget(clipPin)};
                initialized = Write(il.classGetMethod(audio, "set_playOnAwake", 1), off)
                    && Write(il.classGetMethod(audio, "set_spatialBlend", 1), spatial)
                    && Write(il.classGetMethod(audio, "set_ignoreListenerVolume", 1), ignoreVolume)
                    && Write(il.classGetMethod(audio, "set_clip", 1), asset);
            }
        }
        il.gcFree(clipPin);
        return initialized;
    }

    // An AudioSource with a clip assigned may still be decoding.
    int PrepareCut() {
        if (!getClip || !loadState) return -1;
        auto* clip=bridge->Invoke(getClip,bridge->gcTarget(source));
        if (!clip) return -1;
        const int state=bridge->ReadValue<int>(loadState,clip,-1);
        if (state==2) return 1;
        if (state==1) return 0;
        if (state!=0 || !loadData) return -1;
        if (!requestedData) {
            requestedData=true;
            if (!bridge->ReadBool(loadData,clip)) return -1;
        }
        return 0;
    }
    static constexpr double lead=.1;
    double DspClock() const {
        return bridge && dspTime ? bridge->ReadValue<double>(dspTime,nullptr,NAN) : NAN;
    }
    bool CanSchedule(const NativeStageAudioSource& old) const {
        return scheduledPlay && stop && dspTime && old.scheduledEnd && old.active;
    }
    bool ScheduleAfter(NativeStageAudioSource& old,double clock,double& boundary) {
        const double stageTime=clock+lead;
        if (!CanSchedule(old) || stageTime<start || stageTime>=end || stageTime>=old.end) return false;
        const double now=DspClock();
        if (!std::isfinite(now) || !Seek(stageTime)) return false;
        boundary=now+lead;
        void* args[]{&boundary};
        if (!Write(scheduledPlay,args)) return false;
        active=true;
        // Never schedule silence on the old voice if the new voice failed.
        if (!(DspClock()<boundary-.01) || !old.Write(old.scheduledEnd,args)) {
            CancelScheduled();
            return false;
        }
        return true;
    }
    void CancelScheduled() {
        if (active && stop) Write(stop);
        active=false;
    }
    bool Playing(bool value, double time) {
        const bool shouldPlay = value && time >= start && time < end;
        if (shouldPlay == active) return true;
        if (shouldPlay) {
            if (!Seek(time) || !Write(play)) return false;
        } else if (!Write(pause)) return false;
        active = shouldPlay;
        return true;
    }

    bool Seek(double time) {
        if (time >= end) return true;
        auto sample = static_cast<int>(std::llround((trim + std::max(0.0, time - start)) * frequency));
        void* args[]{&sample};
        return Write(setSamples, args);
    }

    double Position() const {
        return start - trim + double(bridge->ReadValue<int>(getSamples, bridge->gcTarget(source))) / frequency;
    }

    bool Running() const { return active; }

    void Volume(float value) {
        value *= gain;
        void* args[]{&value};
        Write(setVolume, args);
    }
};
}
