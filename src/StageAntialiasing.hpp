#pragma once
#include "StagePaths.hpp"
#include "UnityStageRuntime.hpp"
#include "../include/GkJsonLite.hpp"
#include <array>
#include <fstream>
#include <string_view>

namespace GakuStage {

// Store stable names. Resolve the game's actual enum constants once per process.
class StageAntialiasing {
    using IL = UnityIl2CppBridge;
    static constexpr std::array<std::string_view,5> names{"game","none","fxaa","smaa","taa"};
    static constexpr const char* constants[]{"None","FastApproximateAntialiasing",
        "SubpixelMorphologicalAntiAliasing","TemporalAntiAliasing"};
    std::array<int,5> values{-1,-1,-1,-1,-1};
    int selected{}, original{-1}, current{-1}, applied{-1};
    void *get{}, *set{}, *alive{}, *component{}, *type{}, *data{}, *camera{};
    uint64_t nextCheck{};
    std::filesystem::path path;

    static int Parse(std::string_view value) {
        for (int i=0; i<int(names.size()); ++i) if (names[i]==value) return i;
        return -1;
    }
    std::string_view Name(int value) const {
        for (size_t i=1; value>=0 && i<values.size(); ++i) if (values[i]==value) return names[i];
        return "unknown";
    }
    bool Resolve(IL& il) {
        if (type) return true;
        auto* klass=il.FindClass("UnityEngine.Rendering.Universal","UniversalAdditionalCameraData");
        auto* mode=il.FindClass("UnityEngine.Rendering.Universal","AntialiasingMode");
        auto* obj=il.FindClass("UnityEngine","Object");
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        if (!klass || !mode || !module || !obj || !go) return false;
        auto field=reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module,"il2cpp_class_get_field_from_name"));
        auto constant=reinterpret_cast<void(*)(void*,void*)>(GetProcAddress(module,"il2cpp_field_static_get_value"));
        get=il.classGetMethod(klass,"get_antialiasing",0);
        set=il.classGetMethod(klass,"set_antialiasing",1);
        alive=il.classGetMethod(obj,"op_Implicit",1);
        component=il.FindMethodWithParams(go,"GetComponent",1,"System.Type");
        if (!get || !set || !alive || !component || !field || !constant) return false;
        for (size_t i=1; i<values.size(); ++i)
            if (auto* entry=field(mode,constants[i-1])) constant(entry,&values[i]);
        type=il.classGetType(klass);
        return type!=nullptr;
    }
    void* Data(IL& il) const {
        auto* target=data?il.gcTarget(data):nullptr;
        void* args[]{target};
        return target && il.ReadValue<bool>(alive,nullptr,false,args) ? target : nullptr;
    }
public:
    void Load(const std::filesystem::path& plugins) {
        path=StageConfigDirectory(plugins)/L"Antialiasing.json";
        selected=0;
        std::ifstream file(path,std::ios::binary);
        char text[1025]{};
        if (!file || file.read(text,sizeof text) || !file.eof()) return;
        GakuMotion::jsonlite::Value config;
        std::string error;
        if (GakuMotion::jsonlite::ParseText(text,config,error) && config.IsObject()) {
            const int mode=Parse(config.StringPath("mode",""));
            if (mode>=0) selected=mode;
        }
    }
    const char* Save(std::string_view value) {
        const int mode=Parse(value);
        if (mode<0) return "未知的抗锯齿模式。";
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(),ec);
        if (ec) return "无法创建抗锯齿配置目录。";
        auto temp=path;
        temp+=L".tmp";
        std::ofstream file(temp,std::ios::binary|std::ios::trunc);
        file<<"{\"mode\":\""<<names[mode]<<"\"}\n";
        file.close();
        if (!file || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            return "抗锯齿配置保存失败，已保留原设置。";
        selected=mode;
        nextCheck=0;
        return nullptr;
    }
    void Release(IL& il) {
        // Only undo our own write. Another camera owner may already have taken over.
        if (auto* target=Data(il); target && applied>=0 && original>=0 && original!=applied &&
            il.ReadValue<int>(get,target,-1)==applied) {
            void* args[]{&original};
            il.InvokeSetter(set,target,args);
        }
        if (data) il.gcFree(data);
        data=camera=nullptr;
        original=current=applied=-1;
        nextCheck=0;
    }
    void Tick(IL& il,void* cam,uint64_t now) {
        if (camera!=cam) {
            Release(il);
            camera=cam;
        }
        if (!cam || now<nextCheck) return;
        nextCheck=now+500;
        auto* target=Data(il);
        if (!target) {
            if (data) { Release(il); camera=cam; }
            if (!Resolve(il)) return;
            auto* owner=il.Invoke(il.mComponentGetGo,cam);
            void* args[]{il.typeGetObject(type)};
            target=owner && args[0]?il.Invoke(component,owner,args):nullptr;
            if (!target || !(data=il.gcNew(target,false))) return;
        }
        current=il.ReadValue<int>(get,target,-1);
        if (current<0) return;
        if (applied<0 || current!=applied) original=current;
        int desired=selected?values[selected]:original;
        if (desired<0) desired=original;
        if (current!=desired) {
            void* args[]{&desired};
            il.InvokeSetter(set,target,args);
            current=il.ReadValue<int>(get,target,-1);
        }
        applied=selected && current==desired && desired!=original ? desired : -1;
    }
    std::string Status() const {
        return "{\"mode\":\""+std::string(names[selected])+"\",\"active\":"+(camera?"true":"false")+
            ",\"original\":\""+std::string(Name(original))+"\",\"current\":\""+std::string(Name(current))+"\"}";
    }
};
}
