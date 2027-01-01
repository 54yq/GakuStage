#include "../src/PhotographyAudioIsolation.hpp"
#if __has_include("../src/ExamCue.hpp")
#include "../src/ExamCue.hpp"
#endif
#include <cassert>
#include <cstdio>

namespace GakuStage {
struct PhotographyAudioTest {
    struct Text {
        uintptr_t header[2]{};
        int size{};
        wchar_t value[128]{};
        Text(const wchar_t* str) { size=static_cast<int>(wcslen(str)); wcscpy_s(value,str); }
    };
    struct Player {
        Text cue;
        uint32_t id;
        bool paused{};
        bool playing{true};
    };
    struct Array { uintptr_t padding[4]; void* entries[6]; };
    static bool Run() {
        assert(!PhotographyAudioIsolation::SceneCue("sud_bgm_produce_2nd-audition-001"));
#if __has_include("../src/ExamCue.hpp")
        for(const auto& cue:ExamCues) assert(!PhotographyAudioIsolation::SceneCue(cue.name));
#endif
        Player music{L"sud_bgm_general_home-01",1}, env{L"sud_se_adv_env-school-inside-quiet-01",2};
        Player exam{L"sud_bgm_produce_3rd-final-audition-01",3}, shutter{L"sud_se_photo_shutter-01",4};
        Player external{L"sud_bgm_general_home-01",5,true}, voice{L"sud_vo_system_photo",6};
        static Array list;
        list={{},{&music,&env,&exam,&shutter,&external,&voice}};
        UnityIl2CppBridge il;
        static int refs=0;
        il.gcNew=[](void* p,bool){++refs;return p;};
        il.gcFree=[](void*){--refs;};
        il.gcTarget=il.objectUnbox=il.typeGetObject=il.classGetType=[](void* p){return p;};
        il.arrayLength=[](void*){return uintptr_t{6};};
        il.mFindObjectsOfType=const_cast<char*>("find");
        il.runtimeInvoke=[](void* m,void* obj,void**,void**)->void* {
            std::string_view name(static_cast<char*>(m));
            if(name=="find")return &list;
            auto& p=*static_cast<Player*>(obj);
            if(name=="info"){
                static void* fields[2];
                fields[1]=&p.cue;
                return fields;
            }
            if(name=="playback")return &p.id;
            if(name=="playing")return &p.playing;
            if(name=="paused")return &p.paused;
            if(name=="stop"){p.playing=false;return nullptr;}
            if(name=="pause" || name=="resume")p.paused=name=="pause";
            else assert(false);
            return nullptr;
        };
        PhotographyAudioIsolation audio;
#define SET(n) audio.n=const_cast<char*>(#n)
        SET(player);SET(info);SET(playback);SET(playing);SET(paused);SET(pause);SET(resume);SET(stop);
#undef SET
        audio.Tick(il,true,nullptr);
        assert(music.paused && env.paused && external.paused && audio.Count()==2);
        assert(!shutter.paused && !voice.paused && !exam.paused);
        music.paused=false;
        audio.Tick(il,true,nullptr);
        assert(music.paused && audio.Count()==2);
        env.id=42;
        audio.Tick(il,false,nullptr);
        assert(env.paused && external.paused && !music.paused && !refs && !audio.Count());
        audio.Tick(il,true,nullptr);
        assert(music.paused && audio.Count()==1);
        audio.Tick(il,false,nullptr);
        assert(!music.paused && !refs);
        Player room{L"sud_se_general_photo_background_danceroom-01",7};
        Player other{L"sud_se_general_photo_background_other-02",8};
        Player click{L"sud_se_general_photo_shutter-01",9};
        list={{},{&room,&other,&click,&exam,&voice,&external}};
        audio.Tick(il,true,nullptr);
        if (!room.paused || !other.paused || audio.Count()!=2) {
            std::puts("FAIL photography background still playing");
            return false;
        }
        assert(!click.paused && !exam.paused && !voice.paused);
        room.paused=false;
        audio.Tick(il,true,nullptr);
        assert(room.paused);
        audio.Tick(il,false,nullptr);
        assert(!room.paused && !other.paused && external.paused && !refs);
        Player idle{L"sud_vo_system_photo_hmsz_cmmn_0-0-wait-02",10};
        Player second{L"sud_vo_system_photo_other_cmmn_0-0-wait-05",11,true};
        Player reaction{L"sud_vo_system_photo_hmsz_cmmn_0-0-reaction-01",12};
        list={{},{&idle,&second,&reaction,&exam,&click,&external}};
        audio.Tick(il,true,nullptr);
        assert(!idle.playing && !idle.paused && second.paused && second.playing && reaction.playing);
        assert(audio.Count()==0 && audio.stopped==1 && exam.playing && click.playing);
        using A=PhotographyAudioIsolation;
        static int forwarded=0,callbacks=0;
        A::original=[](void* actor,void*,int32_t delay,void*,void* ct,void* method)->A::Task {
            assert(delay==42 && ct==actor && method==actor);
            ++forwarded;return {actor,7};
        };
        audio.bridge=&il; A::current=&audio; A::ownerThread.store(GetCurrentThreadId());
        audio.lastWait=&idle;
        audio.readField=[](void*,void* f,void* out){*static_cast<void**>(out)=&static_cast<Player*>(f)->cue;};
        auto request=[&](Text& id,void* done=nullptr){return A::Voice(&idle,&id,42,done,&idle,&idle);};
        assert(!request(second.cue).source && !request(idle.cue).source && forwarded==0);
        Player picked{L"opaque-id",13};
        audio.lastWait=&picked;
        Text sameId{L"opaque-id"};
        assert(!request(sameId).source && forwarded==0 && audio.blocked==3);
        assert(request(reaction.cue).token==7 && forwarded==1 && audio.passed==1);
        audio.Tick(il,false,nullptr);
        assert(!idle.playing && !refs);
        auto runtime=il.runtimeInvoke;
        il.runtimeInvoke=[](void*,void*,void**,void**)->void*{++callbacks;return nullptr;};
        audio.invokeAction=&idle;
        assert(!request(idle.cue,&idle).source && callbacks==1 && forwarded==1);
        il.runtimeInvoke=runtime;
        audio.VoiceGate(il,{},false,nullptr);
        assert(request(idle.cue).source==&idle && forwarded==2);
        std::puts("PASS idle requests never reach playback, opaque ID, completion, interaction and release");
        std::puts("PASS photography idle voice at entry, new playback, unrelated voices and release");
        std::puts("PASS photography room background pause, reassert and release");
        std::puts("PASS concurrent BGM, environment, exam cues, voice, shutter, reused and externally paused players");
        return true;
    }
};
}
int main(){ return GakuStage::PhotographyAudioTest::Run() ? 0 : 1; }
