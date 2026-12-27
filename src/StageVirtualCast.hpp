#pragma once
#include "NativeLiveBinder.hpp"
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace GakuStage {

// The photography roster becomes authoritative only after the Motion handoff.
// Complete the virtual half of actor binding on that same change of cast.
class StageVirtualCast {
    friend struct StageVirtualCastTest;
    using IL = UnityIl2CppBridge;
    NativeLiveBinder::Api api{};
    struct Source { void* transform{}; float weight{}; };
    struct Constraint {
        void *component{}, *bone{};
        void *count{}, *get{}, *set{};
        int index{};
    };
    // Native virtual actors forward appearance to the photographic actor.
    // Release only values still equal to this slot's output.
    struct Channel {
        void *read{}, *write{}, *source{};
        std::array<float,4> before{};
        bool color{};
        bool ReadValue(IL& il,void* getter,void* obj,std::array<float,4>& value) const {
            value={};
            auto* boxed=il.Invoke(getter,obj);
            auto* raw=boxed ? il.objectUnbox(boxed) : nullptr;
            if (!raw) return false;
            std::memcpy(value.data(),raw,color ? sizeof(value) : sizeof(float));
            return std::all_of(value.begin(),value.end(),[](float v){return std::isfinite(v);});
        }
        void Restore(IL& il,void* root,void* actor) {
            std::array<float,4> output{},current{};
            if (!write || !ReadValue(il,source,root,output) || !ReadValue(il,read,actor,current) ||
                current!=output || current==before) return;
            void* args[]{before.data()};
            il.InvokeSetter(write,actor,args);
        }
    };
    struct Slot {
        void *root{}, *owned{}, *actor{}, *player{}, *head{};
        void *binds{}, *results{}, *empty{};
        std::vector<Constraint> sources;
        std::array<Channel,5> channels{};
        bool matched{}, evaluated{}, foreign{}, failed{};
    };
    std::array<Slot,nativeActorSlots> slots{};
    void *getActor{}, *setActor{}, *getChildren{}, *parent{}, *getTransform{}, *alive{};
    void *position{}, *rotation{};
    int scene{};
    unsigned bindings{}, releases{}, faults{};
    static void Free(IL& il, void*& pin) {
        if (pin) il.gcFree(std::exchange(pin,nullptr));
    }
    static void* Target(IL& il, void* pin) { return pin ? il.gcTarget(pin) : nullptr; }
    static bool Read(IL& il,void* method,void* owner,void*& value) {
        if (!method || !owner || !il.runtimeInvoke || !il.OnRuntimeThread()) return false;
        void* exc{};
        value=il.runtimeInvoke(method,owner,nullptr,&exc);
        return !exc;
    }
    bool Alive(IL& il,void* obj) const {
        void* args[]{obj};
        return obj && il.ReadValue<bool>(alive,nullptr,false,args);
    }
    void* Field(void* obj,void* field) const {
        void* value{};
        if (obj && field) api.get(obj,field,&value);
        return value;
    }
    int Count(IL& il, void* list) const {
        return list ? il.ReadValue<int>(il.classGetMethod(api.objectClass(list),"get_Count",0),list,-1) : -1;
    }
    static void ForgetSources(IL& il,Slot& s) {
        for (auto& c:s.sources) { Free(il,c.component); Free(il,c.bone); }
        s.sources.clear();
    }
    static Source SourceOf(IL& il,const Constraint& c,void* item) {
        int index=c.index;
        void* args[]{&index};
        return il.ReadValue<Source>(c.get,item,{nullptr,NAN},args);
    }
    // All shipped bone sources here start empty. Never take over an existing
    // constraint. Record only sources created by our synchronous setter call.
    bool Inspect(IL& il,Slot& s,void* root,bool capture) {
        auto* go=il.Invoke(il.mComponentGetGo,root);
        auto* tr=go ? il.Invoke(getTransform,go) : nullptr;
        if (!tr || il.ReadSceneHandle(go)!=scene) return false;
        bool safe=true;
        for (auto* klass:{position,rotation}) {
            bool includeInactive=true;
            void* args[]{il.typeGetObject(il.classGetType(klass)),&includeInactive};
            auto* items=args[0] ? il.Invoke(getChildren,go,args) : nullptr;
            auto* pin=items ? il.gcNew(items,true) : nullptr;
            if (!pin) return false;
            auto** array=reinterpret_cast<void**>(static_cast<char*>(items)+32);
            Constraint c{};
            c.count=il.classGetMethod(klass,"get_sourceCount",0);
            c.get=il.FindMethodWithParams(klass,"GetSource",1,"Int32");
            c.set=il.FindMethodWithParams(klass,"SetSource",2,"Int32","ConstraintSource");
            if (!c.count || !c.get || !c.set) safe=false;
            for (uintptr_t i=0,n=il.arrayLength(items);i<n;++i) {
                auto* item=array[i];
                auto* child=item ? il.Invoke(il.mComponentGetGo,item) : nullptr;
                auto* bone=child ? il.Invoke(getTransform,child) : nullptr;
                if (!bone || il.Invoke(parent,bone)!=tr) continue;
                const int count=il.ReadValue<int>(c.count,item,-1);
                if (count<0 || count>8) {safe=false; continue;}
                for (c.index=0;c.index<count;++c.index) {
                    auto src=SourceOf(il,c,item);
                    if (!std::isfinite(src.weight)) {safe=false; continue;}
                    if (!src.transform) continue;
                    if (!capture) {safe=false; continue;}
                    c.component=il.gcNew(item,false);
                    c.bone=il.gcNew(src.transform,false);
                    if (c.component && c.bone) s.sources.push_back(c);
                    else { Free(il,c.component); Free(il,c.bone); safe=false; }
                }
            }
            il.gcFree(pin);
        }
        return safe;
    }
    void ClearSources(IL& il,Slot& s) {
        for (auto& c:s.sources) {
            auto* item=Target(il,c.component);
            if (!Alive(il,item) || il.ReadValue<int>(c.count,item,-1)<=c.index) continue;
            Source src=SourceOf(il,c,item);
            if (!src.transform || src.transform!=Target(il,c.bone) || !std::isfinite(src.weight)) continue;
            src.transform=nullptr;
            void* args[]{&c.index,&src};
            if (!il.InvokeSetter(c.set,item,args)) ++faults;
        }
    }
    bool Results(IL& il,Slot& s,void* root) const {
        const int n=Count(il,Field(root,s.binds));
        return n>0 && Count(il,Field(root,s.results))==n;
    }
    void CaptureAppearance(IL& il,Slot& s,void* root,void* actor) {
        s.channels={};
        if (!api.result || !il.methodGetParam) return;
        auto* actorType=api.objectClass(actor);
        auto* rootType=api.objectClass(root);
        auto save=[&](size_t i,const char* get,const char* set,const char* virtualGet,bool color=false) {
            auto* type=color ? il.FindClass("UnityEngine","Color") : il.FindClass("System","Single");
            Channel c{il.classGetMethod(actorType,get,0),il.classGetMethod(actorType,set,1),
                      il.classGetMethod(rootType,virtualGet,0),{},color};
            if (!type || !c.read || !c.write || !c.source || api.fromType(api.result(c.read))!=type ||
                api.fromType(api.result(c.source))!=type || api.fromType(il.methodGetParam(c.write,0))!=type) return;
            if (c.ReadValue(il,c.read,actor,c.before)) s.channels[i]=c;
        };
        save(0,"get_color","set_color","get_Color",true);
        save(1,"get_outlineColor","set_outlineColor","get_OutlineColor",true);
        save(2,"get_SweatWeight","set_SweatWeight","get_SweatWeight");
        save(3,"get_HighlightWeight","set_HighlightWeight","get_HighlightWeight");
        save(4,"get_TargetCorrectionWeight","set_TargetCorrectionWeight","get_TargetCorrectionWeight");
    }
    // Some engine versions clear the serialized bind list when given null.
    // Let the native controller release its results against a private empty
    // list, then put the exact original list (including duplicate keys) back.
    bool Detach(IL& il,Slot& s,void* root) {
        auto* list=Field(root,s.binds);
        auto* empty=Target(il,s.empty);
        if (!list || !empty || list==empty || api.objectClass(list)!=api.objectClass(empty)) return false;
        auto* pin=il.gcNew(list,false);
        if (!pin) return false;
        api.setObject(root,s.binds,empty);
        const bool swapped=Field(root,s.binds)==empty;
        void* args[]{nullptr};
        const bool ok=swapped && il.InvokeSetter(setActor,root,args);
        if (swapped && Field(root,s.binds)==empty) api.setObject(root,s.binds,il.gcTarget(pin));
        const bool restored=Field(root,s.binds)==il.gcTarget(pin);
        il.gcFree(pin);
        void* current{};
        if (!Read(il,getActor,root,current) || current) return false;
        ClearSources(il,s);
        auto* actor=Target(il,s.owned);
        if (Alive(il,actor)) for (auto& c:s.channels) c.Restore(il,root,actor);
        if (!ok || !restored) ++faults;
        ++releases;
        return true;
    }
    void Release(IL& il,Slot& s) {
        s.matched=s.evaluated=false;
        auto* root=Target(il,s.root);
        if (s.owned && Alive(il,root)) {
            void* current{};
            if (!Read(il,getActor,root,current) ||
                (current && current==Target(il,s.owned) && !Detach(il,s,root))) {
                s.failed=true;
                ++faults;
                return;
            }
        }
        ForgetSources(il,s);
        Free(il,s.owned);
        Free(il,s.actor);
        Free(il,s.player);
        Free(il,s.head);
        s.foreign=s.failed=false;
    }
    void Assign(IL& il,Slot& s,void* actor,void* player,void* head) {
        if (!actor || !s.root || s.owned) return;
        auto* root=Target(il,s.root);
        if (!Alive(il,root) || !Alive(il,actor)) {s.failed=true;return;}
        s.actor=il.gcNew(actor,false);
        s.player=player?il.gcNew(player,false):nullptr;
        s.head=head?il.gcNew(head,false):nullptr;
        void* current{};
        if (!s.actor || !Read(il,getActor,root,current)) {s.failed=true;return;}
        if (current) {
            s.foreign=current!=actor;
            s.matched=current==actor;
            s.evaluated=s.matched && Results(il,s,root);
            return;
        }
        if (Count(il,Field(root,s.binds))<1 || !Inspect(il,s,root,false)) {
            s.foreign=true;
            return;
        }
        s.owned=il.gcNew(actor,false);
        if (!s.owned) {s.failed=true;return;}
        CaptureAppearance(il,s,root,actor);
        void* args[]{actor};
        const bool ok=il.InvokeSetter(setActor,root,args);
        const bool captured=Inspect(il,s,root,true);
        if (!Read(il,getActor,root,current) || current!=actor || !ok || !captured) {
            ++faults;
            Release(il,s);
            // A failed optional attachment must not restart the director on
            // every roster scan. Retry on a real change of identity.
            if (!s.owned) {
                s.actor=il.gcNew(actor,false);
                s.player=player?il.gcNew(player,false):nullptr;
                s.head=head?il.gcNew(head,false):nullptr;
            }
            s.failed=true;
            return;
        }
        s.matched=true;
        s.evaluated=Results(il,s,root);
        ++bindings;
    }
public:
    struct Cast { void* controller{}; void* player{}; void* head{}; };
    using Roster=std::array<Cast,nativeActorSlots>;
    void Resolve(IL& il,NativeLiveBinder& binder,int handle) {
        if (!binder.Ready() || binder.scene!=handle || !binder.binderPin || !il.arrayLength) return;
        api=binder.api;
        auto* b=il.gcTarget(binder.binderPin);
        auto* klass=il.FindClass("Campus.Common","CampusVirtualActorController");
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* tr=il.FindClass("UnityEngine","Transform");
        auto* obj=il.FindClass("UnityEngine","Object");
        auto* src=il.FindClass("UnityEngine.Animations","ConstraintSource");
        auto module=GetModuleHandleW(L"GameAssembly.dll");
        auto size=module?reinterpret_cast<int32_t(*)(void*,uint32_t*)>(GetProcAddress(module,"il2cpp_class_value_size")):nullptr;
        uint32_t align{};
        if (!b || !klass || !go || !tr || !obj || !src || !size || size(src,&align)!=sizeof(Source) || align!=alignof(Source)) return;
        position=il.FindClass("UnityEngine.Animations","PositionConstraint");
        rotation=il.FindClass("UnityEngine.Animations","RotationConstraint");
        getTransform=il.classGetMethod(go,"get_transform",0);
        parent=il.classGetMethod(tr,"get_parent",0);
        getChildren=il.FindMethodWithParams(go,"GetComponentsInChildren",2,"System.Type","Boolean");
        alive=il.classGetMethod(obj,"op_Implicit",1);
        getActor=il.classGetMethod(klass,"get_ActorController",0);
        setActor=il.classGetMethod(klass,"SetActorController",1);
        auto* index=api.field(klass,"index");
        auto* defs=api.field(klass,"_binds");
        auto* results=api.field(klass,"_results");
        auto* definitionsType=api.ClassOfField(defs);
        auto* resultsType=api.ClassOfField(results);
        if (!position || !rotation || !getChildren || !getTransform || !parent || !alive || !getActor || !setActor ||
            !index || api.ClassOfField(index)!=il.FindClass("System","Int32") ||
            !definitionsType || !resultsType || api.valueType(definitionsType) || api.valueType(resultsType)) return;
        auto* list=il.Invoke(il.classGetMethod(api.objectClass(b),"get_VirtualActors",0),b);
        if (!list || Count(il,list)==0) {
            auto* timeline=il.Invoke(il.classGetMethod(api.objectClass(b),"get_CampusTimeline",0),b);
            if (timeline) list=il.Invoke(il.classGetMethod(api.objectClass(timeline),"get_virtualActors",0),timeline);
        }
        const int n=Count(il,list);
        if (n<1 || n>int(slots.size())) return;
        auto* item=il.classGetMethod(api.objectClass(list),"get_Item",1);
        auto* ctor=il.classGetMethod(definitionsType,".ctor",0);
        if (!item || !ctor) return;
        scene=handle;
        for (int i=0;i<n;++i) {
            void* args[]{&i};
            auto* root=il.Invoke(item,list,args);
            if (!root || !api.assignable(klass,api.objectClass(root))) continue;
            auto* owner=il.Invoke(il.mComponentGetGo,root);
            int slot=-1;
            api.get(root,index,&slot);
            if (slot!=i || !owner || il.ReadSceneHandle(owner)!=scene ||
                LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,owner))!=L"VirtualActor_0"+std::to_wstring(i)) continue;
            auto* empty=api.allocate(definitionsType);
            if (!empty || !il.InvokeSetter(ctor,empty,nullptr) || Count(il,empty)!=0) continue;
            auto& s=slots[i];
            s.empty=il.gcNew(empty,false);
            if (s.empty) s.root=il.gcNew(root,false);
            s.binds=defs;
            s.results=results;
        }
    }

    bool Manages(IL& il,void* root) const {
        for (auto& s:slots) if (s.root && Target(il,s.root)==root) return true;
        return false;
    }
    bool Enabled() const {return scene!=0;}
    bool PendingRelease() const {
        for (auto& s:slots) if (s.owned && !s.matched) return true;
        return false;
    }
    bool Matches(IL& il,size_t i,Cast cast) const {
        auto& s=slots[i];
        return !s.root || (Target(il,s.actor)==cast.controller && Target(il,s.player)==cast.player &&
                          Target(il,s.head)==cast.head);
    }
    // Validate ownership without re-acquiring a target another plugin released.
    bool Current(IL& il,size_t i) {
        auto& s=slots[i];
        if (!s.matched) return false;
        auto* root=Target(il,s.root);
        void* current{};
        if (!Alive(il,root) || !Read(il,getActor,root,current)) return false;
        if (current && current==Target(il,s.actor)) {
            if (Alive(il,current)) return true;
            Release(il,s);
            return false;
        }
        s.foreign=true;
        s.evaluated=s.matched=false;
        ForgetSources(il,s);
        Free(il,s.owned);
        return false;
    }
    bool Ready(IL& il,size_t i) {return slots[i].evaluated && Current(il,i);}
    bool Foreign(size_t i) const {return slots[i].foreign;}
    // A removed Actors model invalidates only its former slot. Leave a new
    // user selection and a replacement already resolved under the same ID alone.
    template<class Lookup>
    bool DropRemoved(IL& il,const std::array<int,nativeActorSlots>& bound,
                     std::array<int,nativeActorSlots>& selected,Lookup lookup) const {
        bool changed=false;
        for (size_t i=0;i<slots.size();++i) {
            auto& s=slots[i];
            if (!selected[i] || bound[i]!=selected[i] || !s.actor || Alive(il,Target(il,s.actor))) continue;
            if (Alive(il,lookup(selected[i]))) continue;
            selected[i]=0;
            changed=true;
        }
        return changed;
    }
    void Sync(IL& il,const Roster& next) {
        if (!scene) return;
        unsigned change=0;
        for (size_t i=0;i<slots.size();++i) {
            auto& s=slots[i];
            if (!s.root) continue;
            if (!Matches(il,i,next[i]) || !next[i].controller || (s.owned && !s.matched)) {
                Release(il,s);
                change|=1u<<i;
            } else if (Current(il,i)) {
                s.evaluated=Results(il,s,Target(il,s.root));
            }
        }
        if (PendingRelease()) return;
        for (size_t i=0;i<slots.size();++i) if (change&(1u<<i))
            Assign(il,slots[i],next[i].controller,next[i].player,next[i].head);
    }
    void Reset(IL& il) {
        for (auto& s:slots) {
            Release(il,s);
            ForgetSources(il,s);
            Free(il,s.owned); Free(il,s.actor); Free(il,s.head); Free(il,s.player);
            Free(il,s.root); Free(il,s.empty);
        }
        *this={};
    }
    std::string Status() const {
        unsigned roots{},owned{},matched{},evaluated{},foreign{},failed{};
        for (size_t i=0;i<slots.size();++i) {
            auto& s=slots[i];const auto bit=1u<<i;
            if(s.root) roots|=bit;
            if(s.owned) owned|=bit;
            if(s.matched) matched|=bit;
            if(s.evaluated) evaluated|=bit;
            if(s.foreign) foreign|=bit;
            if(s.failed) failed|=bit;
        }
        return R"({"roots":)"+std::to_string(roots)+R"(,"owned":)"+std::to_string(owned)+
            R"(,"matched":)"+std::to_string(matched)+R"(,"results":)"+std::to_string(evaluated)+
            R"(,"foreign":)"+std::to_string(foreign)+R"(,"failed":)"+std::to_string(failed)+
            R"(,"binds":)"+std::to_string(bindings)+R"(,"releases":)"+std::to_string(releases)+
            R"(,"faults":)"+std::to_string(faults)+"}";
    }
};
}
