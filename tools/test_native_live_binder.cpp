#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>
namespace GakuStage {
struct NativeLiveBinderTest {
    using B=NativeLiveBinder;
    using IL=UnityIl2CppBridge;
    inline static int env=22,timeline=33,source,awaiter,list,instance,actor,role;
    inline static int consumed,cancelled,disposed,freed,attached;
    inline static bool done,throws;
    inline static std::vector<void*> cast;
    static void* Method(const char* s) {return const_cast<char*>(s);}
    static void* Invoke(void* m,void* obj,void** args,void** ex) {
        std::string_view name(static_cast<char*>(m));
        if(name=="IsCompleted"){assert(obj==&awaiter);return &done;}
        if(name=="GetResult"){assert(done && obj==&awaiter);++consumed;if(throws)*ex=&instance;return nullptr;}
        if(name=="Cancel"){assert(obj==&source);++cancelled;return nullptr;}
        if(name=="Dispose"){assert(obj==&source);++disposed;return nullptr;}
        if(name=="get_Actors")return &list;
        if(name=="get_CampusTimeline")return &timeline;
        if(name=="get_Environment")return env ? &env : nullptr;
        if(name=="go" || name=="scene")return obj;
        if(name=="Add"){assert(obj==&list);cast.push_back(args[0]);return nullptr;}
        if(name=="Clear"){cast.clear();return nullptr;}
        assert(false);return nullptr;
    }
    static void Prepare(B& b,IL& il) {
        consumed=cancelled=disposed=freed=attached=0;
        done=throws=false;
        env=22;
        b.owner=11;b.stage=22;b.scene=33;
        b.binderPin=&instance;b.listPin=&list;b.sourcePin=&source;b.awaiterPin=&awaiter;
        b.phase=B::Phase::Pending;b.deadline=GetTickCount64()+30000;
        b.completed=Method("IsCompleted");b.finish=Method("GetResult");
        b.cancel=Method("Cancel");b.dispose=Method("Dispose");
        b.listClear=Method("Clear");b.listAdd=Method("Add");
        b.api.objectClass=b.api.fromType=il.gcTarget=il.objectUnbox=[](void* v){return v;};
        b.api.assignable=[](void* t,void* a){return t==&role && a==&actor;};
        il.methodGetParam=[](void*,uint32_t)->void*{return &role;};
        il.gcFree=[](void*){++freed;};
        il.runtimeInvoke=Invoke;
        il.classGetMethod=[](void*,const char* n,int){return Method(n);};
        il.mComponentGetGo=Method("go");il.mGoGetScene=Method("scene");
    }
    static void Run(){
        IL il; B b;
        auto tick=[&](int session=11,bool ok=true){return b.Tick(il,session,22,33,0,nullptr,[&]{++attached;return ok;});};
        assert(b.Tick(il,0,22,33,0,nullptr,[]{return true;})==-1);
        assert(b.Retire(il,nullptr));
        Prepare(b,il);
        assert(tick()==2 && tick()==2 && !attached && !consumed);
        done=true;
        assert(tick()==1 && tick()==1 && attached==1 && consumed==1 && disposed==1);
        assert(b.SetCast(il,{nullptr,&actor,nullptr}) && cast.size()==2 && !cast[0] && cast[1]==&actor);
        assert(!b.SetCast(il,{&source,nullptr,nullptr}) && cast.size()==2);
        assert(b.SetCast(il,{}) && cast.empty());
        assert(b.Retire(il,nullptr) && freed==4 && !cancelled);
        Prepare(b,il);
        assert(!b.Retire(il,nullptr) && !b.Retire(il,nullptr) && cancelled==1 && !freed);
        done=true;throws=true;
        assert(b.Retire(il,nullptr) && !attached && consumed==1 && disposed==1 && freed==4);
        Prepare(b,il);
        assert(tick(41)==2 && cancelled==1);done=true;
        assert(tick(41)==-1 && !attached && consumed==1);
        assert(b.Retire(il,nullptr));
        Prepare(b,il);done=true;throws=true;
        assert(tick()==-1 && tick()==-1 && !attached && consumed==1);
        assert(b.Retire(il,nullptr));
        Prepare(b,il);done=true;env=0;
        assert(tick()==-1 && !attached && b.Retire(il,nullptr));
        Prepare(b,il);done=true;env=0;b.optionalEnvironment=true;
        assert(tick()==1 && attached==1 && b.Retire(il,nullptr));
        Prepare(b,il);done=true;env=99;b.optionalEnvironment=true;
        assert(tick()==-1 && !attached && b.Retire(il,nullptr));
        Prepare(b,il);done=true;env=99;
        assert(tick()==-1 && !attached && b.Retire(il,nullptr));
        Prepare(b,il);done=true;
        assert(tick(11,false)==-1 && tick()==-1 && attached==1 && b.Retire(il,nullptr));
        Prepare(b,il);b.deadline=0;
        assert(tick()==2 && cancelled==1);done=true;
        assert(tick()==-1 && !attached && b.Retire(il,nullptr));
        std::puts("NativeLiveBinder async lifecycle and cast OK");
    }
};
}
int main(){GakuStage::NativeLiveBinderTest::Run();}

