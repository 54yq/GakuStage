#pragma once
#include "UnityStageRuntime.hpp"
#include "ExternalPackages.hpp"
#include "StageActorParameters.hpp"
#include <set>

namespace GakuStage {
inline std::string InspectNativeMonitor(UnityIl2CppBridge& il) {
    if (!il.Resolve()) return R"({"available":false})";
    auto* director = il.FindClass("UnityEngine.Playables", "PlayableDirector");
    auto* timeline = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
    auto* rawImage = il.FindClass("UnityEngine.UI", "RawImage");
    auto* player = il.FindClass("UnityEngine.Video", "VideoPlayer");
    auto* texture = il.FindClass("UnityEngine", "Texture");
    auto* unityObject = il.FindClass("UnityEngine", "Object");
    if (!director || !timeline || !rawImage || !player || !texture || !unityObject)
        return R"({"available":false})";
    auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
    auto objectClass = assembly ? reinterpret_cast<void*(*)(void*)>(
        GetProcAddress(assembly, "il2cpp_object_get_class")) : nullptr;
    auto assignable = assembly ? reinterpret_cast<bool(*)(void*, void*)>(
        GetProcAddress(assembly, "il2cpp_class_is_assignable_from")) : nullptr;
    if (!objectClass || !assignable) return R"({"available":false})";
    auto* assetGetter = il.classGetMethod(director, "get_playableAsset", 0);
    auto* bindingGetter = il.classGetMethod(director, "GetGenericBinding", 1);
    auto* timeGetter = il.classGetMethod(director, "get_time", 0);
    auto* trackCount = il.classGetMethod(timeline, "get_outputTrackCount", 0);
    auto* trackAt = il.classGetMethod(timeline, "GetOutputTrack", 1);
    auto* rawTexture = il.classGetMethod(rawImage, "get_texture", 0);
    auto* playerTexture = il.classGetMethod(player, "get_texture", 0);
    auto* playerClip = il.classGetMethod(player, "get_clip", 0);
    auto* playerFrame = il.classGetMethod(player, "get_frame", 0);
    auto* getId = il.classGetMethod(unityObject, "GetInstanceID", 0);
    auto* width = il.classGetMethod(texture, "get_width", 0);
    auto* height = il.classGetMethod(texture, "get_height", 0);
    if (!assetGetter || !bindingGetter || !trackCount || !trackAt || !rawTexture || !playerTexture)
        return R"({"available":false})";
    const auto name = [&](void* object) {
        return object ? LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, object)) : std::wstring{};
    };
    const auto quote = [](const std::wstring& value) {
        const auto utf8 = std::filesystem::path(value).u8string();
        return ExternalPackages::JsonString(std::string(utf8.begin(), utf8.end()));
    };
    const auto describeTexture = [&](void* value) {
        if (!value) return std::string("null");
        return R"({"id":)" + std::to_string(il.ReadValue<int>(getId, value)) +
            R"(,"name":)" + quote(name(value)) +
            R"(,"width":)" + std::to_string(il.ReadValue<int>(width, value)) +
            R"(,"height":)" + std::to_string(il.ReadValue<int>(height, value)) + '}';
    };
    bool includeInactive = false;
    void* args[]{il.typeGetObject(il.classGetType(director)), &includeInactive};
    auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
    auto* pin = list ? il.gcNew(list, true) : nullptr;
    if (!pin) return R"({"available":false})";
    std::string result = R"({"available":true,"monitors":[)";
    auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
    bool first = true;
    for (uintptr_t i = 0, size = il.arrayLength(list); i < size; ++i) {
        auto* instance = items[i];
        auto* owner = instance ? il.Invoke(il.mComponentGetGo, instance) : nullptr;
        if (!owner || name(owner) != L"Monitor") continue;
        auto* asset = il.Invoke(assetGetter, instance);
        if (!asset || !assignable(timeline, objectClass(asset))) continue;
        if (!first) result += ',';
        first = false;
        result += R"({"scene":)" + std::to_string(il.ReadSceneHandle(owner)) +
            R"(,"time":)" + std::to_string(il.ReadValue<double>(timeGetter, instance, -1.0)) +
            R"(,"inputs":[)";
        bool firstInput = true;
        const auto count = std::clamp(il.ReadValue<int>(trackCount, asset), 0, 512);
        for (int n = 0; n < count; ++n) {
            void* trackArgs[]{&n};
            auto* track = il.Invoke(trackAt, asset, trackArgs);
            if (!track) continue;
            void* bindingArgs[]{track};
            auto* target = il.Invoke(bindingGetter, instance, bindingArgs);
            if (!target) continue;
            auto* klass = objectClass(target);
            const bool video = assignable(player, klass);
            if (!video && !assignable(rawImage, klass)) continue;
            if (!firstInput) result += ',';
            firstInput = false;
            result += R"({"track":)" + quote(name(track)) + R"(,"target":)" + quote(name(target)) +
                R"(,"texture":)" + describeTexture(il.Invoke(video ? playerTexture : rawTexture, target));
            if (video) {
                result += R"(,"video":)" + quote(name(il.Invoke(playerClip, target))) +
                    R"(,"frame":)" + std::to_string(il.ReadValue<int64_t>(playerFrame, target, -1));
            }
            result += '}';
        }
        result += "]}";
    }
    il.gcFree(pin);
    result += R"(],"actorRendering":[)";
    auto* actors = il.FindClass("Campus.Common", "CampusActorController");
    auto* renderer = il.FindClass("UnityEngine", "Renderer");
    auto* go = il.FindClass("UnityEngine", "GameObject");
    auto* material = il.FindClass("UnityEngine", "Material");
    auto* getLayer = go ? il.classGetMethod(go, "get_layer", 0) : nullptr;
    auto* getChildren = go ? il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean") : nullptr;
    auto* mask = renderer ? il.classGetMethod(renderer, "get_renderingLayerMask", 0) : nullptr;
    auto* mats = renderer ? il.classGetMethod(renderer, "get_sharedMaterials", 0) : nullptr;
    auto* queue = material ? il.classGetMethod(material, "get_renderQueue", 0) : nullptr;
    auto* shader = material ? il.classGetMethod(material, "get_shader", 0) : nullptr;
    auto* layerName = il.FindClass("UnityEngine", "LayerMask");
    auto* layerToName = layerName ? il.classGetMethod(layerName, "LayerToName", 1) : nullptr;
    void* actorArgs[]{actors ? il.typeGetObject(il.classGetType(actors)) : nullptr, &includeInactive};
    auto* liveActors = actorArgs[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, actorArgs) : nullptr;
    auto* actorPin = liveActors ? il.gcNew(liveActors, true) : nullptr;
    if (actorPin && getLayer && getChildren && mask && mats && queue && shader && renderer) {
        bool firstActor = true;
        auto** actorItems = reinterpret_cast<void**>(static_cast<char*>(liveActors) + 32);
        for (uintptr_t i = 0; i < il.arrayLength(liveActors); ++i) {
            auto* actor = actorItems[i];
            auto* owner = actor ? il.Invoke(il.mComponentGetGo, actor) : nullptr;
            if (!owner) continue;
            if (!std::exchange(firstActor, false)) result += ',';
            result += R"({"name":)" + quote(name(owner)) + R"(,"scene":)" + std::to_string(il.ReadSceneHandle(owner)) + R"(,"renderers":[)";
            bool all = true;
            void* rendererArgs[]{il.typeGetObject(il.classGetType(renderer)), &all};
            auto* renderers = il.Invoke(getChildren, owner, rendererArgs);
            auto* renderPin = renderers ? il.gcNew(renderers, true) : nullptr;
            std::set<std::string> entries;
            if (renderPin) {
                auto** rr = reinterpret_cast<void**>(static_cast<char*>(renderers) + 32);
                for (uintptr_t j = 0; j < il.arrayLength(renderers); ++j) {
                    auto* r = rr[j];
                    auto* rg = r ? il.Invoke(il.mComponentGetGo, r) : nullptr;
                    if (!rg) continue;
                    int layer = il.ReadValue<int>(getLayer, rg, -1);
                    void* layerArgs[]{&layer};
                    const auto head = R"({"layer":)" + std::to_string(layer) +
                        R"(,"layerName":)" + quote(LiveBundleMountRunner::ReadString(il.Invoke(layerToName, nullptr, layerArgs))) +
                        R"(,"mask":)" + std::to_string(il.ReadValue<uint32_t>(mask, r, 0));
                    auto* materials = il.Invoke(mats, r);
                    auto* materialPin = materials ? il.gcNew(materials, true) : nullptr;
                    if (materialPin) {
                        auto** mm = reinterpret_cast<void**>(static_cast<char*>(materials) + 32);
                        for (uintptr_t k = 0; k < il.arrayLength(materials); ++k) {
                            if (!mm[k]) continue;
                            entries.insert(head + R"(,"queue":)" + std::to_string(il.ReadValue<int>(queue, mm[k], -1)) +
                                R"(,"shader":)" + quote(name(il.Invoke(shader, mm[k]))) + '}');
                        }
                        il.gcFree(materialPin);
                    }
                }
                il.gcFree(renderPin);
            }
            bool firstEntry = true;
            for (const auto& entry : entries) {
                if (!std::exchange(firstEntry, false)) result += ',';
                result += entry;
            }
            result += "]}";
        }
    }
    if (actorPin) il.gcFree(actorPin);
    result += R"(],"characterImages":[)";
    const actor_parameter_probe::Reflection reflect;
    auto* imageClass = il.FindClass("Campus.Live.Monitor", "Monitor3DImage");
    auto* virtualClass = il.FindClass("Campus.Common", "CampusVirtualActorController");
    auto* getActor = virtualClass ? il.classGetMethod(virtualClass, "get_ActorController", 0) : nullptr;
    auto* behaviour = il.FindClass("UnityEngine","Behaviour");
    auto* getActive = behaviour ? il.classGetMethod(behaviour,"get_isActiveAndEnabled",0) : nullptr;
    bool includeImages = true;
    void* imageArgs[]{imageClass ? il.typeGetObject(il.classGetType(imageClass)) : nullptr, &includeImages};
    auto* images = imageArgs[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, imageArgs) : nullptr;
    auto* imagePin = images ? il.gcNew(images, true) : nullptr;
    if (imagePin) {
        auto** ii = reinterpret_cast<void**>(static_cast<char*>(images) + 32);
        for (uintptr_t j = 0; j < il.arrayLength(images); ++j) {
            if (j) result += ',';
            auto* i = ii[j];
            auto* virtualActor = reflect.Object(i, "virtualActorController");
            auto* actor = virtualActor && getActor ? il.Invoke(getActor, virtualActor) : nullptr;
            result += R"({"image":)" + quote(name(i)) + R"(,"virtualActor":)" + quote(name(virtualActor)) +
                R"(,"camera":)" + quote(name(reflect.Object(i,"targetCamera"))) +
                R"(,"active":)" + (getActive && il.ReadBool(getActive,i) ? "true" : "false") +
                R"(,"actor":)" + quote(name(actor)) + R"(,"registered":)" +
                (reflect.Object(i, "_canvasRenderTexture") ? "true" : "false") + '}';
        }
        il.gcFree(imagePin);
    }
    return result + "]}";
}
}
