#pragma once
#include "ActorLayout.hpp"
#include "UnityStageRuntime.hpp"
#include "NativeRigMaskRuntime.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {
class NativeActorRigMotions {
    struct Motion {
        void* clipAsset{};
        void* authored{};
        void* modelRig{};
        void* mask{};
    };
    std::array<std::vector<Motion>, nativeActorSlots> slots;
    std::array<bool, nativeActorSlots> compatible{}, applied{};
    bool configured{};
    RigMask::Runtime nativeMasks;
    std::array<std::wstring,nativeActorSlots> tongueOwners{};
    std::array<bool,nativeActorSlots> nativeSlots{};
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

    void ReleaseMotion(UnityIl2CppBridge& il,const Motion& entry) {
        if (entry.clipAsset) il.gcFree(entry.clipAsset);
        if (entry.authored) il.gcFree(entry.authored);
        if (entry.mask) {
            nativeMasks.Release(il,entry.modelRig);
            nativeMasks.Release(il,entry.mask);
        } else if (entry.modelRig) il.gcFree(entry.modelRig);
    }

public:
    void Clear(UnityIl2CppBridge& il) {
        for (size_t slot = 0; slot < slots.size(); ++slot) {
            for (auto& entry : slots[slot]) {
                if (applied[slot]) Write(il, entry, false);
                ReleaseMotion(il,entry);
            }
            slots[slot].clear();
        }
        compatible = applied = {};
        configured = false;
        nativeSlots = {};
        tongueOwners = {};
        details = {};
    }

    const std::string& Detail(size_t slot) const { return details[slot]; }
    bool AllowsModelRig(size_t slot) const {
        return !configured || compatible[slot] || !tongueOwners[slot].empty();
    }

    const char* Status(size_t slot) const {
        if (applied[slot]) return tongueOwners[slot].empty() ? "model_rig" : "tongue_mask";
        if (!configured || !compatible[slot]) return "unavailable";
        return "authored";
    }

    bool Select(UnityIl2CppBridge& il, size_t slot, bool useRigMotion, std::wstring_view character = {}) {
        if (!configured) return true;
        if (!tongueOwners[slot].empty())
            useRigMotion=!character.empty() && character!=tongueOwners[slot];
        if (slots[slot].empty() && compatible[slot]) return true;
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
        const bool native=profile.BoolPath("nativeVocalSources",false);
        std::array<std::wstring,nativeActorSlots> tongueMotions{};
        if (native) {
            // The profile selects a slot, never a companion bundle. Some
            // two-actor stages omit the unused third slot altogether.
            if (names && names->IsArray())
                for (size_t i=0;i<slots.size() && i<names->Size();++i)
                    nativeSlots[i]=names->At(i)->AsString("").starts_with("gakustage_rig_");
            if (auto* rows=profile.Find("actorMotionVariants");rows && rows->IsArray())
                for (const auto& row:rows->arrayItems) {
                    const int index=row.IntPath("slot",-1);
                    const auto owner=row.StringPath("originalCharacter","");
                    const auto key=row.StringPath("authoredMotion","");
                    if (index<0 || index>=static_cast<int>(slots.size()) || owner.empty() || key.empty() ||
                        !row.StringPath("bundle","").starts_with("gakustage_no_tongue_")) continue;
                    nativeSlots[index]=true;
                    tongueOwners[index].assign(owner.begin(),owner.end());
                    tongueMotions[index].assign(key.begin(),key.end());
                }
            if (std::none_of(nativeSlots.begin(),nativeSlots.end(),[](bool b){return b;})) return;
            for (size_t i=0;i<slots.size();++i) compatible[i]=!nativeSlots[i];
        } else if (!names || !names->IsArray() || names->Size()!=slots.size()) return;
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
            !clipAssetClass || !motionClass || (!native && !loadAll) || !methodType || !typeCode) return;
        auto* getClips = il.classGetMethod(trackClass, "get_clips", 0);
        motionField = fieldOf(clipAssetClass, "motion");
        auto* getAsset = il.classGetMethod(clipClass, "get_asset", 0);
        auto* motionType = native ? nullptr : il.typeGetObject(il.classGetType(motionClass));
        if (!getClips || !motionField || !getAsset || (!native && !motionType) || typeCode(methodType(getClips)) != 0x1d) return;
        if (native && !nativeMasks.Resolve(il,module)) return;

        for (size_t slot = 0; slot < slots.size(); ++slot) {
            const auto name = native ? std::string{} : names->At(slot)->AsString("");
            if ((native ? !nativeSlots[slot] : name.empty()) || !tracks[slot]) continue;
            const std::wstring wanted(name.begin(), name.end());
            auto* track = il.gcTarget(tracks[slot]);
            auto* clips = track ? il.Invoke(getClips, track) : nullptr;
            const auto count = clips ? il.arrayLength(clips) : 0;
            auto* clipPin = count && count <= 512 ? il.gcNew(clips, true) : nullptr;
            if (!clipPin) { details[slot] = "native_track_clips_unavailable"; continue; }
            if (native) {
                const bool tongue=!tongueOwners[slot].empty();
                auto** list=reinterpret_cast<void**>(static_cast<char*>(clips)+32);
                bool valid=true, found=false;
                for (uintptr_t i=0;i<count;++i) {
                    auto* asset=list[i] && assignable(clipClass,getClass(list[i])) ? il.Invoke(getAsset,list[i]) : nullptr;
                    if (!asset || !assignable(clipAssetClass,getClass(asset))) { valid=false; break; }
                    void* source{};
                    readField(asset,motionField,&source);
                    if (!source || !assignable(motionClass,getClass(source))) { valid=false; break; }
                    if (tongue && LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,source))!=tongueMotions[slot])
                        continue;
                    found=true;
                    Motion row{};
                    const auto kind=tongue ? RigMask::Kind::Tongue : RigMask::Kind::Secondary;
                    if (!nativeMasks.Create(il,source,kind,row.modelRig,row.mask)) {
                        nativeMasks.Release(il,row.modelRig);
                        nativeMasks.Release(il,row.mask);
                        valid=false;
                        break;
                    }
                    if (!row.mask) continue;
                    row.clipAsset=il.gcNew(asset,false);
                    row.authored=il.gcNew(source,false);
                    if (!row.clipAsset || !row.authored) {ReleaseMotion(il,row);valid=false;break;}
                    slots[slot].push_back(row);
                }
                il.gcFree(clipPin);
                compatible[slot]=valid && found;
                if (!compatible[slot]) {
                    for (auto& row:slots[slot]) ReleaseMotion(il,row);
                    slots[slot].clear();
                    details[slot]="native_mask_unavailable";
                } else details[slot]=slots[slot].empty() ? "native_unchanged" : "native_mask_ready";
                continue;
            }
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
