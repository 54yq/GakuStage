#pragma once
#include "NativeRigMask.hpp"
#include "UnityStageRuntime.hpp"
#include "NativeVocalMotion.hpp"
#include <type_traits>

namespace GakuStage::RigMask {

// Only instantiated motion definitions own a mask. Both the source definition
// and its AnimationClip stay untouched, including when the bundle is shared.
class Runtime {
    using IL = UnityIl2CppBridge;
    void* (*field)(void*,const char*){};
    void* (*objectClass)(void*){};
    void* (*allocate)(void*){};
    void* (*fromType)(void*){};
    void* (*element)(void*){};
    void* (*fieldType)(void*){};
    int (*typeCode)(void*){};
    bool (*valueType)(void*){};
    void (*read)(void*,void*,void*){};
    void (*write)(void*,void*,void*){};
    void* (*makeString)(const wchar_t*,int){};
    void *animation{}, *base{}, *bindings{}, *mask{}, *maskClass{}, *stringClass{};
    void *getAt{}, *setAt{}, *clip{};
    void *copy{}, *destroy{}, *ctor{}, *setCount{}, *setPath{}, *setActive{}, *getActive{}, *getPath{};

    void* Ref(void* object, void* key) const {
        void* result{};
        if (object && key) read(object,key,&result);
        return result;
    }
    void* ClassOf(void* key) const { return key ? fromType(fieldType(key)) : nullptr; }

    bool Inspect(IL& il, void* data, Kind kind, Plan& plan, std::vector<int>& keep) const {
        auto* collection=Ref(data,bindings);
        if (!collection) return false;
        auto* klass=objectClass(collection);
        const bool array=typeCode(il.classGetType(klass))==0x1d;
        auto* item=array ? getAt
                         : il.FindMethodWithParams(klass,"get_Item",1,"Int32");
        const auto count=array ? il.arrayLength(collection) :
            static_cast<uintptr_t>(il.ReadValue<int>(il.classGetMethod(klass,"get_Count",0),collection,-1));
        if (!item || count>8192) return false;
        void *rowClass{}, *path{}, *name{}, *type{};
        for (int i=0; i<static_cast<int>(count); ++i) {
            void* args[]{&i};
            auto* row=il.Invoke(item,collection,args);
            if (!row) return false;
            if (!rowClass) {
                rowClass=objectClass(row);
                path=field(rowClass,"path");
                name=field(rowClass,"name");
                type=field(rowClass,"type");
                if (ClassOf(path)!=stringClass || ClassOf(name)!=stringClass || ClassOf(type)!=stringClass)
                    return false;
            }
            if (rowClass!=objectClass(row)) return false;
            const auto label=LiveBundleMountRunner::ReadString(Ref(row,name));
            const auto bindingPath=LiveBundleMountRunner::ReadString(Ref(row,path));
            const auto bindingType=LiveBundleMountRunner::ReadString(Ref(row,type));
            plan.Include(kind,bindingType,bindingPath,label);
            if (!Suppress(kind,bindingType,bindingPath,label)) keep.push_back(i);
        }
        return true;
    }

    bool FilterBindings(IL& il,void* clonedData,const std::vector<int>& keep) const {
        auto* rows=Ref(clonedData,bindings);
        if (!getAt || !setAt || !il.arrayNew || !rows || typeCode(il.classGetType(objectClass(rows)))!=0x1d)
            return false;
        auto* rowClass=element(objectClass(rows));
        auto* filtered=rowClass ? il.arrayNew(rowClass,keep.size()) : nullptr;
        if (!filtered) return false;
        int index=0;
        for (int from : keep) {
            if (static_cast<uintptr_t>(from)>=il.arrayLength(rows)) return false;
            void* getArgs[]{&from};
            void* setArgs[]{il.Invoke(getAt,rows,getArgs),&index};
            if (!setArgs[0] || !il.InvokeSetter(setAt,filtered,setArgs)) return false;
            ++index;
        }
        write(clonedData,bindings,filtered);
        return Ref(clonedData,bindings)==filtered;
    }

    bool Populate(IL& il, void* instance, const Plan& plan) const {
        auto count=static_cast<int>(plan.active.size());
        void* args[]{&count};
        if (!il.InvokeSetter(setCount,instance,args)) return false;
        int index=0;
        for (const auto& [path,active] : plan.active) {
            bool enabled=active;
            void* pathArgs[]{&index,makeString(path.data(),static_cast<int>(path.size()))};
            void* activeArgs[]{&index,&enabled};
            if (!pathArgs[1] || !il.InvokeSetter(setPath,instance,pathArgs) ||
                !il.InvokeSetter(setActive,instance,activeArgs) ||
                il.ReadValue<bool>(getActive,instance,!active,activeArgs)!=active ||
                LiveBundleMountRunner::ReadString(il.Invoke(getPath,instance,pathArgs))!=path)
                return false;
            ++index;
        }
        return true;
    }
public:
    bool Resolve(IL& il, HMODULE module) {
        auto bind=[&](auto& api,const char* key) {
            api=reinterpret_cast<std::remove_reference_t<decltype(api)>>(GetProcAddress(module,key));
            return api!=nullptr;
        };
        if (!module || !bind(field,"il2cpp_class_get_field_from_name") ||
            !bind(objectClass,"il2cpp_object_get_class") || !bind(allocate,"il2cpp_object_new") ||
            !bind(fromType,"il2cpp_class_from_type") || !bind(fieldType,"il2cpp_field_get_type") ||
            !bind(element,"il2cpp_class_get_element_class") ||
            !bind(typeCode,"il2cpp_type_get_type") || !bind(valueType,"il2cpp_class_is_valuetype") ||
            !bind(read,"il2cpp_field_get_value") || !bind(write,"il2cpp_field_set_value_object") ||
            !bind(makeString,"il2cpp_string_new_utf16")) return false;
        auto* motion=il.FindClass("VL","MotionDefine");
        animation=il.FindClass("VL","AnimationData");
        maskClass=il.FindClass("UnityEngine","AvatarMask");
        stringClass=il.FindClass("System","String");
        auto* object=il.FindClass("UnityEngine","Object");
        if (!motion || !animation || !maskClass || !stringClass || !object || valueType(animation)) return false;
        base=field(motion,"baseAnimation");
        clip=field(animation,"clip");
        auto* array=il.FindClass("System","Array");
        if (!array || !clip) return false;
        getAt=NativeVocalMotion::ArrayMethod(il,array,"GetValue",1);
        setAt=NativeVocalMotion::ArrayMethod(il,array,"SetValue",2);
        mask=field(animation,"mask");
        bindings=field(animation,"bindings");
        if (ClassOf(base)!=animation || ClassOf(mask)!=maskClass ||
            !ClassOf(bindings) || valueType(ClassOf(bindings))) return false;
        copy=il.FindMethodWithParams(object,"Instantiate",1,"UnityEngine.Object");
        destroy=il.FindMethodWithParams(object,"Destroy",1,"UnityEngine.Object");
        ctor=il.classGetMethod(maskClass,".ctor",0);
        setCount=il.classGetMethod(maskClass,"set_transformCount",1);
        setPath=il.classGetMethod(maskClass,"SetTransformPath",2);
        setActive=il.classGetMethod(maskClass,"SetTransformActive",2);
        getActive=il.classGetMethod(maskClass,"GetTransformActive",1);
        getPath=il.classGetMethod(maskClass,"GetTransformPath",1);
        return getAt!=nullptr;
    }

    void Release(IL& il,void* handle) const {
        if (!handle) return;
        if (auto* obj=il.gcTarget(handle)) {
            void* args[]{obj};
            il.Invoke(destroy,nullptr,args);
        }
        il.gcFree(handle);
    }

    // On success no clone is returned when the artist authored no conflicting keys.
    bool Create(IL& il,void* source,Kind kind,void*& clonePin,void*& maskPin) const {
        auto* data=Ref(source,base);
        Plan plan;
        std::vector<int> keep;
        if (!data || objectClass(data)!=animation || !Inspect(il,data,kind,plan,keep)) return false;
        if (!plan.changed) return true;
        if (!copy || !destroy || !ctor || !setCount || !setPath || !setActive ||
            !getActive || !getPath || !setAt || Ref(data,mask)) return false;
        void* args[]{source};
        auto* clone=il.Invoke(copy,nullptr,args);
        if (!clone || clone==source) return false;
        clonePin=il.gcNew(clone,false);
        if (!clonePin) {
            void* cleanup[]{clone};
            il.Invoke(destroy,nullptr,cleanup);
            return false;
        }
        auto* clonedData=Ref(clone,base);
        if (!clonedData || clonedData==data || objectClass(clonedData)!=animation ||
            !Ref(data,clip) || Ref(data,clip)!=Ref(clonedData,clip) || !FilterBindings(il,clonedData,keep)) return false;
        auto* instance=allocate(maskClass);
        if (!instance || !il.InvokeSetter(ctor,instance,nullptr)) return false;
        maskPin=il.gcNew(instance,false);
        if (!maskPin) {
            void* cleanup[]{instance};
            il.Invoke(destroy,nullptr,cleanup);
            return false;
        }
        if (!Populate(il,instance,plan)) return false;
        write(clonedData,mask,instance);
        return Ref(clonedData,mask)==instance && !Ref(data,mask);
    }
};
}
