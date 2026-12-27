#pragma once
#include "UnityStageRuntime.hpp"
#include "StageActorParameters.hpp"
#include "ActorLayout.hpp"

namespace GakuStage {
// Resolve the actor referenced by each offscreen source, even if the screen
// itself has no virtualActorController. Never select a root by scene name alone.
class StageMonitorLinks {
    using IL = UnityIl2CppBridge;
    using Vec = std::array<float,3>;
    struct Source { void* transform{}; float weight{}; };
    struct Link {
        void *root{}, *previous{};
        size_t slot{};
        bool activated{}, assigned{}, delegated{};
    };
    struct Follow {
        void *transform{}, *headConstraint{}, *cameraConstraint{};
        size_t slot{};
        Vec original{};
        Vec written{};
        bool moved{};
    };
    std::vector<Link> links;
    std::vector<Follow> follows;
    void *getActor{}, *setActor{}, *getActive{}, *setActive{}, *parent{}, *getComponent{},
         *getTransform{}, *getPosition{}, *setPosition{}, *getOffset{}, *getWeight{}, *getAxes{},
         *enabled{}, *active{}, *count{}, *sourceAt{}, *constraintClass{}, *actorClass{};
    int scene{};
    unsigned indirect{}, synced{};
    static void Free(IL& il, void* handle) { if (handle) il.gcFree(handle); }
    static std::wstring Name(IL& il, void* go) {
        return LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,go));
    }
    void* Component(IL& il, void* go, void* klass) const {
        if (!go || !klass || !getComponent) return nullptr;
        void* args[]{il.typeGetObject(il.classGetType(klass))};
        return il.Invoke(getComponent,go,args);
    }
    int Add(IL& il, void* root) {
        if (!root || !getActor || !setActor || !getActive || !setActive) return -1;
        auto* go=il.Invoke(il.mComponentGetGo,root);
        if (!go || il.ReadSceneHandle(go)!=scene) return -1;
        const auto name=Name(il,go);
        for (size_t i=0;i<nativeActorSlots;++i) {
            if (name!=L"VirtualActor_0"+std::to_wstring(i)) continue;
            for (const auto& link:links) if (il.gcTarget(link.root)==root) return int(link.slot);
            auto* previous=il.Invoke(getActor,root);
            Link link{il.gcNew(root,false),previous?il.gcNew(previous,false):nullptr,i};
            if (!link.root || (previous && !link.previous)) {
                Free(il,link.root); Free(il,link.previous); return -1;
            }
            links.push_back(link);
            return int(i);
        }
        return -1;
    }
    int Anchor(IL& il, void* tr) {
        for (int depth=0;tr && depth<32;++depth,tr=il.Invoke(parent,tr)) {
            auto* go=il.Invoke(il.mComponentGetGo,tr);
            if (!go || il.ReadSceneHandle(go)!=scene) break;
            if (auto* root=Component(il,go,actorClass)) return Add(il,root);
        }
        return -1;
    }
    bool Full(IL& il, void* c) const {
        return c && enabled && active && getWeight && getAxes && getOffset &&
            il.ReadBool(enabled,c) && il.ReadBool(active,c) &&
            il.ReadValue<int>(getAxes,c,0)==7 && il.ReadValue<float>(getWeight,c,0.f)==1.f &&
            il.ReadValue<int>(count,c,0)==1;
    }
public:
    void Resolve(IL& il, int handle) {
        scene=handle;
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* tr=il.FindClass("UnityEngine","Transform");
        actorClass=il.FindClass("Campus.Common","CampusVirtualActorController");
        constraintClass=il.FindClass("UnityEngine.Animations","PositionConstraint");
        if (!go || !tr || !actorClass) return;
        getActor=il.classGetMethod(actorClass,"get_ActorController",0);
        setActor=il.classGetMethod(actorClass,"SetActorController",1);
        getActive=il.classGetMethod(go,"get_activeSelf",0);
        setActive=il.classGetMethod(go,"SetActive",1);
        getComponent=il.FindMethodWithParams(go,"GetComponent",1,"System.Type");
        getTransform=il.classGetMethod(go,"get_transform",0);
        parent=il.classGetMethod(tr,"get_parent",0);
        getPosition=il.classGetMethod(tr,"get_position",0);
        setPosition=il.classGetMethod(tr,"set_position",1);
        auto* type=il.FindClass("UnityEngine.Animations","ConstraintSource");
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        auto size=module?reinterpret_cast<int32_t(*)(void*,uint32_t*)>(GetProcAddress(module,"il2cpp_class_value_size")):nullptr;
        uint32_t alignment{};
        if (!constraintClass || !type || !size || size(type,&alignment)!=sizeof(Source) || alignment!=alignof(Source)) return;
        sourceAt=il.FindMethodWithParams(constraintClass,"GetSource",1,"Int32");
        count=il.classGetMethod(constraintClass,"get_sourceCount",0);
        enabled=il.classGetMethod(constraintClass,"get_enabled",0);
        active=il.classGetMethod(constraintClass,"get_constraintActive",0);
        getOffset=il.classGetMethod(constraintClass,"get_translationOffset",0);
        getWeight=il.classGetMethod(constraintClass,"get_weight",0);
        getAxes=il.classGetMethod(constraintClass,"get_translationAxis",0);
    }
    template<class Visitor>
    void DiscoverEffects(IL& il,std::string_view timeline,Visitor visit) {
        struct Binding { std::string_view timeline; unsigned mask; };
        static constexpr Binding effects[]{
#include "StageEffectActors.inl"
        };
        for(auto& entry:effects) if(entry.timeline==timeline && actorClass){
            visit(actorClass,[&](void* root,void* go){
                const auto name=Name(il,go);
                for(size_t slot=0;slot<nativeActorSlots;++slot)
                    if((entry.mask&(1u<<slot)) && name==L"VirtualActor_0"+std::to_wstring(slot))
                        Add(il,root);
            });
            break;
        }
    }
    void Discover(IL& il, void* image, void* camera, const actor_parameter_probe::Reflection& reflect) {
        const int direct=Add(il,reflect.Object(image,"virtualActorController"));
        if (!camera || !parent || !getTransform) return;
        auto* go=il.Invoke(il.mComponentGetGo,camera);
        if (!go || il.ReadSceneHandle(go)!=scene) return;
        bool linked=false;
        for (auto key:{"m_LookAt","m_Follow"})
            if (Anchor(il,reflect.Object(camera,key))>=0) linked=true;
        auto* transform=il.Invoke(getTransform,go);
        if (Anchor(il,transform)>=0) linked=true;
        for (auto* node=transform;node && sourceAt && count;node=il.Invoke(parent,node)) {
            auto* constraint=Component(il,il.Invoke(il.mComponentGetGo,node),constraintClass);
            if (!constraint) continue;
            int n=il.ReadValue<int>(count,constraint,0);
            for (int i=0;i<n && i<64;++i) {
                void* args[]{&i};
                auto src=il.ReadValue<Source>(sourceAt,constraint,{},args);
                int slot=Anchor(il,src.transform);
                if (slot<0) continue;
                linked=true;
                // Only fast-forward an unparented, one-to-one head attachment.
                // Parented cameras and blends stay on their native constraint graph.
                auto* headGo=il.Invoke(il.mComponentGetGo,src.transform);
                if (node!=transform || il.Invoke(parent,node) || src.weight!=1.f ||
                    Name(il,headGo)!=L"Head" || !getPosition || !setPosition) continue;
                auto* head=Component(il,headGo,constraintClass);
                if (!Full(il,head) || !Full(il,constraint)) continue;
                if (std::any_of(follows.begin(),follows.end(),[&](const auto& f){return il.gcTarget(f.transform)==node;})) continue;
                Follow f{il.gcNew(node,false),il.gcNew(head,false),il.gcNew(constraint,false),size_t(slot)};
                if (f.transform && f.headConstraint && f.cameraConstraint) {
                    f.original=il.ReadValue<Vec>(getPosition,node,{NAN,NAN,NAN});
                    follows.push_back(f);
                } else {Free(il,f.transform);Free(il,f.headConstraint);Free(il,f.cameraConstraint);}
            }
        }
        if (direct<0 && linked) ++indirect;
    }
    // Monitor and effect discovery can point to the same native Live slot.
    // Keep the camera links, but leave binding and release to its single owner.
    template<class Managed>
    void DelegateTo(IL& il,Managed managed) {
        for (auto& link:links) link.delegated=managed(il.gcTarget(link.root));
    }
    template<class Lookup>
    void Bind(IL& il, Lookup actor) {
        for (auto& link:links) {
            auto* root=il.gcTarget(link.root);
            auto* go=root?il.Invoke(il.mComponentGetGo,root):nullptr;
            if (!go) continue;
            auto* next=actor(link.slot);
            if (link.delegated) {
                link.assigned=next && il.Invoke(getActor,root)==next;
                continue;
            }
            if (next && !il.ReadBool(getActive,go)) {
                bool on=true;void* args[]{&on};
                if (!il.InvokeSetter(setActive,go,args)) continue;
                link.activated=true;
            }
            auto* target=next?next:link.previous?il.gcTarget(link.previous):nullptr;
            if (il.Invoke(getActor,root)!=target) {
                void* args[]{target};
                il.InvokeSetter(setActor,root,args);
            }
            link.assigned=next && il.Invoke(getActor,root)==next;
            if (!next && link.activated) {
                bool off=false;void* args[]{&off};
                if (il.InvokeSetter(setActive,go,args)) link.activated=false;
            }
        }
    }
    template<class Lookup>
    void Sync(IL& il, Lookup headPosition) {
        synced=0;
        for (auto& f:follows) {
            if (std::any_of(links.begin(),links.end(),[&](const Link& l){
                return l.slot==f.slot && l.delegated && !l.assigned;
            })) continue;
            auto* camera=il.gcTarget(f.cameraConstraint);
            auto* head=il.gcTarget(f.headConstraint);
            auto* tr=il.gcTarget(f.transform);
            if (!tr || !Full(il,camera) || !Full(il,head)) continue;
            Vec position=headPosition(f.slot);
            const auto local=il.ReadValue<Vec>(getOffset,head,{NAN,NAN,NAN});
            const auto offset=il.ReadValue<Vec>(getOffset,camera,{NAN,NAN,NAN});
            if (local[0]!=0.f || local[2]!=0.f) continue;
            for (size_t i=0;i<3;++i) position[i]+=local[i]+offset[i];
            if (!Finite(position) || !Finite(f.original)) continue;
            const auto current=il.ReadValue<Vec>(getPosition,tr,{NAN,NAN,NAN});
            if (!Finite(current)) continue;
            if (f.moved && current!=f.written) f.moved=false;
            if (std::hypot(current[0]-position[0],current[1]-position[1],current[2]-position[2])<=.0001f) {
                ++synced;
                continue;
            }
            void* args[]{position.data()};
            if (il.InvokeSetter(setPosition,tr,args)) {
                if (!f.moved) f.original=current;
                f.written=il.ReadValue<Vec>(getPosition,tr,{NAN,NAN,NAN});
                f.moved=Finite(f.written);
                ++synced;
            }
        }
    }
    static bool Finite(const Vec& v) {return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);}
    bool Empty() const {return links.empty();}
    std::string Status() const {
        return R"({"indirectImages":)"+std::to_string(indirect)+R"(,"actors":)"+
            std::to_string(std::count_if(links.begin(),links.end(),[](const Link& l){return l.assigned;}))+
            R"(,"syncedCameras":)"+std::to_string(synced)+"}";
    }
    void Clear(IL& il) {
        Bind(il,[](size_t)->void* {return nullptr;});
        for (auto& l:links) {Free(il,l.root);Free(il,l.previous);}
        for (auto& f:follows) {
            auto* tr=il.gcTarget(f.transform);
            if (tr && f.moved && il.ReadValue<Vec>(getPosition,tr,{NAN,NAN,NAN})==f.written) {
                void* args[]{f.original.data()};il.InvokeSetter(setPosition,tr,args);
            }
            Free(il,f.transform);Free(il,f.headConstraint);Free(il,f.cameraConstraint);
        }
        *this={};
    }
};
}
