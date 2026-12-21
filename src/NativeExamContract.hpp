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
}
