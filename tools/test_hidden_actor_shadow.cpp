#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>
namespace GakuStage {
struct HiddenActorShadowTest {
    struct Renderer { int mode; bool enabled{true}, forced{}, active{true}; };
    struct Array { uintptr_t padding[4]{}; void* items[4]{}; uintptr_t count{}; Array* groups{}; };
    inline static bool useForce = true;
    inline static int handles = 0;
    static void* Name(const char* n) { return const_cast<char*>(n); }
    static void Run() {
        StagePhotographyPlayback::HiddenClock clock;
        struct MockGraph {
            decltype(clock.identity) identity{};
            int mode=1;
            bool playing=true, fail=false, failPlay=false;
            int plays=0;
            int UpdateMode() const {return mode;}
            bool Playing() const {return playing;}
            bool SetMode(int value) {
                if(fail) return false;
                mode=value;
                if(value==3) playing=false; // Unity 6000.0.77f1
                return true;
            }
            bool Resume(int value) {
                assert(value==mode);
                if(playing) return true;
                ++plays;
                return playing=!failPlay;
            }
        } graph;
        assert(!clock.Hold(graph,3));
        graph.identity.handle=&graph;
        graph.playing=false;
        assert(!clock.Hold(graph,3));
        graph.playing=true;
        assert(clock.Hold(graph,3) && graph.mode==3 && !graph.playing);
        graph.fail=true;
        assert(!clock.Restore(graph));
        graph.fail=false;
        assert(clock.Restore(graph) && graph.mode==1 && graph.playing);
        assert(clock.Hold(graph,3));
        graph.failPlay=true;
        assert(!clock.Restore(graph) && graph.mode==1 && !graph.playing && clock.playPending);
        graph.failPlay=false;
        assert(clock.Restore(graph) && graph.playing && !clock.playPending && graph.plays==3);
        for(int i=0;i<8;++i) {
            assert(clock.Hold(graph,3) && !graph.playing);
            assert(clock.Restore(graph) && graph.playing && graph.mode==1);
        }
        assert(clock.Hold(graph,3));
        const int plays=graph.plays;
        graph.mode=2;
        assert(clock.Restore(graph) && graph.mode==2 && !graph.playing && graph.plays==plays);
        graph.playing=true;
        assert(clock.Hold(graph,3));
        ++graph.identity.version;
        assert(clock.Restore(graph) && graph.mode==3 && !graph.playing && graph.plays==plays);
        bool pending=false;
        assert(StagePhotographyPlayback::RestoreClock(graph,3,3,true,pending) && !graph.playing);
        assert(StagePhotographyPlayback::RestoreClock(graph,3,1,false,pending) && !graph.playing);
        assert(graph.mode==1 && graph.plays==plays);
        assert(!clock.Hold(graph,3));
        UnityIl2CppBridge il;
        il.cRenderer = Name("Renderer");
        il.domainGet=[](){return Name("domain");};
        il.domainGetAssemblies=[](void*,size_t* n){static void* v=Name("asm"); *n=1; return &v;};
        il.classGetType=il.typeGetObject=il.objectUnbox=il.gcTarget=il.assemblyGetImage=[](void* p){return p;};
        il.classFromName=[](void*,const char*,const char* n){return Name(n);};
        il.classGetMethod=[](void*,const char* n,int)->void* {
            return !useForce && strstr(n,"forceRenderingOff") ? nullptr : Name(n);
        };
        il.classGetMethods=[](void*,void**){return Name("GetComponentsInChildren");};
        il.methodGetName=[](void* p){return static_cast<const char*>(p);};
        il.methodGetParamCount=[](void*){return 2u;};
        il.methodGetParam=[](void*,uint32_t i){return Name(i?"Boolean":"System.Type");};
        il.typeGetName=[](void* p){return static_cast<char*>(p);};
        il.mComponentGetGo=Name("go");
        il.mRendererGetEnabled=Name("enabled");
        il.mRendererSetEnabled=Name("setEnabled");
        il.gcNew=[](void* p,bool){++handles;return p;};
        il.gcFree=[](void*){--handles;};
        il.arrayLength=[](void* p){return static_cast<Array*>(p)->count;};
        il.runtimeInvoke=[](void* m,void* p,void** args,void**)->void* {
            std::string_view n(static_cast<char*>(m));
            if(n=="GetComponentsInChildren" && std::string_view(static_cast<char*>(args[0]))=="VLActorShadowGroup")
                return static_cast<Array*>(p)->groups;
            if(n=="GetComponentsInChildren" || n=="go") return p;
            assert(n!="SetActive");
            auto& r=*static_cast<Renderer*>(p);
            if(n=="enabled" || n=="get_enabled") return &r.enabled;
            if(n=="get_activeInHierarchy") return &r.active;
            if(n=="get_forceRenderingOff") return &r.forced;
            if(n=="get_shadowCastingMode") return &r.mode;
            if(n=="set_shadowCastingMode") r.mode=*static_cast<int*>(args[0]);
            else if(n=="set_forceRenderingOff") r.forced=*static_cast<bool*>(args[0]);
            else if(n=="setEnabled" || n=="set_enabled") r.enabled=*static_cast<bool*>(args[0]);
            else assert(false);
            return nullptr;
        };
        for(bool force : {true,false}) {
            useForce=force;
            NativePerformance perf;
            Renderer a{0}, b[]{ {1},{2},{3},{0} };
            Array first{{},{&a},1}, spare{{},{&b[0],&b[1],&b[2],&b[3]},4};
            Renderer group{0}, disabled{0,false}, mainGroup{0};
            Array extra{{},{&group,&disabled},2}, main{{},{&mainGroup},1};
            spare.groups=&extra; first.groups=&main;
            perf.actors={{-7,L"",nullptr,&first},{9,L"",nullptr,&spare}};
            perf.actors[0].controller=&first;
            perf.actors[1].controller=&spare;
            perf.bound[0]=-7;
            perf.bindingValid=true;
            perf.casterAudit.Sample(il,{&first},true);
            perf.auditCast=perf.bound;
            assert(a.mode==1);
            perf.TickActorVisibility(il,true);
            assert(a.mode==1 && !a.forced && a.enabled);
            for(auto& r:b) assert(!r.mode && !r.enabled && r.forced==force);
            assert(!perf.HiddenActorAO(il,&first) && perf.HiddenActorAO(il,&spare));
            assert(!perf.HiddenActorAO(il,&group) && !perf.HiddenActorAO(il,nullptr));
            assert(mainGroup.enabled && !group.enabled && !disabled.enabled);
            assert(perf.HiddenActorShadowGroups()==1 && !perf.HiddenCasterLeaks());
            group.enabled=b[1].enabled=true;
            b[1].mode=1;
            perf.nextActorVisibilityScan=0;
            perf.TickActorVisibility(il,true);
            assert(!b[1].mode && !b[1].enabled && !group.enabled && perf.HiddenActorRendererCount()==4);
            auto next=perf.bound;
            next[0]=9;
            assert(perf.PrepareActorVisibility(il,next));
            assert(group.enabled && !perf.HiddenActorAO(il,&spare) && b[1].enabled && !b[1].forced);
            perf.TickActorVisibility(il,true,&next);
            assert(perf.bound[0]==-7 && b[1].enabled);
            perf.bound[0]=9;
            perf.TickActorVisibility(il,true);
            for(int i=0;i<4;++i) assert(b[i].mode==(i+1)%4 && b[i].enabled && !b[i].forced);
            assert(perf.HiddenActorAO(il,&first) && !perf.HiddenActorAO(il,&spare));
            assert(!a.mode && !mainGroup.enabled && group.enabled && !disabled.enabled);
            perf.TickActorVisibility(il,false);
            assert(!perf.HiddenActorAO(il,&first) && !perf.HiddenActorAO(il,&spare));
            assert(!a.mode && !a.forced && a.enabled && !handles && mainGroup.enabled);
            perf.bound[0]=-7;
            perf.TickActorVisibility(il,true);
            perf.bindingValid=false;
            perf.TickActorVisibility(il,true);
            assert(!handles && b[2].mode==3 && b[2].enabled && !b[2].forced);
        }
        std::puts("PASS hidden actors: shadow modes, external rewrite, cast swap, recovery, fallback, release");
    }
};
}
int main(){GakuStage::HiddenActorShadowTest::Run();}
