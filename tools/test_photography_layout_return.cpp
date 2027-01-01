#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>

namespace GakuStage {
struct PhotographyLayoutTest {
    struct Array { char pad[32]; void* items[3]; };
    inline static Array views{}, marks{};
    inline static int controllers[3], targets[3], view, scene=7, other=8, calls[3];
    inline static bool alive=true;
    static void* Method(void*, const char* name, int) {return const_cast<char*>(name);}
    static void* Invoke(void* method,void* obj,void** args,void**) {
        const std::string_view name(static_cast<char*>(method));
        if (name=="find") return &views;
        if (name=="go") return obj;
        if (name=="scene") return &scene;
        if (name=="alive") return &alive;
        if (name=="get_CurrentSceneLayout" || name=="get_ActorLayout") return &view;
        if (name=="GetDataTransforms") return &marks;
        if (name=="GetPhotographyActor") return &controllers[*static_cast<int*>(args[0])];
        if (name=="get_Actor") return obj;
        if (name=="SetActorLayout") {
            int index=int(static_cast<int*>(obj)-controllers);
            assert(index>=0 && index<3 && args[0]==&targets[index]);
            ++calls[index];
            return nullptr;
        }
        assert(false); return nullptr;
    }
    static void Run() {
        UnityIl2CppBridge il;
        il.domainGet=[]()->void*{return &views;};
        il.domainGetAssemblies=[](void*,size_t* n){static void* a=&views;*n=1;return &a;};
        il.assemblyGetImage=il.classGetType=il.typeGetObject=il.gcTarget=il.objectUnbox=[](void* p){return p;};
        il.classFromName=[](void* v,const char*,const char*){return v;};
        il.classGetMethod=Method;
        il.gcNew=[](void* p,bool){return p;};
        il.gcFree=[](void*){};
        il.arrayLength=[](void* a)->uintptr_t{return a==&views?1:3;};
        il.runtimeInvoke=Invoke;
        il.mFindObjectsOfType=Method(nullptr,"find",0);
        il.mComponentGetGo=Method(nullptr,"go",0);
        il.mGoGetScene=Method(nullptr,"scene",0);
        NativePerformance perf;
        perf.objectAlive=Method(nullptr,"alive",0);
        perf.engineLayoutSetter=Method(nullptr,"SetActorLayout",1);
        perf.discoveredScene=scene;
        views.items[0]=&view;
        for(int i=0;i<3;++i) {
            marks.items[i]=&targets[i];
            NativePerformance::Actor a{};
            a.id=i+10; a.controller=&controllers[i];
            perf.actors.push_back(a);
        }
        // Exercise real preparation failures without a running Unity graph.
        std::string event;
        perf.actorReturnLog.context=&event;
        perf.actorReturnLog.write=[](void* context,GakuLogLevel,const char* message){
            *static_cast<std::string*>(context)=message;
        };
        const auto prepare=[&] {
            return perf.PreparePhotographyPlacement(il,{10},0.,{},{});
        };
        assert(prepare()==NativePerformance::PhotographyPreparation::Failed);
        assert(event.find("[PhotoCast] phase=root_missing slot=0 actor=10")!=std::string::npos);
        assert(event.find("activeBones=-1 player=0 graphValid=0")!=std::string::npos);
        perf.CancelPhotographyPreparation(il);
        perf.actors[0].root=&controllers[0];
        assert(prepare()==NativePerformance::PhotographyPreparation::Failed);
        assert(event.find("phase=player_unavailable")!=std::string::npos);
        perf.CancelPhotographyPreparation(il);
        perf.actors[0].root=nullptr;
        event.clear();
        perf.engineLive=true;
        perf.CastEvent("request",0,10);
        assert(event.empty());
        perf.engineLive=false;
        perf.actorReturnLog={};
        perf.bound={12,10,11};
        perf.ReturnPhotographyLayout(il,{});
        assert(calls[0]==1 && calls[1]==1 && calls[2]==1);
        perf.ReturnPhotographyLayout(il,{11,0,0});
        assert(calls[0]==2 && calls[1]==1 && calls[2]==2);
        perf.actors[0].actorsAdded=true;
        marks.items[1]=nullptr;
        perf.ReturnPhotographyLayout(il,{});
        assert(calls[0]==2 && calls[1]==1 && calls[2]==3);
        perf.discoveredScene=other;
        perf.ReturnPhotographyLayout(il,{});
        assert(calls[2]==3);
        puts("Photo layout: reversed cast, retained actor, added actor, missing mark, other room OK");
    }
};
}
int main(){GakuStage::PhotographyLayoutTest::Run();}
