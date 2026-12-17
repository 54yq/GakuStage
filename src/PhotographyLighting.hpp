#pragma once

#include "UnityStageRuntime.hpp"
#include <unordered_set>

namespace GakuStage {
class PhotographyLighting {
    struct Tint { float r,g,b,a; };
    struct Grade { void* handle; Tint original; int property; };
    static constexpr const char* gradeNames[]{"_StageGrade","_BaseColor","_Color"};
    std::vector<Grade> grades;
    struct Overlay {void* ref; float cutoff;};
    std::vector<Overlay> overlays;
    void* cutoffSetter{};
    bool overlayVisible=true;
    void* setColor = nullptr;
    int appliedColor = -1, appliedStrength = -1;
    struct Entry { void* handle; bool enabled; };
    struct TextureOverride { void* material; void* original; size_t property; };
    std::vector<Entry> entries;
    std::vector<TextureOverride> textures;
    std::array<void*, 2> textureNames{}, neutralTextures{};
    void* getEnabled = nullptr;
    void* setEnabled = nullptr;
    void* setTexture = nullptr;
    bool isolated = false;
    size_t enabledAfterIsolation{};

public:
    template<class Visitor>
    static bool VisitSceneComponents(UnityIl2CppBridge& il, void* klass, int scene, Visitor visit,
                                     int additionalScene = 0) {
        if (!klass || !scene) return false;
        bool inactive = true;
        void* args[]{il.typeGetObject(il.classGetType(klass)), &inactive};
        auto* array = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        void* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return false;
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            auto* component = objects[i];
            auto* go = component ? il.Invoke(il.mComponentGetGo, component) : nullptr;
            if (!go) continue;
            const auto owner = il.ReadSceneHandle(go);
            if (owner == scene || (additionalScene && owner == additionalScene)) visit(component, go);
        }
        il.gcFree(pin);
        return true;
    }

private:
    void BindExternalMaterials(UnityIl2CppBridge& il, int scene, bool meni) {
        auto* material = il.FindClass("UnityEngine", "Material");
        auto* texture = il.FindClass("UnityEngine", "Texture2D");
        if (!material || !texture || !il.mObjectGetName) return;
        auto* getMaterials = il.classGetMethod(il.cRenderer, "get_sharedMaterials", 0);
        auto* cutoffGetter=il.FindMethodWithParams(material,"GetFloat",1,"String");
        cutoffSetter=il.FindMethodWithParams(material,"SetFloat",2,"String","Single");
        auto* getColor = il.FindMethodWithParams(material, "GetColor", 1, "String");
        auto* has = il.FindMethodWithParams(material, "HasProperty", 1, "String");
        setColor = il.FindMethodWithParams(material, "SetColor", 2, "String", "Color");
        auto* getShader = il.classGetMethod(material, "get_shader", 0);
        auto* getTexture = il.FindMethodWithParams(material, "GetTexture", 1, "String");
        auto* white = il.classGetMethod(texture, "get_whiteTexture", 0);
        auto* black = il.classGetMethod(texture, "get_blackTexture", 0);
        setTexture = il.FindMethodWithParams(material, "SetTexture", 2, "String", "Texture");
        if (!getMaterials || !getShader || !getTexture || !setTexture || !white || !black) return;
        for (size_t i = 0; i < textureNames.size(); ++i) {
            if (auto* name = il.stringNew(i == 0 ? "_StageAmbientTimeline" : "_StageLightTimeline"))
                textureNames[i] = il.gcNew(name, false);
            if (auto* value = il.Invoke(i == 0 ? white : black, nullptr))
                neutralTextures[i] = il.gcNew(value, false);
        }
        std::unordered_set<void*> seen;
        VisitSceneComponents(il, il.cRenderer, scene, [&](void* renderer, void*) {
            auto* array = il.Invoke(getMaterials, renderer);
            auto* pin = array ? il.gcNew(array, true) : nullptr;
            if (!pin) return;
            auto** materials = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
            for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
                auto* value = materials[i];
                if (!value || !seen.insert(value).second) continue;
                auto* shader = il.Invoke(getShader, value);
                if (!shader) continue;
                const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, shader));
                if(meni && name==L"GakuMotion/ExternalStageGroundOverlay" && cutoffGetter && cutoffSetter &&
                    LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,value))==L"material_08"){
                    void* key[]{il.stringNew("_Cutoff")};
                    float cutoff=il.ReadValue<float>(cutoffGetter,value,NAN,key);
                    if(std::isfinite(cutoff)) if(auto* ref=il.gcNew(value,false)) overlays.push_back({ref,cutoff});
                }
                const size_t property = name == L"GakuMotion/ExternalStageStatic" ? 0 :
                                        name == L"GakuMotion/ExternalStageAdditive" ? 1 : 2;
                if (getColor && has && setColor) {
                    for(int channel=0;channel<(meni?1:3);++channel){
                        void* key[]{il.stringNew(gradeNames[channel])};
                        if(!key[0] || !il.ReadValue<bool>(has,value,false,key)) continue;
                        auto tint=il.ReadValue<Tint>(getColor,value,Tint{},key);
                        if(tint.a>0) if(auto* ref=il.gcNew(value,false)) grades.push_back({ref,tint,channel});
                        break;
                    }
                }
                if (!meni || property == 2 || !textureNames[property] || !neutralTextures[property]) continue;
                void* args[]{il.gcTarget(textureNames[property])};
                auto* original = il.Invoke(getTexture, value, args);
                auto* originalHandle = original ? il.gcNew(original, false) : nullptr;
                auto* handle = il.gcNew(value, false);
                if (handle && (!original || originalHandle)) textures.push_back({handle, originalHandle, property});
                else {
                    if (handle) il.gcFree(handle);
                    if (originalHandle) il.gcFree(originalHandle);
                }
            }
            il.gcFree(pin);
        });
    }

public:
    void OverlayVisible(UnityIl2CppBridge& il,bool visible){
        if(visible==overlayVisible) return;
        for(auto& o:overlays){
            float value=visible?o.cutoff:2.f;
            void* args[]{il.stringNew("_Cutoff"),&value};
            il.InvokeSetter(cutoffSetter,il.gcTarget(o.ref),args);
        }
        overlayVisible=visible;
    }
    size_t GradeCount() const { return grades.size(); }
    void ApplyGrade(UnityIl2CppBridge& il, int rgb, int strength) {
        if (grades.empty() || (appliedColor == rgb && appliedStrength == strength)) return;
        if(rgb<0 && appliedColor<0) return;
        void* keys[]{il.stringNew(gradeNames[0]),il.stringNew(gradeNames[1]),il.stringNew(gradeNames[2])};
        if(!keys[0] || !keys[1] || !keys[2]) return;
        for (const auto& entry : grades) {
            auto* mat = il.gcTarget(entry.handle);
            if (!mat) continue;
            Tint tint = entry.original;
            if(rgb>=0 && entry.property){
                auto factor=[&](int shift){return std::max(0.f,std::lerp(1.f,((rgb>>shift)&255)/255.f,strength*.01f));};
                tint.r*=factor(16); tint.g*=factor(8); tint.b*=factor(0);
            } else if (rgb >= 0) tint = {((rgb >> 16)&255)/255.f, ((rgb >> 8)&255)/255.f, (rgb&255)/255.f,
                rgb == 0xffffff ? 0.f : std::clamp(tint.a * strength * .02f, 0.f, 1.f)};
            void* args[]{keys[entry.property], &tint};
            il.InvokeSetter(setColor, mat, args);
        }
        appliedColor = rgb;
        appliedStrength = strength;
    }

    void Reset(UnityIl2CppBridge& il) {
        OverlayVisible(il,true);
        for(auto& o:overlays) il.gcFree(o.ref);
        overlays.clear();
        if (appliedColor >= 0) ApplyGrade(il, -1, -1);
        for (auto& entry : grades) il.gcFree(entry.handle);
        grades.clear();
        appliedColor = appliedStrength = -1;
        // This scene is being retired. Keep its lights off while Unity unloads it.
        for (const auto& entry : entries) il.gcFree(entry.handle);
        for (const auto& entry : textures) {
            il.gcFree(entry.material);
            if (entry.original) il.gcFree(entry.original);
        }
        for (auto& handle : textureNames) { if (handle) il.gcFree(handle); handle = nullptr; }
        for (auto& handle : neutralTextures) { if (handle) il.gcFree(handle); handle = nullptr; }
        entries.clear();
        textures.clear();
        isolated = false;
        enabledAfterIsolation = 0;
    }

    bool HasTargets() const { return !entries.empty() || !textures.empty(); }
    size_t ComponentCount() const { return entries.size(); }
    size_t EnabledAfterIsolation() const { return enabledAfterIsolation; }

    bool BindBackgroundColliders(UnityIl2CppBridge& il, int scene) {
        Reset(il);
        auto* collider = il.FindClass("UnityEngine", "Collider");
        if (!collider) return false;
        getEnabled = il.classGetMethod(collider, "get_enabled", 0);
        setEnabled = il.classGetMethod(collider, "set_enabled", 1);
        auto* getIsTrigger = il.classGetMethod(collider, "get_isTrigger", 0);
        if (!getEnabled || !setEnabled || !getIsTrigger) return false;
        VisitSceneComponents(il, collider, scene, [&](void* component, void*) {
            if (il.ReadValue<bool>(getIsTrigger, component, true)) return;
            if (void* handle = il.gcNew(component, false))
                entries.push_back({handle, il.ReadBool(getEnabled, component)});
        });
        return HasTargets();
    }

    enum class Scope { Imported, OriginalEnvironment, OriginalActors };

    bool Bind(UnityIl2CppBridge& il, int scene, bool meni, GakuLogService* log,
              Scope scope = Scope::Imported, int additionalScene = 0, bool external = false) {
        Reset(il);
        auto* behaviour = il.FindClass("UnityEngine", "Behaviour");
        if (!behaviour) return false;
        getEnabled = il.classGetMethod(behaviour, "get_enabled", 0);
        setEnabled = il.classGetMethod(behaviour, "set_enabled", 1);
        if (!getEnabled || !setEnabled) return false;
        bool scanned = false;
        std::unordered_set<void*> seen;
        for (const auto& name : {std::pair{"UnityEngine", "Light"},
                                std::pair{"UnityEngine", "Projector"},
                                std::pair{"UnityEngine", "ReflectionProbe"},
                                std::pair{"UnityEngine.Rendering", "Volume"},
                                std::pair{"Campus.DecalLight", "CampusDecalLight"},
                                std::pair{"Campus.live", "CampusLiveVolumeController"},
                                std::pair{"Campus.Live.Equipment.Environment", "LiveDirectionalLight"},
                                std::pair{"Campus.Live.Equipment.Environment", "LiveLightBasic"},
                                std::pair{"Campus.Live.Equipment.Environment", "LiveLightComponent"},
                                std::pair{"VLB", "VolumetricLightBeamSD"}}) {
            const bool volume = std::string_view(name.second) == "Volume";
            if (scope == Scope::OriginalActors && !volume) continue;
            scanned |= VisitSceneComponents(il, il.FindClass(name.first, name.second), scene, [&](void* component, void* go) {
                if (scope != Scope::Imported && volume) {
                    if (!il.mObjectGetName) return;
                    const auto objectName = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go));
                    // The two leases partition every original volume, including
                    // unnamed or venue-specific post-processing profiles.
                    if ((scope == Scope::OriginalActors) != objectName.starts_with(L"ToonLight_")) return;
                }
                if (!seen.insert(component).second) return;
                if (void* handle = il.gcNew(component, false))
                    entries.push_back({handle, il.ReadBool(getEnabled, component)});
            }, additionalScene);
        }
        if (meni || external) BindExternalMaterials(il, scene, meni);
        if (log && log->write) {
            const auto message = "[GakuStage] Photography lighting scan: scene=" + std::to_string(scene) +
                (scope == Scope::OriginalActors ? " source=original-actors" :
                    scope == Scope::OriginalEnvironment ? " source=original" : " source=imported") + " components=" + std::to_string(entries.size()) + " meniMaterials=" + std::to_string(textures.size());
            log->write(log->context, scanned ? GAKU_LOG_INFO : GAKU_LOG_WARNING, message.c_str());
        }
        return scanned || !textures.empty();
    }

    void Apply(UnityIl2CppBridge& il, bool preservePhotography, bool checkTimeline = false) {
        if (isolated == preservePhotography && !(isolated && checkTimeline)) return;
        enabledAfterIsolation = 0;
        for (auto& entry : entries) {
            auto* component = il.gcTarget(entry.handle);
            if (!component) continue;
            const bool current = il.ReadBool(getEnabled, component);
            if (preservePhotography && !isolated) entry.enabled = current;
            bool desired = !preservePhotography && entry.enabled;
            if (desired != current) {
                void* args[]{&desired};
                il.InvokeSetter(setEnabled, component, args);
                if (preservePhotography && il.ReadBool(getEnabled, component)) ++enabledAfterIsolation;
            }
        }
        if (isolated != preservePhotography) {
            for (const auto& entry : textures) {
                void* texture = preservePhotography ? neutralTextures[entry.property] : entry.original;
                void* args[]{il.gcTarget(textureNames[entry.property]), texture ? il.gcTarget(texture) : nullptr};
                il.InvokeSetter(setTexture, il.gcTarget(entry.material), args);
            }
        }
        isolated = preservePhotography;
    }
};
}
