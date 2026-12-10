#pragma once

#include "UnityStageRuntime.hpp"

namespace GakuStage {
class NativeStageAudioSource {
    UnityIl2CppBridge* bridge = nullptr;
    void* owner = nullptr;
    void* source = nullptr;
    void* ownedBundle = nullptr;
    void* destroy = nullptr;
    void* play = nullptr;
    void* pause = nullptr;
    void* setSamples = nullptr;
    void* getSamples = nullptr;
    void* setVolume = nullptr;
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
