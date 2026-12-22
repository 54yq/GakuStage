#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {
// Read only the game contract. Do not create the exam UI or access a running save.
inline void InspectExamContract(UnityIl2CppBridge& il, GakuLogService& log) {
    auto module = GetModuleHandleW(L"GameAssembly.dll");
    if (!module || !il.classGetMethods || !il.methodGetName || !il.methodGetParamCount ||
        !il.methodGetParam || !il.typeGetName || !log.write) return;
    auto typeOf = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_method_get_return_type"));
    auto parent = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_class_get_parent"));
    auto release = reinterpret_cast<void(*)(void*)>(GetProcAddress(module,"il2cpp_free"));
    auto fields = reinterpret_cast<void*(*)(void*,void**)>(GetProcAddress(module,"il2cpp_class_get_fields"));
    auto fieldType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_type"));
    auto fieldName = reinterpret_cast<const char*(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_name"));
    if (!typeOf || !parent || !release || !fields || !fieldType || !fieldName) return;
    auto name = [&](void* type) {
        auto* raw = type ? il.typeGetName(type) : nullptr;
        std::string s = raw ? raw : "?";
        if (raw) release(raw);
        return s;
    };
    auto write = [&](const std::string& line) {
        log.write(log.context,GAKU_LOG_INFO,("[GakuStage] exam contract " + line).c_str());
    };
    for (std::string cls : {"AuditionBattle3DManager","Exam3DController","Exam3DResourceManager",
                            "Exam3DActorInfo","Exam3DActorController","Exam3DOptionalData","ExamBgmController"}) {
        auto* k = il.FindClass(cls=="AuditionBattle3DManager" ? "Campus.InGame" : "Campus.InGame.Exam",cls.c_str());
        if (!k) { write(cls+" missing"); continue; }
        auto* base = parent(k);
        write(cls+" extends "+(base ? name(il.classGetType(base)) : "none"));
        void* it{};
        while (auto* f = fields(k,&it)) {
            const char* n = fieldName(f);
            if (n) write(cls+"."+n+" "+name(fieldType(f)));
        }
        it=nullptr;
        while (auto* m=il.classGetMethods(k,&it)) {
            const char* n = il.methodGetName(m);
            if (!n || *n=='<' || std::string_view(n).starts_with("get_") || std::string_view(n).starts_with("set_")) continue;
            std::string line=cls+"."+n+"(";
            for (uint32_t i=0;i<il.methodGetParamCount(m);++i) {
                if (i) line+=",";
                line+=name(il.methodGetParam(m,i));
            }
            write(line+") -> "+name(typeOf(m)));
        }
    }
}

// Observe existing controllers only. Singleton.Instance can create game state.
struct ExamRuntimeObservation {
    ULONGLONG next{};
    std::string previous;
    void Tick(UnityIl2CppBridge& il, GakuLogService& log, bool stageOwned) {
        const auto now=GetTickCount64();
        if (now<next || !log.write || !il.mFindObjectsOfType) return;
        next=now+1500;
        static auto module=GetModuleHandleW(L"GameAssembly.dll");
        static auto field=reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module,"il2cpp_class_get_field_from_name"));
        static auto read=reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(module,"il2cpp_field_get_value"));
        static auto fieldType=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_type"));
        static auto kind=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_type_get_type"));
        static auto assignable=reinterpret_cast<bool(*)(void*,void*)>(GetProcAddress(module,"il2cpp_class_is_assignable_from"));
        static auto component=il.FindClass("UnityEngine","Component");
        if (!component || !assignable || !field || !read || !fieldType || !kind) return;
        std::string state=stageOwned ? "stage" : "game";
        auto inspect=[&](void* cls,const char* label,std::initializer_list<const char*> fields) {
            state+=" "; state+=label;
            if (!cls || !assignable(component,cls)) { state+="=unavailable"; return; }
            bool inactive=true;
            void* args[]{il.typeGetObject(il.classGetType(cls)),&inactive};
            auto* array=args[0]?il.Invoke(il.mFindObjectsOfType,nullptr,args):nullptr;
            auto* pin=array?il.gcNew(array,true):nullptr;
            if (!pin) { state+="=?"; return; }
            auto count=il.arrayLength(array);
            state+="="+std::to_string(count);
            auto** instances=reinterpret_cast<void**>(static_cast<char*>(array)+32);
            for (size_t i=0;i<count && i<4;++i) {
                auto* obj=instances[i];
                if (!obj) continue;
                auto* go=il.Invoke(il.mComponentGetGo,obj);
                state+="@"+std::to_string(go?il.ReadSceneHandle(go):0);
                for (const char* key:fields) {
                    state+=" "; state+=key; state+="=";
                    auto* f=field(cls,key);
                    auto* t=f?fieldType(f):nullptr;
                    int k=t?kind(t):0;
                    // Only reference fields, never unbox a structure into a pointer.
                    if (k!=0x0e && k!=0x12 && k!=0x1d) { state+="?"; continue; }
                    void* value{};
                    read(obj,f,&value);
                    if (!value) { state+="null"; continue; }
                    if (k==0x1d) state+=std::to_string(il.arrayLength(value));
                    else if (k==0x0e) {
                        for (wchar_t c:LiveBundleMountRunner::ReadString(value))
                            state+=c>=33 && c<=126 ? static_cast<char>(c) : '_';
                    } else if (std::string_view(key)=="_currentTlnController") {
                        auto* owner=il.Invoke(il.mComponentGetGo,value);
                        state+=owner?std::to_string(il.ReadSceneHandle(owner)):"missing";
                    } else state+="set";
                }
            }
            il.gcFree(pin);
        };
        static auto battle=il.FindClass("Campus.InGame","AuditionBattle3DManager");
        static auto actors=il.FindClass("Campus.InGame.Exam","Exam3DController");
        static auto audio=il.FindClass("Campus.InGame.Exam","ExamBgmController");
        static auto resources=il.FindClass("Campus.InGame.Exam","Exam3DResourceManager");
        inspect(battle,"battle",{"_actorController","_currentTlnController","_tlnMovieLoader","_windVolume","_bgmSource"});
        inspect(actors,"actors",{"_actorControllers","_currentSceneLayout","_playingAnimation"});
        inspect(resources,"resources",{"_motionLoader","_voiceLoader"});
        inspect(audio,"music",{"_firstHalfAssetName","_lastHalfAssetName","_firstHalfPlayer","_lastHalfPlayer"});
        if (state!=previous) {
            previous=state;
            log.write(log.context,GAKU_LOG_INFO,("[GakuStage] exam runtime "+state).c_str());
        }
    }
};
}
