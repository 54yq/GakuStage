#pragma once
#include "UnityStageRuntime.hpp"
#include "ActorLayout.hpp"
#include "NativeVocalSources.hpp"
#include "NativeVocalMotion.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {
class NativeActorMotionVariants {
public:
    using FaceCurves = std::vector<std::pair<int, AuthoredScalarCurve>>;
private:
    struct Variant {
        size_t slot;
        std::wstring character;
        void *asset{}, *original{}, *motion{};
        FaceCurves weights;
        bool replacementOnly{};
        bool applied{};
        bool ownedMotion{};
    };
    std::vector<Variant> variants;
    NativeVocalMotion vocalMotion;
    void* motionField{};
    void (*readField)(void*, void*, void*){};
    void (*writeField)(void*, void*, void*){};

public:
    bool Select(UnityIl2CppBridge& il, size_t slot, std::wstring_view character, bool allowCharacterVariant = true) {
        bool ready = true;
        for (auto& row : variants) {
            if (row.slot != slot || !row.applied) continue;
            if (!row.asset && !row.original && !row.motion) {
                row.applied = false;
                continue;
            }
            auto* asset = il.gcTarget(row.asset);
            auto* original = il.gcTarget(row.original);
            if (!asset || !original) { ready = false; continue; }
            writeField(asset, motionField, original);
            void* actual = nullptr;
            readField(asset, motionField, &actual);
            row.applied = actual != original;
            ready &= !row.applied;
        }
        if (!ready) return false;
        if (character.empty()) return true;
        for (auto& row : variants) {
            if (row.slot != slot || (row.replacementOnly ? row.character == character :
                !allowCharacterVariant || row.character != character)) continue;
            if (!row.asset && !row.original && !row.motion) {
                row.applied = true;
                continue;
            }
            auto* asset = il.gcTarget(row.asset);
            auto* variant = il.gcTarget(row.motion);
            if (!asset || !variant) return false;
            writeField(asset, motionField, variant);
            void* actual = nullptr;
            readField(asset, motionField, &actual);
            row.applied = true; // Restore even if a previous write could not be confirmed.
            if (actual != variant) return false;
        }
        return true;
    }

    void Clear(UnityIl2CppBridge& il) {
        for (size_t slot = 0; slot < nativeActorSlots; ++slot) Select(il, slot, {});
        for (const auto& row : variants) {
            if (row.ownedMotion) vocalMotion.Release(il, il.gcTarget(row.motion));
            for (auto* handle : {row.asset, row.original, row.motion})
                if (handle) il.gcFree(handle);
        }
        variants.clear();
    }

    std::vector<std::wstring> Choices(size_t slot) const {
        std::vector<std::wstring> result;
        for (const auto& row : variants)
            if (row.slot == slot && std::find(result.begin(), result.end(), row.character) == result.end())
                result.push_back(row.character);
        return result;
    }

    const FaceCurves* FaceFor(size_t slot, std::wstring_view character) const {
        for (const auto& row : variants)
            if (row.slot == slot && row.character == character && !row.weights.empty()) return &row.weights;
        return nullptr;
    }

    bool WeightsOnly(size_t slot, std::wstring_view character) const {
        for (const auto& row : variants)
            if (row.slot == slot && row.character == character)
                return !row.asset && !row.motion && !row.original && !row.replacementOnly && !row.weights.empty();
        return false;
    }

    const FaceCurves* ActiveFace(size_t slot) const {
        for (const auto& variant : variants)
            if (variant.slot == slot && variant.applied && !variant.weights.empty()) return &variant.weights;
        return nullptr;
    }

    size_t Active() const {
        return std::count_if(variants.begin(), variants.end(), [](const auto& row) { return row.applied; });
    }

    size_t NativeVocalReadyCount() const {
        size_t count{};
        for (auto current = variants.begin(); current != variants.end(); ++current) {
            if (!current->ownedMotion) continue;
            const bool duplicate = std::any_of(variants.begin(), current, [&](const auto& other) {
                return other.ownedMotion && other.slot == current->slot && other.character == current->character;
            });
            if (!duplicate) ++count;
        }
        return count;
    }

    void Bind(UnityIl2CppBridge& il, const std::array<void*, nativeActorSlots>& tracks,
              const GakuMotion::jsonlite::Value& profile, const std::vector<void*>& dependencies,
              const char* key = "actorMotionVariants") {
        Clear(il);
        const auto* rows = profile.Find(key);
        if (!rows || !rows->IsArray() || !rows->Size()) return;
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto field = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        auto getClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_get_class"));
        auto assignable = reinterpret_cast<bool(*)(void*,void*)>(GetProcAddress(module, "il2cpp_class_is_assignable_from"));
        auto methodType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_method_get_return_type"));
        auto typeKind = reinterpret_cast<int(*)(void*)>(GetProcAddress(module, "il2cpp_type_get_type"));
        readField = reinterpret_cast<decltype(readField)>(GetProcAddress(module, "il2cpp_field_get_value"));
        writeField = reinterpret_cast<decltype(writeField)>(GetProcAddress(module, "il2cpp_field_set_value_object"));
        auto* trackClass = il.FindClass("UnityEngine.Timeline", "TrackAsset");
        auto* clipClass = il.FindClass("UnityEngine.Timeline", "TimelineClip");
        auto* assetClass = il.FindClass("VL.Animation.Timeline", "MotionDefinePlayerTimelineAsset");
        auto* motionClass = il.FindClass("VL", "ActorMotionDefine");
        if (!field || !getClass || !assignable || !methodType || !typeKind || !readField || !writeField ||
            !trackClass || !clipClass || !assetClass || !motionClass) return;
        auto* getClips = il.classGetMethod(trackClass, "get_clips", 0);
        auto* getAsset = il.classGetMethod(clipClass, "get_asset", 0);
        auto* load = il.FindMethodWithParams(il.cAssetBundle, "LoadAsset", 2, "String", "System.Type");
        auto* motionType = il.typeGetObject(il.classGetType(motionClass));
        motionField = field(assetClass, "motion");
        if (!getClips || typeKind(methodType(getClips)) != 0x1d || !getAsset || !load || !motionType || !motionField) return;
        const bool direct = profile.BoolPath("nativeVocalSources", false);
        const bool nativeFace = direct && std::string_view(key) == "actorFaceVariants";
        if (nativeFace && !vocalMotion.Resolve(il,motionClass)) return;
        for (const auto& row : rows->arrayItems) {
            const int slot = row.IntPath("slot", -1);
            const auto originalCharacter = row.StringPath("originalCharacter", "");
            const auto character = originalCharacter.empty() ? row.StringPath("character", "") : originalCharacter;
            const auto source = nativeFace ? NativeVocalNames(profile,row) : NativeVocalPair{};
            const auto name = nativeFace ? source.authored : row.StringPath("authoredMotion", "");
            const auto bundleName = nativeFace ? source.singer : row.StringPath("bundle", "");
            const auto assetPath = nativeFace ? source.singer : row.StringPath("asset", "");
            if (direct && bundleName.starts_with("gakustage_no_tongue_")) continue;
            if (slot < 0 || slot >= static_cast<int>(tracks.size()) || !tracks[slot] || character.empty()) continue;
            FaceCurves weights;
            if (const auto* rows = nativeFace ? nullptr : row.Find("weights"); rows && rows->IsArray() && rows->Size() <= 256) {
                for (const auto& channel : rows->arrayItems) {
                    const auto* rawIndex = channel.At(0);
                    const int index = rawIndex ? rawIndex->AsInt(-1) : -1;
                    AuthoredScalarCurve curve;
                    if (channel.Size() != 2 || index < 0 || index >= 512 ||
                        !curve.Load(channel.At(1)) || (!weights.empty() && weights.back().first >= index)) {
                        weights.clear();
                        break;
                    }
                    weights.emplace_back(index, std::move(curve));
                }
            }
            void* replacement = nullptr;
            if (!name.empty() && !bundleName.empty() && !assetPath.empty()) {
                for (auto* handle : dependencies) {
                    auto* bundle = il.gcTarget(handle);
                    if (!bundle) continue;
                    const auto actual = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, bundle));
                    const std::wstring wanted(bundleName.begin(), bundleName.end());
                    if (actual != wanted && actual != wanted + L".bundle") continue;
                    void* args[]{il.stringNew(assetPath.c_str()), motionType};
                    auto* test = args[0] ? il.Invoke(load, bundle, args) : nullptr;
                    if (test && assignable(motionClass, getClass(test))) replacement = il.gcNew(test, false);
                    break;
                }
            }
            if (!replacement) {
                if (!weights.empty()) {
                    variants.push_back(Variant{static_cast<size_t>(slot), std::wstring(character.begin(), character.end()),
                                               nullptr, nullptr, nullptr, std::move(weights),
                                               !originalCharacter.empty(), false});
                }
                continue;
            }
            auto* clips = il.Invoke(getClips, il.gcTarget(tracks[slot]));
            auto* pin = clips ? il.gcNew(clips, true) : nullptr;
            if (pin) {
                auto** items = reinterpret_cast<void**>(static_cast<char*>(clips) + 32);
                const auto count = il.arrayLength(clips);
                for (size_t i = 0; i < count && count <= 512; ++i) {
                    auto* asset = items[i] ? il.Invoke(getAsset, items[i]) : nullptr;
                    if (!asset || !assignable(assetClass, getClass(asset))) continue;
                    void* original = nullptr;
                    readField(asset, motionField, &original);
                    if (!original || LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, original)) !=
                        std::wstring(name.begin(), name.end())) continue;
                    auto* donor = il.gcTarget(replacement);
                    auto* selected = nativeFace ? vocalMotion.Compose(il,original,donor) : donor;
                    if (!selected) continue;
                    Variant variant{static_cast<size_t>(slot), std::wstring(character.begin(), character.end()),
                                    il.gcNew(asset, false), il.gcNew(original, false),
                                    il.gcNew(selected, false), weights,
                                    !originalCharacter.empty(), false, nativeFace};
                    if (variant.asset && variant.original && variant.motion) variants.push_back(std::move(variant));
                    else {
                        if (nativeFace) vocalMotion.Release(il,selected);
                        for (auto* handle : {variant.asset, variant.original, variant.motion}) if (handle) il.gcFree(handle);
                    }
                }
                il.gcFree(pin);
            }
            il.gcFree(replacement);
        }
    }
};
}
