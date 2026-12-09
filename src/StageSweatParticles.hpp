#pragma once

#include "ActorLayout.hpp"
#include "UnityStageRuntime.hpp"
#include <cwctype>

namespace GakuStage {

class StageSweatParticles {
    struct Source {
        void* transform{};
        float weight{};
    };
    struct ConstraintApi {
        void *count{}, *get{}, *set{};
    };
    struct Binding {
        void *constraint{}, *original{}, *replacement{};
        size_t api{}, slot{};
        int index{};
        std::wstring bone;
    };

    std::array<ConstraintApi, 3> api{};
    std::vector<Binding> bindings;
    std::array<void*, nativeActorSlots> actorRoots{};
    void *parent{}, *findChildren{}, *transformType{}, *alive{};

    static std::wstring Name(UnityIl2CppBridge& il, void* object) {
        return LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, object));
    }

    bool Alive(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && il.ReadValue<bool>(alive, nullptr, false, args);
    }

    static void Free(UnityIl2CppBridge& il, void*& handle) {
        if (handle) il.gcFree(std::exchange(handle, nullptr));
    }

    Source ReadSource(UnityIl2CppBridge& il, const Binding& binding, void* constraint) const {
        int index = binding.index;
        void* args[]{&index};
        return il.ReadValue<Source>(api[binding.api].get, constraint, {}, args);
    }

    bool WriteSource(UnityIl2CppBridge& il, const Binding& binding, void* constraint, Source source) const {
        int index = binding.index;
        void* args[]{&index, &source};
        return il.InvokeSetter(api[binding.api].set, constraint, args) &&
            ReadSource(il, binding, constraint).transform == source.transform;
    }

    void Restore(UnityIl2CppBridge& il, Binding& binding) const {
        if (!binding.replacement) return;
        auto* constraint = il.gcTarget(binding.constraint);
        if (Alive(il, constraint)) {
            auto source = ReadSource(il, binding, constraint);
            if (source.transform == il.gcTarget(binding.replacement)) {
                source.transform = il.gcTarget(binding.original);
                WriteSource(il, binding, constraint, source);
            }
        }
        Free(il, binding.replacement);
    }

    static bool HasSweatName(std::wstring name) {
        std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) {
            return static_cast<wchar_t>(std::towlower(c));
        });
        return name.find(L"sweat") != std::wstring::npos;
    }

    bool IsSweatAnchor(UnityIl2CppBridge& il, void* anchor, void* owner) const {
        auto* transform = anchor;
        bool sweat = false;
        for (int level = 0; transform && level < 12; ++level) {
            auto name = Name(il, il.Invoke(il.mComponentGetGo, transform));
            if (name == L"ParticleSystem") {
                if (sweat || transform == anchor) return sweat;
                // Some timelines put the face anchors directly below ParticleSystem.
                bool includeInactive = true;
                void* args[]{il.gcTarget(transformType), &includeInactive};
                auto* nodes = il.Invoke(findChildren, owner, args);
                auto* pinned = nodes ? il.gcNew(nodes, true) : nullptr;
                if (!pinned) return false;
                auto** items = reinterpret_cast<void**>(static_cast<char*>(nodes) + 32);
                for (uintptr_t i = 0, count = il.arrayLength(nodes); i < count && !sweat; ++i)
                    sweat = HasSweatName(Name(il, items[i]));
                Free(il, pinned);
                return sweat;
            }
            sweat |= HasSweatName(std::move(name));
            transform = il.Invoke(parent, transform);
        }
        return false;
    }

public:
    template<class VisitScene>
    void Bind(UnityIl2CppBridge& il, VisitScene visit) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* object = il.FindClass("UnityEngine", "Object");
        auto* sourceClass = il.FindClass("UnityEngine.Animations", "ConstraintSource");
        if (!module || !transform || !go || !object || !sourceClass) return;
        const auto size = reinterpret_cast<int32_t(*)(void*, uint32_t*)>(
            GetProcAddress(module, "il2cpp_class_value_size"));
        uint32_t alignment{};
        if (!size || size(sourceClass, &alignment) != sizeof(Source) || alignment != alignof(Source)) return;
        parent = il.classGetMethod(transform, "get_parent", 0);
        auto* getTransform = il.classGetMethod(go, "get_transform", 0);
        findChildren = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        alive = il.FindMethodWithParams(object, "op_Implicit", 1, "UnityEngine.Object");
        auto* type = il.typeGetObject(il.classGetType(transform));
        if (!parent || !getTransform || !findChildren || !alive || !type) return;
        transformType = il.gcNew(type, false);
        if (!transformType) return;

        constexpr std::array names{"PositionConstraint", "ParentConstraint", "RotationConstraint"};
        for (size_t kind = 0; kind < names.size(); ++kind) {
            auto* klass = il.FindClass("UnityEngine.Animations", names[kind]);
            if (!klass) continue;
            api[kind] = {il.classGetMethod(klass, "get_sourceCount", 0),
                         il.FindMethodWithParams(klass, "GetSource", 1, "Int32"),
                         il.FindMethodWithParams(klass, "SetSource", 2, "Int32", "ConstraintSource")};
            const auto& methods = api[kind];
            if (!methods.count || !methods.get || !methods.set) continue;
            visit(klass, [&](void* constraint, void* owner) {
                if (!IsSweatAnchor(il, il.Invoke(getTransform, owner), owner)) return;
                const int count = il.ReadValue<int>(methods.count, constraint);
                for (int index = 0; index < count; ++index) {
                    Binding binding{nullptr, nullptr, nullptr, kind, 0, index, {}};
                    auto* source = ReadSource(il, binding, constraint).transform;
                    if (!source) continue;
                    auto bone = Name(il, il.Invoke(il.mComponentGetGo, source));
                    if (bone == L"Head") {
                        binding.bone = std::move(bone);
                    } else if (bone == L"HeadFace") {
                        binding.bone = L"Head_Face";
                    } else if (bone.starts_with(L"Opt_Loc_")) {
                        binding.bone = bone.substr(4);
                    } else {
                        continue;
                    }
                    bool found = false;
                    for (int depth = 0; source && depth < 4; ++depth) {
                        source = il.Invoke(parent, source);
                        const auto label = Name(il, il.Invoke(il.mComponentGetGo, source));
                        if (label.size() != 15 || !label.starts_with(L"VirtualActor_0") ||
                            label.back() < L'0' || label.back() >= L'0' + nativeActorSlots)
                            continue;
                        binding.slot = label.back() - L'0';
                        found = true;
                        break;
                    }
                    if (!found) continue;
                    binding.constraint = il.gcNew(constraint, false);
                    binding.original = il.gcNew(ReadSource(il, binding, constraint).transform, false);
                    if (binding.constraint && binding.original) bindings.push_back(std::move(binding));
                    else {
                        Free(il, binding.constraint);
                        Free(il, binding.original);
                    }
                }
            });
        }
    }

    void Update(UnityIl2CppBridge& il, const std::array<void*, nativeActorSlots>& roots,
                const std::array<void*, nativeActorSlots>& heads) {
        if (bindings.empty()) return;
        for (size_t slot = 0; slot < roots.size(); ++slot) {
            auto* previous = actorRoots[slot] ? il.gcTarget(actorRoots[slot]) : nullptr;
            if (roots[slot] == previous) continue;
            Free(il, actorRoots[slot]);
            for (auto& binding : bindings)
                if (binding.slot == slot) Restore(il, binding);
            if (!roots[slot] || !(actorRoots[slot] = il.gcNew(roots[slot], false))) continue;
            auto* owner = il.Invoke(il.mComponentGetGo, roots[slot]);
            bool includeInactive = true;
            void* args[]{il.gcTarget(transformType), &includeInactive};
            auto* array = owner ? il.Invoke(findChildren, owner, args) : nullptr;
            auto* pinned = array ? il.gcNew(array, true) : nullptr;
            for (auto& binding : bindings) {
                if (binding.slot != slot) continue;
                auto* target = binding.bone == L"Head" ? heads[slot] : nullptr;
                if (!target && pinned) {
                    auto** items = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
                    for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
                        if (Name(il, items[i]) != binding.bone) continue;
                        target = items[i];
                        break;
                    }
                }
                auto* constraint = il.gcTarget(binding.constraint);
                if (!target || !Alive(il, constraint)) continue;
                auto original = ReadSource(il, binding, constraint);
                if (original.transform != il.gcTarget(binding.original)) continue;
                auto* handle = il.gcNew(target, false);
                if (!handle) continue;
                auto source = original;
                source.transform = target;
                if (WriteSource(il, binding, constraint, source))
                    binding.replacement = handle;
                else {
                    WriteSource(il, binding, constraint, original);
                    Free(il, handle);
                }
            }
            Free(il, pinned);
        }
    }

    size_t Ready() const { return bindings.size(); }
    size_t Following() const {
        return std::count_if(bindings.begin(), bindings.end(),
            [](const Binding& binding) { return binding.replacement != nullptr; });
    }

    void Clear(UnityIl2CppBridge& il) {
        for (auto& binding : bindings) {
            Restore(il, binding);
            Free(il, binding.constraint);
            Free(il, binding.original);
        }
        bindings.clear();
        for (auto& root : actorRoots) Free(il, root);
        Free(il, transformType);
    }
};

} // namespace GakuStage
