#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/StageVirtualCast.hpp"
#include <cassert>
#include <cstdio>
#include <string_view>

namespace GakuStage {
struct StageVirtualCastTest {
    using V = StageVirtualCast;
    using IL = UnityIl2CppBridge;
    struct List { int count{}; std::array<int,3> keys{}; };
    struct Array { char header[32]{}; void* item{}; };
    struct Node {
        bool alive{true};
        int scene{33};
        Node *parent{}, *actor{};
        Array pos, rot;
        V::Source source{nullptr,1.f};
        List defs{3,{10,10,18}}, results, empty;
        List* binds{&defs};
        int writes{}, failReads{};
        float sweat{};
        bool failReadback{}, refuseDetach{}, incomplete{};
    };
    inline static int pins{};
    inline static std::string order;
    static void* Key(const char* s) { return const_cast<char*>(s); }
    static void* Invoke(void* method,void* obj,void** args,void** ex) {
        std::string_view m(static_cast<char*>(method));
        if (m=="alive") return &static_cast<Node*>(args[0])->alive;
        if (m=="get_Count") return &static_cast<List*>(obj)->count;
        auto& n=*static_cast<Node*>(obj);
        if (m=="go" || m=="transform") return obj;
        if (m=="scene") return &n.scene;
        if (m=="get_SweatWeight") return &n.sweat;
        if (m=="set_SweatWeight") {n.sweat=*static_cast<float*>(args[0]);return nullptr;}
        if (m=="parent") return n.parent;
        if (m=="children") return std::string_view(static_cast<char*>(args[0]))=="position" ? &n.pos : &n.rot;
        if (m=="get_sourceCount") { static int one=1; return &one; }
        if (m=="GetSource") return &n.source;
        if (m=="SetSource") {
            assert(*static_cast<int*>(args[0])==0);
            n.source=*static_cast<V::Source*>(args[1]);
            return nullptr;
        }
        if (m=="getActor") {
            if (n.failReads) { --n.failReads; *ex=obj; return nullptr; }
            return n.actor;
        }
        if (m=="setActor") {
            auto* actor=static_cast<Node*>(args[0]);
            if (!actor && n.refuseDetach) { *ex=obj; return nullptr; }
            n.actor=actor;
            ++n.writes;
            order+=actor ? '+' : '-';
            if (actor) {
                n.results.count=n.binds->count-int(n.incomplete);
                for (auto* child:{n.pos.item,n.rot.item})
                    if (child) static_cast<Node*>(child)->source.transform=actor;
                if (n.failReadback) ++n.failReads;
            } else {
                // Simulate the version that clears _binds during unbind.
                *n.binds={};
                n.results.count=0;
            }
            return nullptr;
        }
        assert(false);
        return nullptr;
    }
    IL il{};
    V cast;
    Node roots[3], pos[3], rot[3], a,b,c,other;
    StageVirtualCastTest() {
        assert(!pins);
        order.clear();
        il.runtimeInvoke=Invoke;
        il.gcNew=[](void* obj,bool)->void* { assert(obj); ++pins; return new void*(obj); };
        il.gcTarget=[](void* p) { return *static_cast<void**>(p); };
        il.gcFree=[](void* p) { assert(p && pins>0); --pins; delete static_cast<void**>(p); };
        il.objectUnbox=il.classGetType=il.typeGetObject=[](void* p){return p;};
        il.mComponentGetGo=Key("go");
        il.mGoGetScene=Key("scene");
        il.classGetMethod=[](void*,const char* name,int){return Key(name);};
        il.classGetMethods=[](void*,void** iter)->void* {
            if (!*iter) return *iter=Key("GetSource");
            if (std::strcmp(static_cast<char*>(*iter),"GetSource")==0) return *iter=Key("SetSource");
            return nullptr;
        };
        il.methodGetName=[](void* p){return static_cast<const char*>(p);};
        il.methodGetParamCount=[](void* p)->uint32_t {return *static_cast<char*>(p)=='G' ? 1 : 2;};
        il.methodGetParam=[](void*,uint32_t i){return Key(i ? "ConstraintSource" : "Int32");};
        il.typeGetName=[](void* p){return static_cast<char*>(p);};
        il.arrayLength=[](void* p)->uintptr_t {return static_cast<Array*>(p)->item ? 1 : 0;};
        cast.api.objectClass=[](void*){return Key("List");};
        cast.api.get=[](void* obj,void* f,void* out){
            auto& n=*static_cast<Node*>(obj);
            *static_cast<void**>(out)=std::strcmp(static_cast<char*>(f),"_binds")==0 ? n.binds : &n.results;
        };
        cast.api.setObject=[](void* obj,void* f,void* value){
            assert(std::strcmp(static_cast<char*>(f),"_binds")==0);
            static_cast<Node*>(obj)->binds=static_cast<List*>(value);
        };
        cast.scene=33;
        cast.getActor=Key("getActor"); cast.setActor=Key("setActor"); cast.alive=Key("alive");
        cast.getTransform=Key("transform"); cast.parent=Key("parent"); cast.getChildren=Key("children");
        cast.position=Key("position"); cast.rotation=Key("rotation");
        for (size_t i=0;i<cast.slots.size();++i) {
            auto& s=cast.slots[i];
            auto& root=roots[i];
            root.pos.item=&pos[i]; root.rot.item=&rot[i];
            pos[i].parent=rot[i].parent=&root;
            s.root=il.gcNew(&root,false); s.empty=il.gcNew(&root.empty,false);
            s.binds=Key("_binds"); s.results=Key("_results");
        }
    }
    ~StageVirtualCastTest() {
        cast.Reset(il);
        assert(!pins && !cast.Enabled());
        for (auto& r:roots) {
            assert(r.binds==&r.defs && r.defs.count==3);
            assert((r.defs.keys==std::array<int,3>{10,10,18}));
        }
    }
    void SwapAndRelease() {
        V::Roster roster{};
        roster[1]={&a,&a,&a};
        cast.Sync(il,roster);
        assert(cast.Manages(il,&roots[1]) && !cast.Manages(il,&a));
        assert(cast.Ready(il,1) && !roots[0].actor && roots[1].actor==&a);
        assert(pos[1].source.transform==&a && rot[1].source.transform==&a);
        const int held=pins;
        for (int i=0;i<64;++i) cast.Sync(il,roster);
        assert(order=="+" && pins==held);
        roster[2]={&b,&b,&b};
        cast.Sync(il,roster);
        assert(order=="++" && cast.Ready(il,2));
        order.clear();
        std::swap(roster[1],roster[2]);
        cast.Sync(il,roster);
        assert(order=="--++" && roots[1].actor==&b && roots[2].actor==&a);
        roster[1]={&c,&c,&c}; roster[2]={};
        cast.Sync(il,roster);
        assert(roots[1].actor==&c && !roots[2].actor && !pos[2].source.transform);
        roster[1].head=&other;
        assert(!cast.Matches(il,1,roster[1]));
        cast.Sync(il,roster);
        assert(cast.Matches(il,1,roster[1]) && cast.Ready(il,1));
        pos[1].source.weight=.3f;
        rot[1].source.transform=&other;
        cast.Sync(il,{}); // Motion takes the pose, then Stage reacquires it.
        assert(!cast.PendingRelease() && !roots[1].actor && !pos[1].source.transform);
        assert(pos[1].source.weight==.3f && rot[1].source.transform==&other);
        assert(pins==6 && roots[1].binds==&roots[1].defs && roots[1].defs.count==3);
        rot[1].source.transform=nullptr;
        cast.Sync(il,roster);
        assert(cast.Ready(il,1));
    }
    void AllChanges() {
        Node* actors[]{nullptr,&a,&b,&c,&other};
        for (int slots=1;slots<=3;++slots) {
            std::vector<V::Roster> possible;
            V::Roster next{};
            auto enumerate=[&](auto&& self,int index,unsigned used)->void {
                if (index==slots) {possible.push_back(next);return;}
                for (int k=0;k<=slots+1;++k) {
                    unsigned bit=k ? 1u<<k : 0;
                    if (used&bit) continue;
                    next[index]={actors[k],actors[k],actors[k]};
                    self(self,index+1,used|bit);
                }
            };
            enumerate(enumerate,0,0);
            assert(possible.size()==(slots==1 ? 3 : slots==2 ? 13 : 73));
            for (const auto& from:possible) for (const auto& to:possible) {
                cast.Sync(il,from);
                order.clear();
                cast.Sync(il,to);
                std::string expected;
                for (size_t i=0;i<to.size();++i)
                    if (from[i].controller && from[i].controller!=to[i].controller) expected+='-';
                for (size_t i=0;i<to.size();++i) {
                    void* target=to[i].controller;
                    if (target && from[i].controller!=target) expected+='+';
                    assert(roots[i].actor==target && cast.Ready(il,i)==bool(target));
                    assert(pos[i].source.transform==target && rot[i].source.transform==target);
                }
                assert(order==expected);
            }
            cast.Sync(il,{});
            assert(pins==6);
        }
    }
    void ForeignOwners() {
        V::Roster roster{{{&a},{&b},{&c}}};
        roots[0].actor=&a; roots[0].results.count=3;
        roots[1].actor=&other;
        pos[2].source.transform=&other;
        cast.Sync(il,roster);
        assert(cast.Ready(il,0) && cast.Foreign(1) && cast.Foreign(2) && order.empty());
        cast.Sync(il,{});
        assert(order.empty() && roots[0].actor==&a && roots[1].actor==&other);
        assert(pos[2].source.transform==&other);
        roots[0].actor=roots[1].actor=nullptr;
        cast.Sync(il,roster);
        roots[0].actor=&other; roots[1].actor=nullptr;
        cast.Sync(il,roster);
        cast.Sync(il,roster);
        cast.Reset(il);
        assert(order=="++" && roots[0].actor==&other && !roots[1].actor);
    }
    void AppearanceAndDespawn() {
        V::Roster roster{{{&a},{&b},{&c}}};
        cast.Sync(il,roster);
        for (int i=0;i<2;++i) {
            cast.slots[i].channels[2]={Key("get_SweatWeight"),Key("set_SweatWeight"),Key("get_SweatWeight"),{.3f},false};
            roots[i].sweat=.7f;
        }
        a.sweat=.7f; b.sweat=.8f;
        c.alive=false;
        std::array<int,3> ids{1,2,3}, selected{1,2,4};
        assert(!cast.DropRemoved(il,ids,selected,[&](int){return &c;}));
        selected=ids;
        assert(!cast.DropRemoved(il,ids,selected,[&](int){return &other;}));
        assert(cast.DropRemoved(il,ids,selected,[&](int){return &c;}));
        assert((selected==std::array<int,3>{1,2,0}));
        assert(!cast.Current(il,2) && !roots[2].actor && cast.Ready(il,1));
        cast.Sync(il,{});
        assert(a.sweat==.3f && b.sweat==.8f);
    }
    void Failures() {
        V::Roster roster{{{&a},{&b},{&c}}};
        roots[0].failReads=1;
        roots[1].failReadback=true;
        roots[2].incomplete=true;
        cast.Sync(il,roster);
        assert(!roots[0].writes && !roots[1].actor && !pos[1].source.transform);
        assert(!cast.Ready(il,0) && !cast.Ready(il,1) && !cast.Ready(il,2));
        assert(cast.Matches(il,1,roster[1]));
        assert(cast.Current(il,2) && roots[2].actor==&c);
        roots[2].refuseDetach=true;
        cast.Sync(il,{});
        assert(cast.PendingRelease() && roots[2].actor==&c && roots[2].binds==&roots[2].defs);
        roots[2].refuseDetach=false;
        cast.Sync(il,{});
        assert(!cast.PendingRelease() && !roots[2].actor && !rot[2].source.transform);
        a.alive=false; roots[1].failReadback=false; roots[2].scene=34;
        cast.Sync(il,roster);
        assert(!roots[0].writes && cast.Ready(il,1) && !roots[2].actor);
        roots[1].alive=false;
        cast.Sync(il,{});
        assert(roots[1].actor==&b && pins==6);
    }
};
}

int main() {
    using Test=GakuStage::StageVirtualCastTest;
    Test{}.SwapAndRelease();
    Test{}.AllChanges();
    Test{}.ForeignOwners();
    Test{}.AppearanceAndDespawn();
    Test{}.Failures();
    std::puts("StageVirtualCast: 5507 cast transitions, handoff, ownership, constraints and release OK");
}
