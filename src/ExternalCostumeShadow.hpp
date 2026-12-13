#pragma once
#include "PhotographyLighting.hpp"
#include "StageActorParameters.hpp"
#include <cmath>
#include <string>
#include <vector>

namespace GakuStage::external {

// The photographic renderer projects a second shadow using the old room's
// actor bounds. The Meni receiver handles ground shadows independently.
// Only touch the instance profiles and lights belonging to the photo scenes.
class CostumeShadow {
    using IL = UnityIl2CppBridge;
    struct Entry {
        void *handle{}, *get{}, *set{}, *getOverride{}, *setOverride{};
        float original{};
        bool wroteStrength{}, wroteOverride{};
    };
    std::vector<Entry> targets;
    unsigned profiles{}, volumes{}, lights{}, verified{}, changes{}, restored{}, failures{};
    bool requested{};

    template<class T>
    static bool Write(IL& il, void* object, void* setter, T value) {
        void* args[]{&value};
        return il.InvokeSetter(setter, object, args);
    }

    bool Remember(IL& il, std::vector<Entry>& entries, void* object, void* get, void* set,
                  void* getOverride=nullptr, void* setOverride=nullptr) {
        if (!object || !get || !set) return false;
        for (const auto& target : entries)
            if (il.gcTarget(target.handle) == object) return false;
        auto* handle = il.gcNew(object, false);
        if (!handle) return false;
        entries.push_back({handle,get,set,getOverride,setOverride});
        return true;
    }

    bool Suppress(IL& il, Entry& target, void* value) {
        const float strength = il.ReadValue<float>(target.get, value, NAN);
        if (!std::isfinite(strength)) return false;
        if (strength != 0.f) {
            // Follow fresh camera/lighting updates, so a later handoff restores
            // the most recent source value, not the first frame of the song.
            target.original = strength;
            if (!Write(il, value, target.set, 0.f)) return false;
            target.wroteStrength = true;
            ++changes;
            if (il.ReadValue<float>(target.get, value, NAN) != 0.f) return false;
        }
        if (target.getOverride && !il.ReadValue<bool>(target.getOverride, value, true)) {
            if (!Write(il, value, target.setOverride, true)) return false;
            target.wroteOverride = true;
            ++changes;
            if (!il.ReadBool(target.getOverride, value)) return false;
        }
        return true;
    }

    bool Restore(IL& il, Entry& target, void* value) {
        if (!target.wroteStrength && !target.wroteOverride) return true;
        bool ok = true;
        if (target.wroteOverride) {
            // Only this false -> true transition is ours.
            if (il.ReadBool(target.getOverride, value))
                ok = Write(il, value, target.setOverride, false) &&
                     !il.ReadValue<bool>(target.getOverride, value, true);
            if (ok) target.wroteOverride = false;
        }
        if (target.wroteStrength) {
            const float current = il.ReadValue<float>(target.get, value, NAN);
            if (!std::isfinite(current)) return false;
            if (current == 0.f && (!Write(il, value, target.set, target.original) ||
                std::abs(il.ReadValue<float>(target.get, value, -1000.f)-target.original) > 1.e-5f))
                return false;
            target.wroteStrength = false;
        }
        if (ok) ++restored;
        return ok;
    }

public:
    void Bind(IL& il, int owner, int bg) {
        Clear(il);
        profiles = volumes = lights = changes = restored = failures = 0;
        if (!owner || !il.OnRuntimeThread()) return;
        const actor_parameter_probe::Reflection reflect;
        auto* behaviour = il.FindClass("UnityEngine","Behaviour");
        auto* enabled = behaviour ? il.classGetMethod(behaviour,"get_isActiveAndEnabled",0) : nullptr;
        if (!enabled) return;
        auto* light = il.FindClass("UnityEngine","Light");
        if (light) {
            auto* mode = il.classGetMethod(light,"get_shadows",0);
            auto* get = il.classGetMethod(light,"get_shadowStrength",0);
            auto* set = il.classGetMethod(light,"set_shadowStrength",1);
            PhotographyLighting::VisitSceneComponents(il,light,owner,[&](void* obj,void*){
                if (il.ReadBool(enabled,obj) && il.ReadValue<int>(mode,obj,0) > 0 &&
                    Remember(il,targets,obj,get,set)) ++lights;
            },bg);
        }
        auto* volume = il.FindClass("UnityEngine.Rendering","Volume");
        auto* shadow = il.FindClass("VL.Rendering","VLActorShadow");
        if (!volume || !shadow || !reflect.objectClass || !reflect.readField) return;
        // get_profile instantiates a private copy. Never edit sharedProfile
        // or the renderer feature used by other cameras and built-in Lives.
        auto* getProfile = il.classGetMethod(volume,"get_profile",0);
        PhotographyLighting::VisitSceneComponents(il,volume,owner,[&](void* obj,void*){
            if (!il.ReadBool(enabled,obj)) return;
            auto* instance = il.Invoke(getProfile,obj);
            int kind{};
            auto* components = reflect.Field(instance,"components",kind);
            if (!components || (kind!=0x15 && kind!=0x12)) return;
            void* list{};
            reflect.readField(instance,components,&list);
            if (!list) return;
            ++profiles;
            auto* type = reflect.objectClass(list);
            auto* item = il.classGetMethod(type,"get_Item",1);
            const int count = il.ReadValue<int>(il.classGetMethod(type,"get_Count",0),list);
            for (int i=0; i<count && i<256; ++i) {
                void* args[]{&i};
                auto* component = il.Invoke(item,list,args);
                if (!component || reflect.objectClass(component)!=shadow) continue;
                // Leave facePartsShadowStrength, rim light and toon shading intact.
                auto* strength = reflect.Object(component,"shadowStrength");
                if (!strength) continue;
                auto* cls = reflect.objectClass(strength);
                auto* getOverride = il.classGetMethod(cls,"get_overrideState",0);
                auto* setOverride = il.classGetMethod(cls,"set_overrideState",1);
                if (getOverride && setOverride &&
                    Remember(il,targets,strength,il.classGetMethod(cls,"get_value",0),
                             il.classGetMethod(cls,"set_value",1),getOverride,setOverride)) ++volumes;
            }
        },bg);
    }

    void Apply(IL& il, bool suppress) {
        if (!suppress && !requested) return;
        verified = 0;
        bool pending = false;
        for (auto& target : targets) {
            auto* value = il.gcTarget(target.handle);
            if (!value) continue;
            if (suppress) {
                if (Suppress(il,target,value)) ++verified;
                else ++failures;
            } else if (!Restore(il,target,value)) {
                pending = true;
                ++failures;
            }
        }
        requested = suppress || pending;
    }

    void Clear(IL& il) {
        Apply(il,false);
        for(auto& target:targets) il.gcFree(target.handle);
        targets.clear();
        requested = false;
        verified = 0;
    }

    std::string Status() const {
        return std::string(R"({"requested":)") + (requested?"true":"false") +
            R"(,"profiles":)" + std::to_string(profiles) +
            R"(,"volumes":)" + std::to_string(volumes) +
            R"(,"lights":)" + std::to_string(lights) +
            R"(,"verified":)" + std::to_string(verified) +
            R"(,"changes":)" + std::to_string(changes) +
            R"(,"restored":)" + std::to_string(restored) +
            R"(,"failures":)" + std::to_string(failures) + "}";
    }
};
} // namespace GakuStage::external
