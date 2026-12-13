#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
static int typeToken, jobToken;
struct Node {void* handle; uint32_t version;};
static Node nodes[65];
static int inputQueries, count=64, jobs=1, pins;
static volatile double speeds[65];
static int indexOf(void* p){Node n; std::memcpy(&n,p,sizeof(n)); return int(static_cast<Node*>(n.handle)-nodes);}
struct FakeFunctions {
    static void* objectClass(void*){return &typeToken;}
    static void* getField(void*,const char* s){return (void*)s;}
    static void readField(void* p,void* key,void* out){
        auto n=static_cast<Node*>(p);
        if(!strcmp((char*)key,"m_Handle")) *(void**)out=n->handle;
        else *(uint32_t*)out=n->version;
    }
};
struct API {decltype(&FakeFunctions::getField) getField=FakeFunctions::getField; decltype(&FakeFunctions::readField) readField=FakeFunctions::readField; decltype(&FakeFunctions::objectClass) objectClass=FakeFunctions::objectClass;};struct StageActorRuntime {static API GraphReflection(){return {};}};
struct Bridge {
    void* FindClass(const char*,const char* s){return strstr(s,"Job")?&jobToken:&typeToken;}
    void* classGetMethod(void*,const char* s,int){if(strstr(s,"Input")) ++inputQueries;return (void*)s;}
    void* FindMethodWithParams(void* t,const char* s,int n,const char*){return classGetMethod(t,s,n);}
    void* typeGetObject(void* p){return p;}
    void* classGetType(void* p){return p;}
    void* gcNew(void* p,bool){++pins;return p;}
    void gcFree(void*){--pins;}
    void* gcTarget(void* p){return p;}
    void* objectUnbox(void* p){return p;}
    __declspec(noinline) bool ReadBool(void*,void* p){Node n; std::memcpy(&n,p,sizeof(n)); return n.version==1;}
    template<class T> T ReadValue(void* m,void* p,T fallback={}){
        if(strstr((char*)m,"Speed")) return T(speeds[indexOf(p)]);
        if(strstr((char*)m,"Root")) return T(count);
        return T(indexOf(p)==0);
    }
    void* Invoke(void* m,void* p,void** args=nullptr){
        if(strstr((char*)m,"Job")) return indexOf(p)<jobs?&jobToken:nullptr;
        if(strstr((char*)m,"Input")) return &nodes[64];
        return &nodes[*(int*)args[0]];
    }
    __declspec(noinline) bool InvokeSetter(void*,void* p,void** args){speeds[indexOf(p)]=*(double*)args[0];return true;}
};
struct Graph {
    mutable Bridge il;
    void* klass=&typeToken;
    Node identity{nodes,1};
    void* Raw()const{return nodes;}
#include "graph_roots.inl"
};
int main(){
    Graph g;
    for(int i=0;i<65;++i){nodes[i]={nodes+i,1};speeds[i]=i+1;}
    for(jobs=0;jobs<=2;++jobs){
        {Graph::SourcePause hold(g);
         assert(hold.ready==(jobs==1) && hold.savedCount==64-jobs);
         if(hold.ready) assert(hold.campusRoot.handle==nodes && hold.campusRoot.version==1);
         for(int i=0;i<64;++i)assert(speeds[i]==(i<jobs?i+1:0));}
        for(int i=0;i<64;++i)assert(speeds[i]==i+1);
    }
    count=5;jobs=1;nodes[1]=nodes[0];nodes[2].version=2;speeds[3]=0;
    {Graph::SourcePause hold(g);assert(hold.ready && hold.savedCount==1 && speeds[4]==0);}
    assert(speeds[4]==5 && speeds[3]==0 && !inputQueries && !pins);
    int visited=0;
    g.VisitPlayables([&](auto,auto,auto){++visited;});
    assert(visited==4 && inputQueries==2 && !pins);
    puts("PASS: root limit, solver count, duplicate, invalid, zero speed, restore, child traversal");
}
