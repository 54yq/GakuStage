#pragma once

#include "UnityStageRuntime.hpp"
#include "ActorLayout.hpp"
#include "PhotographyLighting.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {

class StageActorLightLookAt {
    using Vec = std::array<float, 3>;
    using Path = std::vector<std::wstring>;

    struct Source {
        void* transform{};
        float weight{};
    };
    struct Binding {
        Path path;
        int index{};
        void* constraint{};
    };
    struct Target {
        Path virtualPath;
        size_t slot{};
        float verticalOffset{};
        std::vector<Binding> lights;
        void *original{}, *proxyObject{}, *proxyTransform{};
        bool leased{}, following{};
    };

    std::vector<Target> targets;
    void* (*allocate)(void*){};
    void *goClass{}, *ctor{}, *destroy{}, *alive{}, *getTransform{}, *getParent{},
         *getPosition{}, *setPosition{}, *count{}, *getSource{}, *setSource{};
    unsigned failures{};

    static void Free(UnityIl2CppBridge& il, void*& handle) {
        if (handle) il.gcFree(handle);
        handle = nullptr;
    }

    static Path ReadPath(const GakuMotion::jsonlite::Value* value) {
        Path path;
        if (!value || !value->IsArray() || !value->Size() || value->Size() > 16) return path;
        for (const auto& item : value->arrayItems) {
            const auto name = item.AsString("");
            if (name.empty()) return {};
            const auto utf8 = std::u8string_view(reinterpret_cast<const char8_t*>(name.data()), name.size());
            path.push_back(std::filesystem::path(utf8).wstring());
        }
        return path;
    }

    bool Matches(UnityIl2CppBridge& il, void* transform, const Path& path) const {
        for (auto part = path.rbegin(); part != path.rend(); ++part) {
            auto* owner = transform ? il.Invoke(il.mComponentGetGo, transform) : nullptr;
            if (!owner || LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, owner)) != *part)
                return false;
            transform = il.Invoke(getParent, transform);
        }
        return !transform;
    }

    bool Alive(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && il.ReadValue<bool>(alive, nullptr, false, args);
    }

    Source ReadSource(UnityIl2CppBridge& il, void* constraint, int index) const {
        void* args[]{&index};
        if (!constraint || index < 0 || index >= il.ReadValue<int>(count, constraint, 0)) return {};
        return il.ReadValue<Source>(getSource, constraint, {}, args);
    }

    bool ChangeSource(UnityIl2CppBridge& il, void* constraint, int index, Source source, void* transform) const {
        source.transform = transform;
        void* args[]{&index, &source};
        return il.InvokeSetter(setSource, constraint, args) &&
            ReadSource(il, constraint, index).transform == transform;
    }

    bool Resolve(UnityIl2CppBridge& il, void* klass) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* object = il.FindClass("UnityEngine", "Object");
        auto* source = il.FindClass("UnityEngine.Animations", "ConstraintSource");
        goClass = il.FindClass("UnityEngine", "GameObject");
        if (!module || !klass || !transform || !object || !source || !goClass) return false;
        auto valueSize = reinterpret_cast<int32_t(*)(void*, uint32_t*)>(GetProcAddress(module, "il2cpp_class_value_size"));
        uint32_t alignment = 0;
        if (!valueSize || valueSize(source, &alignment) != static_cast<int>(sizeof(Source)) || alignment != alignof(Source))
            return false;
        allocate = reinterpret_cast<decltype(allocate)>(GetProcAddress(module, "il2cpp_object_new"));
        ctor = il.FindMethodWithParams(goClass, ".ctor", 1, "System.String");
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        alive = il.FindMethodWithParams(object, "op_Implicit", 1, "UnityEngine.Object");
        getTransform = il.classGetMethod(goClass, "get_transform", 0);
        getParent = il.classGetMethod(transform, "get_parent", 0);
        getPosition = il.classGetMethod(transform, "get_position", 0);
        setPosition = il.classGetMethod(transform, "set_position", 1);
        count = il.classGetMethod(klass, "get_sourceCount", 0);
        getSource = il.FindMethodWithParams(klass, "GetSource", 1, "Int32");
        setSource = il.FindMethodWithParams(klass, "SetSource", 2, "Int32", "ConstraintSource");
        return allocate && ctor && destroy && alive && getTransform && getParent && getPosition &&
            setPosition && count && getSource && setSource;
    }

    void DestroyProxy(UnityIl2CppBridge& il, Target& target) const {
        if (auto* proxy = target.proxyObject ? il.gcTarget(target.proxyObject) : nullptr) {
            void* args[]{proxy};
            il.Invoke(destroy, nullptr, args);
        }
        Free(il, target.proxyTransform);
        Free(il, target.proxyObject);
    }

    bool MakeProxy(UnityIl2CppBridge& il, Target& target) const {
        auto* name = il.stringNew("GakuStage Actor Light Target");
        auto* proxy = name ? allocate(goClass) : nullptr;
        void* args[]{name};
        if (!proxy || !il.InvokeSetter(ctor, proxy, args)) return false;
        target.proxyObject = il.gcNew(proxy, false);
        auto* transform = il.Invoke(getTransform, proxy);
        target.proxyTransform = transform ? il.gcNew(transform, false) : nullptr;
        if (target.proxyObject && target.proxyTransform) return true;
        if (!target.proxyObject) {
            void* deleteArgs[]{proxy};
            il.Invoke(destroy, nullptr, deleteArgs);
        }
        DestroyProxy(il, target);
        return false;
    }

    bool Restore(UnityIl2CppBridge& il, Target& target) {
        if (!target.leased) return true;
        auto* original = il.gcTarget(target.original);
        auto* proxy = il.gcTarget(target.proxyTransform);
        bool restored = true;
        for (auto& lamp : target.lights) {
            auto* constraint = il.gcTarget(lamp.constraint);
            if (!Alive(il, constraint)) continue;
            auto source = ReadSource(il, constraint, lamp.index);
            if (source.transform == proxy && !ChangeSource(il, constraint, lamp.index, source, original))
                restored = false;
        }
        target.leased = !restored;
        target.following = false;
        return restored;
    }

    bool Attach(UnityIl2CppBridge& il, Target& target, void* proxy) {
        auto* original = il.gcTarget(target.original);
        if (!Alive(il, original)) return false;
        for (const auto& lamp : target.lights) {
            auto* constraint = il.gcTarget(lamp.constraint);
            if (!Alive(il, constraint) || ReadSource(il, constraint, lamp.index).transform != original)
                return false;
        }
        target.leased = true;
        for (const auto& lamp : target.lights) {
            auto* constraint = il.gcTarget(lamp.constraint);
            auto source = ReadSource(il, constraint, lamp.index);
            if (!ChangeSource(il, constraint, lamp.index, source, proxy)) {
                Restore(il, target);
                return false;
            }
        }
        target.following = true;
        return true;
    }

    void Release(UnityIl2CppBridge& il, Target& target) {
        Restore(il, target);
        DestroyProxy(il, target);
        Free(il, target.original);
        for (auto& lamp : target.lights) Free(il, lamp.constraint);
    }

public:
    void Bind(UnityIl2CppBridge& il, int scene, const GakuMotion::jsonlite::Value* config) {
        Reset(il);
        if (!config || !config->IsArray() || !config->Size()) return;
        auto* klass = il.FindClass("UnityEngine.Animations", "LookAtConstraint");
        if (!Resolve(il, klass)) { ++failures; return; }
        for (const auto& row : config->arrayItems) {
            auto path = ReadPath(row.Find("virtualActorPath"));
            auto* lights = row.Find("bindings");
            const float offset = row.FloatPath("verticalOffset", NAN);
            if (path.size() != 2 || path[1] != L"Head" ||
                (path[0] != L"VirtualActor_00" && path[0] != L"VirtualActor_01" && path[0] != L"VirtualActor_02") ||
                !lights || !lights->IsArray() || !lights->Size() || !std::isfinite(offset)) {
                ++failures;
                continue;
            }
            const size_t slot = path[0] == L"VirtualActor_00" ? 0 : path[0] == L"VirtualActor_01" ? 1 : 2;
            Target target{std::move(path), slot, offset};
            size_t certified = 0;
            for (const auto& light : lights->arrayItems) {
                if (light.StringPath("sourcePolicy", "") != "constraintOnly") continue;
                ++certified;
                auto lightPath = ReadPath(light.Find("lightPath"));
                const int index = light.IntPath("sourceIndex", -1);
                if (!lightPath.empty() && index >= 0)
                    target.lights.push_back({std::move(lightPath), index});
            }
            if (!certified) continue;
            bool ambiguous = target.lights.size() != certified;
            PhotographyLighting::VisitSceneComponents(il, klass, scene, [&](void* component, void* owner) {
                auto* transform = il.Invoke(getTransform, owner);
                for (auto& lamp : target.lights) {
                    if (!Matches(il, transform, lamp.path)) continue;
                    auto original = ReadSource(il, component, lamp.index);
                    if (lamp.constraint || !original.transform || !Matches(il, original.transform, target.virtualPath) ||
                        (target.original && il.gcTarget(target.original) != original.transform)) {
                        ambiguous = true;
                        continue;
                    }
                    if (!target.original) target.original = il.gcNew(original.transform, false);
                    lamp.constraint = il.gcNew(component, false);
                }
            });
            if (ambiguous || !target.original ||
                std::any_of(target.lights.begin(), target.lights.end(), [](const auto& lamp) { return !lamp.constraint; })) {
                Release(il, target);
                ++failures;
                continue;
            }
            targets.push_back(std::move(target));
        }
    }

    void Update(UnityIl2CppBridge& il, const std::array<void*, nativeActorSlots>& heads) {
        for (auto& target : targets) {
            auto* head = heads[target.slot];
            if (!Alive(il, head)) {
                if (!Restore(il, target)) ++failures;
                continue;
            }
            auto position = il.ReadValue<Vec>(getPosition, head, {NAN, NAN, NAN});
            position[1] += target.verticalOffset;
            if (!std::all_of(position.begin(), position.end(), [](float n) { return std::isfinite(n); })) continue;
            if (!target.proxyObject && !MakeProxy(il, target)) { ++failures; continue; }
            auto* proxy = il.gcTarget(target.proxyTransform);
            const auto previous = il.ReadValue<Vec>(getPosition, proxy, {NAN, NAN, NAN});
            if (previous != position) {
                void* args[]{position.data()};
                if (!il.InvokeSetter(setPosition, proxy, args)) { ++failures; continue; }
            }
            if (!target.following && (!Restore(il, target) || !Attach(il, target, proxy))) ++failures;
        }
    }

    void Reset(UnityIl2CppBridge& il) {
        for (auto& target : targets) Release(il, target);
        targets.clear();
        failures = 0;
    }

    size_t Ready() const { return targets.size(); }
    size_t Following() const {
        return std::count_if(targets.begin(), targets.end(), [](const auto& row) { return row.following; });
    }
    unsigned Failures() const { return failures; }
};

}
