#include "../src/CampusExamAudio.hpp"
#include <cassert>
#define GetModuleHandleW(name) reinterpret_cast<HMODULE>(1)
#define private public
#include "../src/SceneBgmSuppressor.hpp"
#undef private
#undef GetModuleHandleW
#include <cstdio>

namespace GakuStage {
// Fake managed objects and completions; no installation or live game needed.
struct CampusExamAudioTest {
    inline static int player,scene,source,handle,token,task,kind,block,offset,plays,stops,consumed;
    inline static bool done=true,active=true,suspended=false,scenePaused=false;
    inline static int64_t ms;
    inline static float gain=1.f;
    inline static void* result=&player;
    static void* Invoke(void* method,void* obj,void** args,void**) {
        std::string_view m(static_cast<char*>(method));
        if(m=="complete")return &done;
        if(m=="finish"){++consumed;return result;}
        if(m=="current")return &scene;
        if(m=="getSource")return &source;
        if(m=="getPlayer")return &handle;
        if(m=="getVolume")return &gain;
        if(m=="volume")gain=*static_cast<float*>(args[0]);
        if(m=="playing")return &active;
        if(m=="paused")return obj==&scene?&scenePaused:&suspended;
        if(m=="pause" || m=="resume")(obj==&scene?scenePaused:suspended)=m=="pause";
        if(m=="getTime")return &ms;
        if(m=="setBlock")block=*static_cast<int*>(args[0]);
        if(m=="play" || m=="playAt") {
            assert(obj==&player);
            offset=args?*static_cast<int*>(args[0]):0;
            ++plays;ms=offset-(block?std::lround(ExamCues[0].Loop()*1000):0);suspended=false;
        }
        if(m=="stop") {assert(obj==&player);++stops;}
        return nullptr;
    }
    static void Run() {
        CampusExamAudio a;
        UnityIl2CppBridge il;
        il.gcNew=[](void* o,bool){return o;};
        il.gcTarget=il.objectUnbox=[](void* o){return o;};
        il.gcFree=[](void*){};
        il.runtimeInvoke=Invoke;
        il.ready=true;
        SceneBgmSuppressor bus;
        static float cri=.8f;
        bus.criModule_=reinterpret_cast<HMODULE>(1);
        bus.getCriVolume_=[](const char*,float* v){*v=cri;};
        bus.setCriVolume_=[](const char*,float v){cri=v;};
        bus.getUnityVolume_=const_cast<char*>("getVolume");
        bus.setUnityVolume_=const_cast<char*>("volume");
        bus.Tick(il,true,nullptr);assert(cri==0 && gain==0);
        bus.Tick(il,true,nullptr,true);assert(cri==.8f && gain==0);
        gain=1;bus.Tick(il,true,nullptr,true);assert(cri==.8f && gain==0);
        bus.Tick(il,true,nullptr);assert(cri==0 && gain==0);
        bus.Tick(il,false,nullptr);assert(cri==.8f && gain==1);
        cri=0;bus.Tick(il,true,nullptr);bus.Tick(il,true,nullptr,true);assert(cri==0);
        bus.Release(il,nullptr);assert(gain==1 && cri==0);
        const auto& hif=ExamCues[3];
        for(int target:{59813,66487,72342,74801}){
            double t=target*.001;
            assert(hif.SeekMs(t)==target && hif.Block(t)==1);
            assert(std::abs(hif.Readback(t,target-15238+120)-t-.120)<1e-6);
        }
        a.api.valid=true;
        a.api.klass=[](void*)->void*{return &kind;};
        a.api.player=&kind;
#define BIND(n) a.api.n=const_cast<char*>(#n)
        BIND(complete);BIND(finish);BIND(current);BIND(getSource);BIND(getPlayer);
        BIND(getVolume);BIND(volume);BIND(playing);BIND(paused);BIND(pause);BIND(resume);
        BIND(getTime);BIND(setBlock);BIND(play);BIND(playAt);BIND(stop);BIND(cancel);
        BIND(dispose);BIND(sourceStop);
#undef BIND
        const auto& cue=ExamCues[0];
        a.loading={&cue,&token,nullptr,&task};
        assert(a.Poll(il,nullptr) && a.Ready());
        scenePaused=true;a.Scene(il,true);a.Scene(il,false);assert(scenePaused);
        scenePaused=false;a.Scene(il,true);assert(scenePaused);
        scenePaused=false;a.Scene(il,true);assert(scenePaused);
        a.Tick(il,true,true,.5f,-1,nullptr);
        assert(plays==1 && a.Running() && gain==.5f);
        ms=1234;a.Tick(il,true,true,.5f,-1,nullptr);
        assert(a.Position()==1.234);
        a.Tick(il,false,true,0,-1,nullptr);
        assert(!a.Running() && suspended && gain==0 && a.Position()==1.234);
        a.Tick(il,false,true,.5f,cue.Loop()+.25,nullptr);
        assert(plays==1);
        a.Tick(il,true,true,.5f,-1,nullptr);
        assert(plays==2 && block==1 && offset==cue.SeekMs(cue.Loop()+.25));
        assert(std::abs(a.Position()-cue.Loop()-.25)<.001);
        ms=static_cast<int64_t>(cue.Length()*1000);
        a.Tick(il,true,true,.5f,-1,nullptr);
        assert(a.Position()>=cue.Loop() && a.Position()<cue.Length());
        a.Tick(il,true,false,.5f,cue.Length()-.01,nullptr);
        ms=50;a.Tick(il,true,false,.5f,-1,nullptr);
        assert(a.Ended() && !a.Running() && a.Position()==cue.Length());
        a.Tick(il,true,true,1,0,nullptr);
        assert(a.Running() && !a.Ended() && block==0);
        result=nullptr;a.loading={&ExamCues[1],&token,nullptr,&task};
        assert(!a.Poll(il,nullptr) && a.Failed() && a.Active()==cue.name && stops==0);
        a.Retry();a.loading={&ExamCues[2],&token,nullptr,&task};
        a.Request(il,cue.name,nullptr);
        assert(a.loading.cancelled && !a.Poll(il,nullptr) && consumed==3);
        a.Request(il,"",nullptr);a.Scene(il,false);
        assert(!a.Ready() && !scenePaused && stops==1 && !a.Pending());
        a.Shutdown(il);assert(stops==1);
        std::puts("PASS native exam lifecycle with mocked game player");
    }
};
}
int main(){GakuStage::CampusExamAudioTest::Run();}
