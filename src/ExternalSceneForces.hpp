#pragma once
#include "StageActorParameters.hpp"
#include "PhotographyLighting.hpp"
#include <array>
#include <cstring>

namespace GakuStage::external {

// The Unity manager may replace just part of the wind sample every frame.
// Remember the last external value of each channel. Never roll back solver
// weights, prewarm settings or a value another writer has taken over.
struct EnvironmentalChannels {
    using Sample=std::array<float,17>;
    Sample saved{};
    std::array<bool,17> owned{};
    bool dirty{};
    static bool Preset(const GakuMotion::jsonlite::Value& performance, Sample& target){
        target={};
        auto* data=performance.Find("sceneForces");
        if(!data) return true;
        if(!data->IsObject()) return false;
        for(auto key:{"globalForce","windDirection"})
            if(auto* v=data->Find(key);v && !v->IsObject()) return false;
        constexpr const char* fields[]={"globalForce.x","globalForce.y","globalForce.z",
            "windDirection.x","windDirection.y","windDirection.z","windPower","windFluctuation",
            "windWaveAmplitude","windWaveFrequency","windWavePhase","windRangeMax","windRangeMin",
            "windRangeFrequency","windRangePhase","randomPower","randomFluctuation"};
        static_assert(std::size(fields)==Sample{}.size());
        for(size_t i=0;i<target.size();i++){
            if(auto* field=data->FindPath(fields[i])){
                auto f=field->AsFloat(NAN);
                if(!field->IsNumber() || !std::isfinite(f) || std::abs(f)>100.f) return false;
                target[i]=f;
            }
        }
        return true;
    }
    bool Filter(Sample& current,const Sample& target={}) {
        if(!std::all_of(current.begin(),current.end(),[](float f){return std::isfinite(f);})) return false;
        bool changed=false;
        for(size_t i=0;i<current.size();++i) if(current[i]!=target[i]){
            saved[i]=current[i];
            owned[i]=true;
            current[i]=target[i];
            changed=dirty=true;
        }
        return changed;
    }
    bool Restore(Sample& current,const Sample& target={}) const {
        bool changed=false;
        for(size_t i=0;i<current.size();++i) if(owned[i] && current[i]==target[i]){
            current[i]=saved[i];
            changed=true;
        }
        return changed;
    }
};

class SceneForces {
    friend struct LiveWind;
    friend struct NativeWindRouteTest;
    using IL=UnityIl2CppBridge;
    using Sample=EnvironmentalChannels::Sample;
    using Data=std::array<unsigned char,512>;
    struct Manager {
        void* handle{};
        int scene{};
        bool shared{};
        EnvironmentalChannels channels;
    };
    struct Source {void* handle{}; int scene{}; bool changed{};};
    std::vector<Manager> managers;
    std::vector<Source> sources;
    actor_parameter_probe::Reflection reflect;
    void (*writeField)(void*,void*,void*){};
    void *property{}, *managerClass{}, *getEnabled{}, *setEnabled{}, *alive{};
    int start{}, bytes{};
    Sample target{};
    size_t castSize{};
    bool checkedActorPass{};
    int verified{}, verifiedSources{}, linked{}, conflicts{};
    uint64_t updates{}, checks{};
    int restored{}, restoreFailed{};
    bool layout{}, active{};

    bool Resolve(IL& il){
        reflect=actor_parameter_probe::Reflection{};
        auto module=GetModuleHandleW(L"GameAssembly.dll");
        if(!module || !reflect.objectClass || !reflect.getField || !reflect.fieldType ||
           !reflect.typeCode || !reflect.readField) return false;
        writeField=reinterpret_cast<decltype(writeField)>(GetProcAddress(module,"il2cpp_field_set_value"));
        auto size=reinterpret_cast<int(*)(void*,uint32_t*)>(GetProcAddress(module,"il2cpp_class_value_size"));
        auto offset=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_offset"));
        auto flags=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_flags"));
        auto fromType=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_class_from_type"));
        managerClass=il.FindClass("ActorAnimation","ActorAnimationManageData");
        auto* data=il.FindClass("ActorAnimation","ActorAnimationManagePropertyData");
        if(!alive || !managerClass || !data || !writeField || !size || !offset || !flags || !fromType) return false;
        uint32_t align{};
        bytes=size(data,&align);
        property=reflect.getField(managerClass,"propertyData");
        auto* type=property?reflect.fieldType(property):nullptr;
        if(!type || reflect.typeCode(type)!=0x11 || fromType(type)!=data || (flags(property)&0x30) ||
           bytes<=0 || bytes>int(sizeof(Data))) return false;
        // Check the complete contiguous sample against this game's metadata.
        // The boxed value header is absent from il2cpp_field_get_value's result.
        constexpr const char* names[]={"globalForce","windDirection","windPower","windFluctuation",
            "windWaveAmplitude","windWaveFrequency","windWavePhase","windRangeMax","windRangeMin",
            "windRangeFrequency","windRangePhase","randomPower","randomFluctuation"};
        int next=0;
        for(int i=0;i<int(std::size(names));i++){
            auto* field=reflect.getField(data,names[i]);
            auto* ft=field?reflect.fieldType(field):nullptr;
            if(!ft || (flags(field)&0x10)) return false;
            int at=offset(field)-int(2*sizeof(void*));
            if(!i) start=next=at;
            if(at<0 || at!=next) return false;
            if(i<2){
                if(reflect.typeCode(ft)!=0x11) return false;
                auto* v=fromType(ft);
                if(!v || size(v,&align)!=12) return false;
                for(auto name:{"x","y","z"}){
                    auto* component=reflect.getField(v,name);
                    if(!component || reflect.typeCode(reflect.fieldType(component))!=0x0c) return false;
                }
                next+=12;
            } else {
                if(reflect.typeCode(ft)!=0x0c) return false;
                next+=4;
            }
        }
        return next<=bytes && next-start==sizeof(Sample);
    }
    bool Alive(IL& il,void* object)const{
        void* args[]{object};
        return object && alive && il.ReadValue<bool>(alive,nullptr,false,args);
    }
    int Scene(IL& il,void* component)const{
        auto* go=il.Invoke(il.mComponentGetGo,component);
        return go?il.ReadSceneHandle(go):0;
    }
    bool Update(IL& il,Manager& m,bool restore){
        auto* object=il.gcTarget(m.handle);
        if(!Alive(il,object) || Scene(il,object)!=m.scene) return false;
        Data data{};
        Sample current{};
        reflect.readField(object,property,data.data());
        std::memcpy(current.data(),data.data()+start,sizeof(current));
        if(restore ? m.channels.Restore(current,target) : m.channels.Filter(current,target)){
            std::memcpy(data.data()+start,current.data(),sizeof(current));
            writeField(object,property,data.data());
            Data after{};
            reflect.readField(object,property,after.data());
            if(std::memcmp(data.data(),after.data(),bytes)) return false;
            ++updates;
        }
        return restore || current==target;
    }
    bool Toggle(IL& il,Source& s,bool restore){
        auto* obj=il.gcTarget(s.handle);
        if(!Alive(il,obj) || Scene(il,obj)!=s.scene) return false;
        if(il.ReadValue<bool>(getEnabled,obj,!restore)==restore) return true;
        void* args[]{&restore};
        if(!il.InvokeSetter(setEnabled,obj,args)) return false;
        s.changed=true;
        return il.ReadValue<bool>(getEnabled,obj,!restore)==restore;
    }
public:
    template<class Actors,class Bodies,class SlotFor>
    void Begin(IL& il,int owner,int background,int stage,void* objectAlive,const Actors& actors,const Bodies& bodies,const Sample& preset,SlotFor slotFor){
        if(active || !owner || !stage || owner==stage || actors.empty() || bodies.empty()) return;
        castSize=0;
        for(size_t i=0;i<actors.size();++i)
            if(auto slot=slotFor(i);slot<bodies.size() && !bodies[slot].clip.bones.empty()) ++castSize;
        if(!castSize) return;
        target=preset;
        alive=objectAlive;
        active=true;
        layout=Resolve(il);
        checks=updates=0; verified=verifiedSources=linked=conflicts=0;
        if(layout){
            for(size_t i=0;i<actors.size();++i){
                auto* animation=actors[i].animation?il.gcTarget(actors[i].animation):nullptr;
                auto* rig=reflect.Object(animation,"_actorAnimationRig");
                auto* mgr=reflect.Object(rig,"manageData");
                if(!mgr || reflect.objectClass(mgr)!=managerClass || !Alive(il,mgr)) continue;
                int scene=Scene(il,mgr);
                if(!scene || scene==stage) continue;
                const auto slot=slotFor(i);
                const bool controlled=slot<bodies.size() && !bodies[slot].clip.bones.empty();
                if(controlled) ++linked;
                auto match=std::find_if(managers.begin(),managers.end(),[&](const Manager& m){return il.gcTarget(m.handle)==mgr;});
                if(match!=managers.end()) match->shared|=!controlled;
                else if(auto* h=il.gcNew(mgr,false)) managers.push_back({h,scene,!controlled});
            }
            for(auto& m:managers) if(m.shared) ++conflicts;
        }
        BindBackground(il,owner,background,stage);
        Tick(il);
    }
    // A native director supplies its own animated wind. Only remove
    // emitters in the previous scenery, never zero its manager channels.
    void BeginLive(IL& il,int owner,int background,int stage){
        if(active || !owner || !stage || stage==owner) return;
        auto* obj=il.FindClass("UnityEngine","Object");
        alive=obj?il.FindMethodWithParams(obj,"op_Implicit",1,"UnityEngine.Object"):nullptr;
        if(!alive) return;
        active=true;
        checks=updates=0;
        BindBackground(il,owner,background,stage);
        Tick(il);
    }
private:
    void BindBackground(IL& il,int owner,int background,int stage){
        auto* behaviour=il.FindClass("UnityEngine","Behaviour");
        auto* wind=il.FindClass("Campus.Common","GlobalWindVolume");
        getEnabled=behaviour?il.classGetMethod(behaviour,"get_enabled",0):nullptr;
        setEnabled=behaviour?il.classGetMethod(behaviour,"set_enabled",1):nullptr;
        if(!conflicts && background && background!=owner && background!=stage && wind && getEnabled && setEnabled && alive){
            PhotographyLighting::VisitSceneComponents(il,wind,background,[&](void* obj,void*){
                if(il.ReadBool(getEnabled,obj)) if(auto* h=il.gcNew(obj,false)) sources.push_back({h,background});
            });
        }
    }
public:
    void Tick(IL& il,bool actorPass=false){
        if(!active || (actorPass && checkedActorPass)) return;
        // All performers sharing a manager see one sample per update phase.
        checkedActorPass=actorPass;
        ++checks;
        verified=0;
        if(!actorPass){
            verifiedSources=0;
            for(auto& s:sources) if(Toggle(il,s,false)) ++verifiedSources;
        }
        for(auto& m:managers) if(!m.shared && Update(il,m,false)) ++verified;
    }
    void End(IL& il){
        if(!active) return;
        restored=restoreFailed=0;
        for(auto& m:managers){
            if(m.channels.dirty) ++(Update(il,m,true)?restored:restoreFailed);
            il.gcFree(m.handle);
        }
        for(auto& s:sources){
            if(s.changed) ++(Toggle(il,s,true)?restored:restoreFailed);
            il.gcFree(s.handle);
        }
        managers.clear(); sources.clear();
        active=false; verifiedSources=verified=linked=conflicts=0;
    }
    bool Active()const{return active;}
    bool PackageWind()const{
        return active && linked==castSize && verified==managers.size() && !conflicts &&
               verifiedSources==sources.size() && target!=Sample{};
    }
    std::string Status()const{
        auto n=[](auto v){return std::to_string(v);};
        return R"({"active":)"+n(active)+R"(,"packageWind":)"+n(PackageWind())+R"(,"layout":)"+n(layout)+R"(,"linked":)"+n(linked)+
            R"(,"managers":)"+n(managers.size())+R"(,"shared":)"+n(conflicts)+R"(,"verified":)"+n(verified)+
            R"(,"sources":)"+n(sources.size())+R"(,"disabled":)"+n(verifiedSources)+
            R"(,"checks":)"+n(checks)+R"(,"updates":)"+n(updates)+R"(,"restored":)"+n(restored)+
            R"(,"restoreFailed":)"+n(restoreFailed)+"}";
    }
};
} // namespace GakuStage::external
