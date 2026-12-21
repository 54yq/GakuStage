#include "../src/UnityStageRuntime.hpp"
#include "../src/RoarAudio.hpp"
#include <cassert>
#include <cstdio>

int wmain(int argc,wchar_t** argv) {
    using GakuStage::RoarAudio;
    assert(argc==2);
    assert(RoarAudio::ExamFrame(99,100,20)==99);
    assert(RoarAudio::ExamFrame(100,100,20)==20);
    assert(RoarAudio::ExamFrame(185,100,20)==25);
    assert(RoarAudio::ExamFrame(185,100,0)==185);
    unsigned count=0;
    for (auto& e:std::filesystem::directory_iterator(argv[1])) {
        auto p=e.path();
        if(!p.filename().wstring().starts_with(L"sud_bgm_produce_") || p.extension()!=L".wav") continue;
        RoarAudio audio;
        assert(audio.OpenExam(p));
        const double duration=audio.ExamDuration();
        assert(duration>1 && audio.ExamPosition(true)==0);
        assert(audio.Seek(duration*.75));
        assert(std::abs(audio.ExamPosition(true)-duration*.75)<.00003);
        unsigned frame{};
        std::ifstream(p.replace_extension(".loop"))>>frame;
        assert(frame>0);
        assert(audio.Seek(duration+.125));
        assert(std::abs(audio.ExamPosition(true)-(frame/48000.+.125))<.00003);
        audio.Volume(0.f);
        assert(audio.Seek(duration-.04));
        assert(audio.Playing(true));
        for(int i=0;i<100 && audio.Position()<duration+.03;++i) Sleep(10);
        assert(audio.Playing(false));
        const double stopped=audio.ExamPosition(true);
        assert(audio.Position()>duration);
        assert(std::abs(stopped-(frame/48000.+audio.Position()-duration))<.00003);
        Sleep(20);
        assert(audio.ExamPosition(true)==stopped);
        assert(audio.Seek(duration-.04,false) && !audio.ExamRepeating());
        assert(audio.Playing(true));
        for(int i=0;i<100 && audio.HasBuffer();++i) Sleep(10);
        assert(!audio.HasBuffer());
        assert(audio.ExamPosition(false)==duration);
        audio.Reset();
        assert(!audio.ExamDuration() && !audio.ExamPosition(false));
        ++count;
    }
    assert(count>0);
    std::printf("PASS %u exam tracks\n",count);
}
