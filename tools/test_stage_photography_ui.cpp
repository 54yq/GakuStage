#include "../src/StagePhotographyUi.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
struct Mock {
    int scene=7, writes{}, probes{}, pins{};
    bool visible=true, ready=true;
    struct List { char pad[32]; void* items[2]; } list{};
    uintptr_t count=1;
    void *mFindObjectsOfType=&list, *mComponentGetGo=this;
    void* FindClass(const char*,const char* n){++probes;assert(!strcmp(n,"PhotographyPhotoContentView"));return ready?this:nullptr;}
    void* classGetMethod(void*,const char* n,int arity){assert(!strcmp(n,arity?"SetUIVisible":"GetUIActive"));return this;}
    void* typeGetObject(void* v){return v;}
    void* classGetType(void* v){return v;}
    void* Invoke(void* m,void* o,void** =nullptr){list.items[0]=list.items[1]=this;return m==&list?&list:o;}
    void* gcNew(void* p,bool){++pins;return p;}
    void gcFree(void*){--pins;}
    uintptr_t arrayLength(void*){return count;}
    int ReadSceneHandle(void*){return scene;}
    template<class T>T ReadValue(void*,void*,int){return visible;}
    bool InvokeSetter(void*,void*,void** v){visible=*static_cast<bool*>(v[0]);++writes;return true;}
};
int main(){
    GakuStage::StagePhotographyUi ui;
    Mock m;
    ui.Loaded(m,7,0);assert(!m.probes);
    ui.Arm();ui.Loaded(m,7,1);assert(!m.visible && m.writes==1);
    m.visible=true;
    for(int i=0;i<10000;++i)ui.Loaded(m,7,i);
    assert(m.visible && m.probes==1);
    ui.Release(m,7);assert(m.writes==1);
    m.visible=false;ui.Arm();ui.Loaded(m,7,2);ui.Release(m,7);assert(!m.visible && m.writes==1);
    m.visible=true;m.ready=false;ui.Arm();ui.Loaded(m,7,0);m.ready=true;
    ui.Loaded(m,7,50);assert(m.visible);ui.Loaded(m,7,201);assert(!m.visible);
    ui.Release(m,7);assert(m.visible && m.writes==3);
    ui.Arm();ui.Release(m,7);ui.Loaded(m,7,0);assert(m.visible);
    m.count=2;ui.Arm();for(int i=0;i<10;++i)ui.Loaded(m,7,250*i);
    assert(!ui.attempts && m.visible && !m.pins);
    m.count=1;ui.Arm();ui.Loaded(m,7,0);ui.Release(m,8);assert(!m.visible && !m.pins);
    puts("PASS native photo UI: once per mount, manual reopen, hidden entry, delayed view, cancel, unload, ambiguous view, scene change");
}
