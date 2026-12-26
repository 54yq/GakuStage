#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {

// The singer owns the whole face declaration (including the clip and
// bindings). Only the stage-local ScriptableObject clone may be changed.
// The timeline asset is restored before that clone is released.
class NativeVocalMotion {
    using Getter = void* (*)(void*,void*);
    using Setter = void (*)(void*,void*,void*);
    Getter get{};
    Setter set{};
    void* (*field)(void*,const char*){};
    void* (*klass)(void*){};
    void* (*element)(void*){};
    void *copy{}, *destroy{}, *face{}, *base{}, *clip{}, *bindings{};
    void *getAt{}, *setAt{}, *stringClass{};
    int (*rank)(void*){};
    bool IsArray(void* item) const { return item && rank(klass(item)) == 1; }
    void* AsArray(UnityIl2CppBridge& il, void* item) const {
        if (!item || IsArray(item)) return item;
        auto* result = il.Invoke(il.classGetMethod(klass(item),"ToArray",0),item);
        return IsArray(result) ? result : nullptr;
    }
    bool Replace(UnityIl2CppBridge& il, void* owner, void* key, void* newer) const {
        auto* previous = get(key,owner);
        if (!previous) return false;
        if (IsArray(previous)) {
            if (klass(previous) != klass(newer)) return false;
            set(owner,key,newer);
            return get(key,owner)==newer;
        }
        auto* kind = klass(previous);
        auto* clear = il.classGetMethod(kind,"Clear",0);
        auto* append = il.classGetMethod(kind,"AddRange",1);
        if (!clear || !append || !il.InvokeSetter(clear,previous,nullptr)) return false;
        void* args[]{newer};
        return il.InvokeSetter(append,previous,args);
    }
public:
    static void* ArrayMethod(UnityIl2CppBridge& il, void* array, const char* name, unsigned count) {
        // GetValue(Int32[]) and GetValue(Int32) have the same name and arity.
        auto freeText = reinterpret_cast<void(*)(void*)>(GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"),"il2cpp_free"));
        if (!freeText || !il.classGetMethods || !il.methodGetParamCount || !il.methodGetParam ||
            !il.methodGetName || !il.typeGetName) return nullptr;
        void* iter = nullptr;
        while (auto* method = il.classGetMethods(array,&iter)) {
            if (il.methodGetParamCount(method) != count || std::strcmp(il.methodGetName(method), name)) continue;
            auto* type = il.typeGetName(il.methodGetParam(method,count-1));
            if (!type) continue;
            const bool exact = !std::strcmp(type,"System.Int32");
            freeText(type);
            if (exact) return method;
        }
        return nullptr;
    }

private:
    // Old AnimationData sometimes declares four skinned meshes while the
    // shipped clip already drives 84 VLActorFaceModel weights. Repair only
    // the exact legacy layout, in the cloned object. Never author keyframes.
    bool Normalize(UnityIl2CppBridge& il, void* data) const {
        auto* rows = AsArray(il,get(bindings, data));
        auto* rowClass = IsArray(rows) ? element(klass(rows)) : nullptr;
        if (!rowClass || il.arrayLength(rows) != 12) return true;
        auto* path = field(rowClass,"path");
        auto* type = field(rowClass,"type");
        auto* name = field(rowClass,"name");
        auto* properties = field(rowClass,"properties");
        if (!getAt || !setAt || !path || !type || !name || !properties) return false;
        std::vector<void*> keep;
        void* legacy = nullptr;
        unsigned seen = 0;
        constexpr std::wstring_view paths[] = {L"Root_Face/Geo_Brow",L"Root_Face/Geo_Eye",
                                               L"Root_Face/Geo_Iris",L"Root_Face/Geo_Mouth"};
        constexpr size_t sizes[] = {20,19,2,43};
        for (int index = 0; index < 12; ++index) {
            void* args[]{&index};
            auto* row = il.Invoke(getAt, rows, args);
            if (!row || klass(row) != rowClass) return false;
            const auto label = LiveBundleMountRunner::ReadString(get(path,row));
            if (label == L"Root_Face") return true;
            const auto it = std::find(std::begin(paths), std::end(paths), label);
            if (it == std::end(paths)) { keep.push_back(row); continue; }
            const auto part = it - std::begin(paths);
            auto* props = AsArray(il,get(properties, row));
            if (LiveBundleMountRunner::ReadString(get(type,row)) != L"UnityEngine.SkinnedMeshRenderer" ||
                !IsArray(props) || element(klass(props)) != stringClass || il.arrayLength(props) != sizes[part]) return false;
            seen |= 1u << part;
            legacy = row;
        }
        if (!seen) return true;
        if (seen != 15 || keep.size() != 8 || !legacy) return false;
        auto* normalized = il.arrayNew(rowClass,9);
        auto* weights = il.arrayNew(stringClass,84);
        if (!normalized || !weights) return false;
        for (int index = 0; index < 84; ++index) {
            auto property = "blendShapeWeights.w" + std::to_string(index / 16) + ".w" + std::to_string(index % 16);
            void* args[]{il.stringNew(property.c_str()), &index};
            if (!args[0] || !il.InvokeSetter(setAt,weights,args)) return false;
        }
        set(legacy,name,il.stringNew("Root_Face"));
        set(legacy,path,il.stringNew("Root_Face"));
        set(legacy,type,il.stringNew("VL.FaceSystem.VLActorFaceModel"));
        if (!Replace(il,legacy,properties,weights)) return false;
        keep.push_back(legacy);
        for (int index=0; index<9; ++index) {
            void* args[]{keep[index], &index};
            if (!il.InvokeSetter(setAt,normalized,args)) return false;
        }
        return Replace(il,data,bindings,normalized);
    }

public:
    bool Resolve(UnityIl2CppBridge& il, void* motion) {
        const auto module = GetModuleHandleW(L"GameAssembly.dll");
        get = reinterpret_cast<Getter>(GetProcAddress(module,"il2cpp_field_get_value_object"));
        set = reinterpret_cast<Setter>(GetProcAddress(module,"il2cpp_field_set_value_object"));
        field = reinterpret_cast<decltype(field)>(GetProcAddress(module,"il2cpp_class_get_field_from_name"));
        klass = reinterpret_cast<decltype(klass)>(GetProcAddress(module,"il2cpp_object_get_class"));
        element = reinterpret_cast<decltype(element)>(GetProcAddress(module,"il2cpp_class_get_element_class"));
        rank = reinterpret_cast<decltype(rank)>(GetProcAddress(module,"il2cpp_class_get_rank"));
        auto* object = il.FindClass("UnityEngine","Object");
        auto* animation = il.FindClass("VL","AnimationData");
        auto* array = il.FindClass("System","Array");
        stringClass = il.FindClass("System","String");
        if (!get || !set || !field || !klass || !element || !rank || !object || !animation || !array ||
            !stringClass || !il.arrayNew || !il.arrayLength || !motion) return false;
        copy = il.FindMethodWithParams(object,"Instantiate",1,"UnityEngine.Object");
        destroy = il.FindMethodWithParams(object,"Destroy",1,"UnityEngine.Object");
        getAt = ArrayMethod(il,array,"GetValue",1);
        setAt = ArrayMethod(il,array,"SetValue",2);
        face = field(motion,"faceAnimation");
        base = field(motion,"baseAnimation");
        clip = field(animation,"clip");
        bindings = field(animation,"bindings");
        return copy && destroy && face && base && clip && bindings;
    }

    void Release(UnityIl2CppBridge& il, void* clone) const {
        if (!clone) return;
        void* args[]{clone};
        il.Invoke(destroy,nullptr,args);
    }

    void* Compose(UnityIl2CppBridge& il, void* authored, void* singer) const {
        if (!authored || !singer) return nullptr;
        auto* source = get(face,singer);
        auto* nativeClip = source ? get(clip,source) : nullptr;
        auto* body = get(base,authored);
        auto* nativeBody = body ? get(clip,body) : nullptr;
        if (!nativeClip || !nativeBody) return nullptr;
        // Instantiate the singer so stale binding metadata is private. Restore
        // *all* non-facial fields by using an authored clone as the result.
        void* args[]{authored};
        auto* result = il.Invoke(copy,nullptr,args);
        if (!result || result == authored) return nullptr;
        auto* sourceRows = get(bindings,source);
        bool valid = sourceRows != nullptr;
        void* donorCopy = nullptr;
        auto* rows = AsArray(il,sourceRows);
        if (valid && rows && il.arrayLength(rows)==12) {
            void* donorArgs[]{singer};
            donorCopy = il.Invoke(copy,nullptr,donorArgs);
            if (donorCopy == singer) donorCopy = nullptr;
            auto* fresh = donorCopy ? get(face,donorCopy) : nullptr;
            valid = fresh && fresh != source && get(bindings,fresh) != sourceRows && Normalize(il,fresh);
            source = fresh;
        }
        if (valid) {
            set(result,face,source);
            auto* composed = get(face,result);
            auto* baseData = get(base,result);
            valid = composed && get(clip,composed)==nativeClip && baseData && get(clip,baseData)==nativeBody;
        }
        Release(il,donorCopy);
        if (valid) return result;
        Release(il,result);
        return nullptr;
    }
};
}
