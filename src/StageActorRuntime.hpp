#pragma once
#include "StageActorParameters.hpp"

namespace GakuStage {
// Shared only at the boundaries of a pose. The Live director owns its
// animation graph, whereas a motion package supplies its own body tracks.
struct StageActorRuntime {
    using IL=UnityIl2CppBridge;
    uint64_t aoRefreshes{}, resets{};
    void* alive{};
    bool initialized{};
    void Resolve(IL& il){
        if(initialized) return;
        initialized=true;
        auto* obj=il.FindClass("UnityEngine","Object");
        alive=obj?il.FindMethodWithParams(obj,"op_Implicit",1,"UnityEngine.Object"):nullptr;
        aoReflect=actor_parameter_probe::Reflection{};
        aoType=il.FindClass("VL","VLActorAO");
        aoUpdate=aoType?il.classGetMethod(aoType,"OnLateUpdate",0):nullptr;
        aoRefreshes=0;
    }
    void *aoType{},*aoUpdate{};
    actor_parameter_probe::Reflection aoReflect;
    void* ActorAO(IL& il,void* controller){
        Resolve(il);
        if(!alive || !aoUpdate || !controller || !aoReflect.objectClass) return nullptr;
        auto* ao=aoReflect.Object(controller,"_actorAO");
        if(!ao || aoReflect.objectClass(ao)!=aoType) return nullptr;
        void* args[]{ao};
        return il.ReadValue<bool>(alive,nullptr,false,args) ? ao : nullptr;
    }
    void RefreshAO(IL& il,void* controller){
        auto* ao=ActorAO(il,controller);
        if(!ao) return;
        if(il.InvokeSetter(aoUpdate,ao,nullptr)) ++aoRefreshes;
        else aoUpdate=nullptr;
    }

    bool Reset(IL& il,void* animation,void* reset){
        if(!animation || !reset || !il.InvokeSetter(reset,animation,nullptr)) return false;
        ++resets;
        return true;
    }
    // Cache metadata only. Players and graph handles may change on any sample.
    static const actor_parameter_probe::Reflection& GraphReflection(){
        static thread_local actor_parameter_probe::Reflection api;
        if(!api.objectClass || !api.getField || !api.readField)
            api=actor_parameter_probe::Reflection{};
        return api;
    }
    static int ManualMode(IL& il){
        static thread_local void* cachedDomain{};
        static thread_local int cachedMode=-1;
        auto* domain=il.domainGet?il.domainGet():nullptr;
        if(domain && domain==cachedDomain && cachedMode>=0) return cachedMode;
        cachedDomain=domain;
        cachedMode=-1;
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        const auto& ref=GraphReflection();
        if(!module || !ref.getField) return -1;
        int manualMode=-1;
        auto getConstant=reinterpret_cast<void(*)(void*,void*)>(GetProcAddress(module,"il2cpp_field_static_get_value"));
        auto* mode=il.FindClass("UnityEngine.Playables","DirectorUpdateMode");
        auto* manualField=mode?ref.getField(mode,"Manual"):nullptr;
        if(!manualField || !getConstant) return -1;
        getConstant(manualField,&manualMode);
        if(manualMode<0 || manualMode>3) return -1;
        cachedMode=manualMode;
        return manualMode;
    }
    static constexpr int settleSteps=16;
    static constexpr float fixedStep=1.f/60.f;
    static float Delta(double elapsed){
        return elapsed>0. && std::isfinite(elapsed)?float(std::min(elapsed,.05)):0.f;
    }
    static bool Hold(bool jump,bool same){
        return !jump && same;
    }
};
}
