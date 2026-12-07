#pragma once
#include "ActorLayout.hpp"
#include "UnityStageRuntime.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {
class NativeActorRigMotions {
    struct Motion {
        void* clipAsset{};
        void* authored{};
        void* modelRig{};
    };
    std::array<std::vector<Motion>, nativeActorSlots> slots;
    std::array<bool, nativeActorSlots> compatible{}, applied{};
    bool configured{};
    std::array<std::string, nativeActorSlots> details{};
    void* motionField{};
    void (*readField)(void*, void*, void*){};
    void (*setFieldObject)(void*, void*, void*){};

    bool Write(UnityIl2CppBridge& il, const Motion& entry, bool useRigMotion) {
        auto* clip = il.gcTarget(entry.clipAsset);
        auto* motion = il.gcTarget(useRigMotion ? entry.modelRig : entry.authored);
        if (!clip || !motion) return false;
        void* current = nullptr;
        readField(clip, motionField, &current);
        if (motion != current) {
            setFieldObject(clip, motionField, motion);
            readField(clip, motionField, &current);
        }
        return current == motion;
    }

public:
    void Clear(UnityIl2CppBridge& il) {
        for (size_t slot = 0; slot < slots.size(); ++slot) {
            for (auto& entry : slots[slot]) {
                if (applied[slot]) Write(il, entry, false);
                for (auto* handle : {entry.clipAsset, entry.authored, entry.modelRig})
                    if (handle) il.gcFree(handle);
            }
            slots[slot].clear();
        }
        compatible = applied = {};
        configured = false;
        details = {};
    }

    const std::string& Detail(size_t slot) const { return details[slot]; }
    bool AllowsModelRig(size_t slot) const { return !configured || compatible[slot]; }

    const char* Status(size_t slot) const {
        if (applied[slot]) return "model_rig";
        if (!configured || !compatible[slot]) return "unavailable";
        return "authored";
    }

    bool Select(UnityIl2CppBridge& il, size_t slot, bool useRigMotion) {
        if (!configured) return true;
        if (useRigMotion && !compatible[slot]) return false;
        if (applied[slot] == useRigMotion) return true;
        bool ok = true;
        for (const auto& entry : slots[slot]) ok &= Write(il, entry, useRigMotion);
        // Retain the restore obligation if any original motion could not be restored yet.
        applied[slot] = useRigMotion || !ok;
        return ok;
    }

    void Bind(UnityIl2CppBridge& il, const std::array<void*, nativeActorSlots>& tracks,
              const GakuMotion::jsonlite::Value& profile, const std::vector<void*>& dependencies) {
        Clear(il);
        auto* names = profile.Find("actorRigMotionBundles");
        if (!names || !names->IsArray() || names->Size() != slots.size()) return;
        configured = true;
        details.fill("runtime_contract_unavailable");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        if (!module) return;
        auto fieldOf = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        auto getClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_get_class"));
        auto assignable = reinterpret_cast<bool(*)(void*,void*)>(GetProcAddress(module, "il2cpp_class_is_assignable_from"));
        readField = reinterpret_cast<decltype(readField)>(GetProcAddress(module, "il2cpp_field_get_value"));
        setFieldObject = reinterpret_cast<decltype(setFieldObject)>(GetProcAddress(module, "il2cpp_field_set_value_object"));
        auto* trackClass = il.FindClass("UnityEngine.Timeline", "TrackAsset");
        auto* clipClass = il.FindClass("UnityEngine.Timeline", "TimelineClip");
        auto* clipAssetClass = il.FindClass("VL.Animation.Timeline", "MotionDefinePlayerTimelineAsset");
        auto* motionClass = il.FindClass("VL", "ActorMotionDefine");
        auto* loadAll = il.FindMethodWithParams(il.cAssetBundle, "LoadAllAssets", 1, "System.Type");
        auto methodType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_method_get_return_type"));
        auto typeCode = reinterpret_cast<int(*)(void*)>(GetProcAddress(module, "il2cpp_type_get_type"));
        if (!fieldOf || !readField || !setFieldObject || !getClass || !assignable || !trackClass || !clipClass ||
            !clipAssetClass || !motionClass || !loadAll || !methodType || !typeCode) return;
        auto* getClips = il.classGetMethod(trackClass, "get_clips", 0);
        motionField = fieldOf(clipAssetClass, "motion");
        auto* getAsset = il.classGetMethod(clipClass, "get_asset", 0);
        auto* motionType = il.typeGetObject(il.classGetType(motionClass));
        if (!getClips || !motionField || !getAsset || !motionType || typeCode(methodType(getClips)) != 0x1d) return;

        for (size_t slot = 0; slot < slots.size(); ++slot) {
            const auto name = names->At(slot)->AsString("");
            if (name.empty() || !tracks[slot]) continue;
            const std::wstring wanted(name.begin(), name.end());
            auto* track = il.gcTarget(tracks[slot]);
            auto* clips = track ? il.Invoke(getClips, track) : nullptr;
            const auto count = clips ? il.arrayLength(clips) : 0;
            auto* clipPin = count && count <= 512 ? il.gcNew(clips, true) : nullptr;
            if (!clipPin) { details[slot] = "native_track_clips_unavailable"; continue; }
            bool foundBundle = false;
            for (auto* handle : dependencies) {
                auto* bundle = il.gcTarget(handle);
                if (!bundle) continue;
                const auto bundleName = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, bundle));
                if (!bundleName.empty() && bundleName != wanted && bundleName != wanted + L".bundle") continue;
                void* loadArgs[]{motionType};
                auto* assets = il.Invoke(loadAll, bundle, loadArgs);
                const auto assetCount = assets ? il.arrayLength(assets) : 0;
                auto* assetPin = assetCount && assetCount <= 512 ? il.gcNew(assets, true) : nullptr;
                if (!assetPin) continue;
                auto** variants = reinterpret_cast<void**>(static_cast<char*>(assets) + 32);
                if (!std::any_of(variants, variants + assetCount, [&](void* variant) {
                    return variant && LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, variant)).starts_with(L"gakustage_model_rig_");
                })) { il.gcFree(assetPin); continue; }
                foundBundle = true;
                auto** nativeClips = reinterpret_cast<void**>(static_cast<char*>(clips) + 32);
                for (uintptr_t index = 0; index < count; ++index) {
                    auto* clip = nativeClips[index];
                    auto* asset = clip && assignable(clipClass, getClass(clip)) ? il.Invoke(getAsset, clip) : nullptr;
                    if (!asset || !assignable(clipAssetClass, getClass(asset))) break;
                    void* authored = nullptr;
                    readField(asset, motionField, &authored);
                    if (!authored || !assignable(motionClass, getClass(authored))) break;
                    auto authoredName = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, authored));
                    if (authoredName.empty()) break;
                    for (auto& c : authoredName) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
                    const auto key = L"gakustage_model_rig_" + authoredName;
                    const auto matching = std::find_if(variants, variants + assetCount, [&](void* value) {
                        return value && assignable(motionClass, getClass(value)) &&
                            LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, value)) == key;
                    });
                    if (matching == variants + assetCount || *matching == authored) break;
                    auto* variant = *matching;
                    Motion entry{il.gcNew(asset, false), il.gcNew(authored, false), il.gcNew(variant, false)};
                    if (!entry.clipAsset || !entry.authored || !entry.modelRig) {
                        for (auto* handle : {entry.clipAsset, entry.authored, entry.modelRig})
                            if (handle) il.gcFree(handle);
                        break;
                    }
                    slots[slot].push_back(entry);
                }
                il.gcFree(assetPin);
                if (slots[slot].size() == count) break;
                for (const auto& entry : slots[slot]) {
                    il.gcFree(entry.clipAsset);
                    il.gcFree(entry.authored);
                    il.gcFree(entry.modelRig);
                }
                slots[slot].clear();
            }
            il.gcFree(clipPin);
            compatible[slot] = slots[slot].size() == count;
            details[slot] = compatible[slot] ? "ready" :
                foundBundle ? "clip_pairing_failed" : "companion_bundle_assets_unavailable";
        }
    }
};
}
