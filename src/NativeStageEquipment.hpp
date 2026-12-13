#pragma once
#include "NativeStageFog.hpp"
#include <tuple>

namespace GakuStage {
class NativeStageEquipment {
    struct Gate {
        void* handle;
        void* get;
        void* set;
        unsigned group;
        bool checkActorRange = false;
        bool suppressed = false;
        bool restore = false;
    };
    std::vector<Gate> gates;
    NativeStageFog fog;
    unsigned available = 0;
    unsigned enabled = 0;
    bool receiverBound = false;
    unsigned equipmentBindings = 0;
    void* laserLength = nullptr;
    void (*readField)(void*, void*, void*) = nullptr;
    std::vector<void*> lasers;
    unsigned liveLasers = 0;
    void* rangeGetTransform = nullptr;
    void* rangeGetPosition = nullptr;
    void* rangeGetDistance = nullptr;
    bool goboRangeBound = false;
    bool goboRangeSuppressed = false;
    float goboActorDistance = NAN;
    std::optional<size_t> campusCartLight;
    bool campusCartLightEnabled = false;

public:
    enum : unsigned { Directional, Local, Laser, Beam, Flare, Projection, Atmosphere, Count };
    static constexpr unsigned all = (1u << Count) - 1;

    unsigned Available() const { return available | (fog.Available() ? 1u << Atmosphere : 0u); }
    unsigned Enabled() const { return enabled; }
    size_t FogOverrides() const { return fog.CurrentCount(); }
    unsigned SuppressedFogOverrides() const { return fog.SuppressedCount(); }
    unsigned LiveLasers() const { return liveLasers; }
    bool ReceiverBound() const { return receiverBound; }
    unsigned BindingCount() const { return equipmentBindings; }
    bool GoboRangeBound() const { return goboRangeBound; }
    bool GoboRangeSuppressed() const { return goboRangeSuppressed; }
    float GoboActorDistance() const { return goboActorDistance; }
    bool CampusCartLightBound() const { return campusCartLight.has_value(); }
    bool SetCampusCartLightEnabled(bool enabled) {
        if (!campusCartLight) return false;
        campusCartLightEnabled = enabled;
        return true;
    }

    static float ClosestActorDistanceSquared(const std::array<float, 3>& origin,
                                             const std::vector<std::array<float, 6>>& allBounds) {
        if (allBounds.empty()) return NAN;
        float closest = std::numeric_limits<float>::infinity();
        for (const auto& bounds : allBounds) {
            float distance = 0;
            for (size_t axis = 0; axis < origin.size(); ++axis) {
                if (!std::isfinite(origin[axis]) || !std::isfinite(bounds[axis]) ||
                    !std::isfinite(bounds[axis + 3]) || bounds[axis + 3] < 0) return NAN;
                const float offset = std::max(0.f, std::abs(origin[axis] - bounds[axis]) - bounds[axis + 3]);
                distance += offset * offset;
            }
            closest = std::min(closest, distance);
        }
        return closest;
    }

    static bool OutsideActorBounds(const std::array<float, 3>& origin, float range,
                                   const std::vector<std::array<float, 6>>& allBounds) {
        return std::isfinite(range) && range > 0 && ClosestActorDistanceSquared(origin, allBounds) > range * range;
    }

    void Reset(UnityIl2CppBridge& il) {
        fog.Reset(il);
        for (auto& gate : gates) {
            if (gate.suppressed) {
                if (auto* component = il.gcTarget(gate.handle)) {
                    void* args[]{&gate.restore};
                    il.InvokeSetter(gate.set, component, args);
                }
            }
            il.gcFree(gate.handle);
        }
        for (auto* laser : lasers) il.gcFree(laser);
        gates.clear();
        lasers.clear();
        available = enabled = liveLasers = 0;
        receiverBound = false;
        equipmentBindings = 0;
        goboRangeBound = goboRangeSuppressed = false;
        goboActorDistance = NAN;
        campusCartLight.reset();
        campusCartLightEnabled = false;
    }

    void Bind(UnityIl2CppBridge& il, int scene, int environmentScene, bool authoredFog,
              bool guardWildestGobo, bool muteCampusCartLight) {
        Reset(il);
        fog.Bind(il, scene, environmentScene, authoredFog);
        auto* timeline = il.FindClass("Campus.Common.Live", "CampusLiveTimelineController");
        auto* controller = il.FindClass("Campus.Live.Equipment", "LiveEquipmentController");
        auto* director = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        auto* timelineAsset = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
        auto* equipmentValue = il.FindClass("Campus.Live.Equipment", "EquipmentValue");
        if (timeline && controller && director && timelineAsset && equipmentValue) {
            auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
            auto getClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(assembly, "il2cpp_object_get_class"));
            auto* assetOf = il.classGetMethod(director, "get_playableAsset", 0);
            auto* outputCount = il.classGetMethod(timelineAsset, "get_outputTrackCount", 0);
            auto* outputAt = il.classGetMethod(timelineAsset, "GetOutputTrack", 1);
            auto* bindingOf = il.classGetMethod(director, "GetGenericBinding", 1);
            auto* setController = il.FindMethodWithParams(equipmentValue, "SetController", 1, "LiveEquipmentController");
            void* equipmentDirector = nullptr;
            PhotographyLighting::VisitSceneComponents(il, director, scene, [&](void* component, void* go) {
                if (LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go)) == L"EquipmentController")
                    equipmentDirector = component;
            });
            auto* getController = il.classGetMethod(timeline, "get_equipmentController", 0);
            auto* getReceiver = il.classGetMethod(timeline, "get_equipmentReceiver", 0);
            auto* bind = il.FindMethodWithParams(controller, "BindReceiver", 1, "LiveEquipmentReceiver");
            auto* current = il.classGetMethod(controller, "get_Receiver", 0);
            const auto owned = [&](void* component) {
                auto* go = component ? il.Invoke(il.mComponentGetGo, component) : nullptr;
                return go && il.ReadSceneHandle(go) == scene;
            };
            PhotographyLighting::VisitSceneComponents(il, timeline, scene, [&](void* component, void*) {
                auto* deviceController = il.Invoke(getController, component);
                auto* receiver = il.Invoke(getReceiver, component);
                if (!current || !owned(deviceController) || !owned(receiver)) return;
                void* args[]{receiver};
                if (il.Invoke(current, deviceController) != receiver &&
                    !il.InvokeSetter(bind, deviceController, args)) return;
                if (il.Invoke(current, deviceController) != receiver) return;
                receiverBound = true;
                if (!equipmentDirector || !getClass || !outputCount || !outputAt || !bindingOf || !setController)
                    return;
                auto* asset = il.Invoke(assetOf, equipmentDirector);
                if (!asset || getClass(asset) != timelineAsset) return;
                const auto count = std::clamp(il.ReadValue<int>(outputCount, asset), 0, 4096);
                for (int i = 0; i < count; ++i) {
                    void* index[]{&i};
                    auto* output = il.Invoke(outputAt, asset, index);
                    if (!output) continue;
                    void* track[]{output};
                    auto* value = il.Invoke(bindingOf, equipmentDirector, track);
                    if (!value || getClass(value) != equipmentValue || !owned(value)) continue;
                    void* args[]{deviceController};
                    if (il.InvokeSetter(setController, value, args)) ++equipmentBindings;
                }
            });
        }
        const auto add = [&](void* component, void* klass, unsigned group, bool checkActorRange = false) {
            if (!component || !klass) return;
            auto* get = il.classGetMethod(klass, "get_enabled", 0);
            auto* set = il.classGetMethod(klass, "set_enabled", 1);
            if (!get || !set) return;
            if (void* handle = il.gcNew(component, false)) {
                gates.push_back({handle, get, set, group, checkActorRange});
                available |= 1u << group;
                goboRangeBound |= checkActorRange;
            }
        };
        auto* light = il.FindClass("UnityEngine", "Light");
        auto* lightType = light ? il.classGetMethod(light, "get_type", 0) : nullptr;
        if (lightType) {
            auto* transform = guardWildestGobo || muteCampusCartLight ? il.FindClass("UnityEngine", "Transform") : nullptr;
            auto* componentClass = transform ? il.FindClass("UnityEngine", "Component") : nullptr;
            rangeGetPosition = transform ? il.classGetMethod(transform, "get_position", 0) : nullptr;
            rangeGetDistance = transform ? il.classGetMethod(light, "get_range", 0) : nullptr;
            auto* parent = transform ? il.classGetMethod(transform, "get_parent", 0) : nullptr;
            auto* layers = transform ? il.classGetMethod(light, "get_renderingLayerMask", 0) : nullptr;
            rangeGetTransform = componentClass ? il.classGetMethod(componentClass, "get_transform", 0) : nullptr;
            unsigned cartMatches = 0;
            PhotographyLighting::VisitSceneComponents(il, light, scene, [&](void* component, void* go) {
                const int kind = il.ReadValue<int>(lightType, component, -1);
                const auto name = [&](void* object) {
                    return LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, object));
                };
                bool guard = false;
                if (guardWildestGobo && kind == 0 && parent && layers && rangeGetTransform && rangeGetPosition && rangeGetDistance &&
                    il.ReadValue<uint32_t>(layers, component) == 4 && name(go) == L"Spot Light") {
                    auto* tr = il.Invoke(rangeGetTransform, component);
                    auto* owner = tr ? il.Invoke(parent, tr) : nullptr;
                    auto* group = owner ? il.Invoke(parent, owner) : nullptr;
                    guard = owner && group && name(owner) == L"Gobo_02" && name(group) == L"Gobo";
                }
                const auto index = gates.size();
                add(component, light, kind == 1 ? Directional : Local, guard);
                if (!muteCampusCartLight || kind != 0 || !parent || !rangeGetTransform ||
                    name(go) != L"Spot Light_G") return;
                auto* tr = il.Invoke(rangeGetTransform, component);
                auto* owner = tr ? il.Invoke(parent, tr) : nullptr;
                if (!owner || name(owner) != L"RealLight" || il.Invoke(parent, owner)) return;
                ++cartMatches;
                if (cartMatches == 1 && gates.size() == index + 1) campusCartLight = index;
                else campusCartLight.reset();
            });
        }
        for (const auto& item : std::array{
            std::tuple{"VLB", "VolumetricLightBeamSD", Beam},
            std::tuple{"VLB", "VolumetricLightBeamHD", Beam},
            std::tuple{"", "ProFlare", Flare},
            std::tuple{"Campus.DecalLight", "CampusDecalLight", Projection}}) {
            const auto& [ns, name, group] = item;
            auto* klass = il.FindClass(ns, name);
            PhotographyLighting::VisitSceneComponents(il, klass, scene, [&](void* component, void*) {
                add(component, klass, group);
            }, group == Projection ? environmentScene : 0);
        }
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        auto fieldOf = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
        readField = reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(assembly, "il2cpp_field_get_value"));
        auto* laserClass = il.FindClass("Campus.Live.Equipment.Environment", "LiveLaser");
        auto* laserRenderer = laserClass && fieldOf ? fieldOf(laserClass, "_renderer") : nullptr;
        laserLength = laserClass && fieldOf ? fieldOf(laserClass, "length") : nullptr;
        if (laserRenderer && readField)
            PhotographyLighting::VisitSceneComponents(il, laserClass, scene, [&](void* component, void*) {
                void* renderer = nullptr;
                readField(component, laserRenderer, &renderer);
                add(renderer, il.cRenderer, Laser);
                if (void* handle = il.gcNew(component, false)) lasers.push_back(handle);
            });
        enabled = available;
    }

    void Apply(UnityIl2CppBridge& il, unsigned requested, bool gobo02TrackEnabled,
               const std::vector<std::array<float, 6>>& actorBounds = {}) {
        fog.Apply(il, (requested & (1u << Atmosphere)) != 0);
        enabled = requested & Available();
        liveLasers = 0;
        goboRangeSuppressed = false;
        goboActorDistance = NAN;
        if (laserLength && readField)
            for (auto* handle : lasers) {
                float length = 0;
                if (auto* laser = il.gcTarget(handle)) readField(laser, laserLength, &length);
                if (std::isfinite(length) && length > 0) ++liveLasers;
            }
        for (size_t index = 0; index < gates.size(); ++index) {
            auto& gate = gates[index];
            // The native timeline owns enabled fixtures. Resolve a handle only
            // to enforce an override, evaluate range or undo previous suppression.
            const bool mutedCart = campusCartLight == index && !campusCartLightEnabled;
            const bool mutedGroup = !(enabled & (1u << gate.group));
            if (!gate.suppressed && !gate.checkActorRange && !mutedCart && !mutedGroup) continue;
            auto* component = il.gcTarget(gate.handle);
            if (!component) continue;
            bool outOfRange = false;
            if (gate.checkActorRange && !actorBounds.empty()) {
                if (auto* tr = il.Invoke(rangeGetTransform, component)) {
                    const auto origin = il.ReadValue<std::array<float, 3>>(rangeGetPosition, tr, {NAN, NAN, NAN});
                    const auto distance = ClosestActorDistanceSquared(origin, actorBounds);
                    goboActorDistance = std::sqrt(distance);
                    const auto range = il.ReadValue<float>(rangeGetDistance, component, NAN);
                    outOfRange = std::isfinite(range) && range > 0 && distance > range * range;
                }
            }
            const bool mutedGobo = gate.checkActorRange && !gobo02TrackEnabled;
            const bool suppress = mutedCart || mutedGobo || outOfRange || mutedGroup;
            if (!suppress && !gate.suppressed) continue;
            if (!suppress) {
                void* args[]{&gate.restore};
                if (il.InvokeSetter(gate.set, component, args)) gate.suppressed = false;
                continue;
            }
            const bool current = il.ReadBool(gate.get, component);
            if (!gate.suppressed || current) gate.restore = current;
            bool visible = false;
            void* args[]{&visible};
            if (!current || il.InvokeSetter(gate.set, component, args)) gate.suppressed = true;
            goboRangeSuppressed |= outOfRange && gate.suppressed;
        }
    }
};
}
