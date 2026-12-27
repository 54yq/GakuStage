#pragma once

#include "UnityStageRuntime.hpp"
#include <array>
#include <cmath>

namespace GakuStage {

// Original Live scenes keep the virtual actor active. Its empty Head source
// would otherwise let the constraint put the anchor back at its rest position
// between a seek and rendering. Borrow just that source while the slot is bound.
class StageHeadLightConstraint {
    friend struct DirectHeadLightTest;
    using Vec = std::array<float,3>;
    struct Source {
        void* transform{};
        float weight{};
    };
    void *constraint{}, *replacement{};
    void *count{}, *get{}, *set{}, *active{}, *enabled{}, *weight{}, *axes{}, *offset{};

    static void Free(UnityIl2CppBridge& il, void*& handle) {
        if (handle) il.gcFree(handle);
        handle = nullptr;
    }
    Source Read(UnityIl2CppBridge& il, void* item) const {
        int index = 0;
        void* args[]{&index};
        return il.ReadValue<Source>(get, item, {nullptr,NAN}, args);
    }
    bool Write(UnityIl2CppBridge& il, void* item, Source value) const {
        int index = 0;
        void* args[]{&index,&value};
        if (!il.InvokeSetter(set, item, args)) return false;
        const auto result = Read(il, item);
        return result.transform == value.transform && result.weight == value.weight;
    }
    bool FullTranslation(UnityIl2CppBridge& il, void* item, Source source, float offsetY) const {
        if (source.weight != 1.f || !std::isfinite(offsetY) ||
            !il.ReadBool(active,item) || !il.ReadBool(enabled,item) ||
            il.ReadValue<float>(weight,item) != 1.f || il.ReadValue<int>(axes,item) != 7) return false;
        const auto delta = il.ReadValue<Vec>(offset,item,{NAN,NAN,NAN});
        return delta[0] == 0.f && std::abs(delta[1]-offsetY) < .00001f && delta[2] == 0.f;
    }
public:
    void Bind(UnityIl2CppBridge& il, void* owner) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto* type = il.FindClass("UnityEngine.Animations", "PositionConstraint");
        auto* source = il.FindClass("UnityEngine.Animations", "ConstraintSource");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        if (!module || !type || !source || !go || !owner || !il.gcNew || !il.gcTarget || !il.gcFree) return;
        auto size = reinterpret_cast<int32_t(*)(void*,uint32_t*)>(GetProcAddress(module,"il2cpp_class_value_size"));
        uint32_t alignment{};
        if (!size || size(source,&alignment) != sizeof(Source) || alignment != alignof(Source)) return;
        auto* find = il.FindMethodWithParams(go,"GetComponent",1,"System.Type");
        void* args[]{il.typeGetObject(il.classGetType(type))};
        auto* item = find && args[0] ? il.Invoke(find,owner,args) : nullptr;
        if (!item) return;
        count = il.classGetMethod(type,"get_sourceCount",0);
        get = il.FindMethodWithParams(type,"GetSource",1,"Int32");
        set = il.FindMethodWithParams(type,"SetSource",2,"Int32","ConstraintSource");
        active = il.classGetMethod(type,"get_constraintActive",0);
        enabled = il.classGetMethod(type,"get_isActiveAndEnabled",0);
        weight = il.classGetMethod(type,"get_weight",0);
        axes = il.classGetMethod(type,"get_translationAxis",0);
        offset = il.classGetMethod(type,"get_translationOffset",0);
        if (count && get && active && enabled && weight && axes && offset)
            constraint = il.gcNew(item,false);
    }

    // A Stage-supplied source can also equal the displayed head. It must stay
    // on the fallback path until the native actor takes ownership.
    bool Native(UnityIl2CppBridge& il, void* head, float offsetY) const {
        if (!head || !constraint || (replacement && il.gcTarget(replacement) == head)) return false;
        auto* item = il.gcTarget(constraint);
        if (!item || il.ReadValue<int>(count,item,-1) != 1) return false;
        const auto source = Read(il,item);
        return source.transform == head && FullTranslation(il,item,source,offsetY);
    }

    bool Sync(UnityIl2CppBridge& il, void* head, float offsetY) {
        if (!constraint || !set) return false;
        auto* item = il.gcTarget(constraint);
        if (!item || il.ReadValue<int>(count,item,-1) != 1) return false;
        auto source = Read(il,item);
        if (!std::isfinite(source.weight)) return false;
        auto* previous = replacement ? il.gcTarget(replacement) : nullptr;
        const bool ours = previous && source.transform == previous;
        if (!ours) Free(il,replacement);
        if (source.transform && !ours) return false;
        const bool follow = head && FullTranslation(il,item,source,offsetY);
        if (follow && ours && previous == head) return true;
        if (ours) {
            // Restore only our own transform, preserving any animated source weight.
            if (!Write(il,item,{nullptr,source.weight})) return false;
            Free(il,replacement);
        }
        if (!follow) return false;
        auto* handle = il.gcNew(head,false);
        if (!handle) return false;
        if (!Write(il,item,{head,source.weight})) {
            const auto actual = Read(il,item);
            if (actual.transform == head) Write(il,item,{nullptr,actual.weight});
            il.gcFree(handle);
            return false;
        }
        replacement = handle;
        return true;
    }
    bool Bound() const { return replacement != nullptr; }
    void Reset(UnityIl2CppBridge& il) {
        if (replacement) Sync(il,nullptr,0.f);
        Free(il,replacement);
        Free(il,constraint);
    }
};

}
