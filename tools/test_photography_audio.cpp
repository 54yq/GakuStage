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
            if(name=="pause" || name=="resume")p.paused=name=="pause";
            else assert(false);
            return nullptr;
        };
        PhotographyAudioIsolation audio;
#define SET(n) audio.n=const_cast<char*>(#n)
        SET(player);SET(info);SET(playback);SET(playing);SET(paused);SET(pause);SET(resume);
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
        std::puts("PASS photography room background pause, reassert and release");
        std::puts("PASS concurrent BGM, environment, exam cues, voice, shutter, reused and externally paused players");
        return true;
    }
};
}
int main(){ return GakuStage::PhotographyAudioTest::Run() ? 0 : 1; }
