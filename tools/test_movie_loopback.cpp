#include <windows.h>
#include <xaudio2.h>
#include <wrl/client.h>
#include <filesystem>
#include <atomic>
#include "../src/StageMovieAudio.hpp"
#include <cassert>
// Exercise process-only capture in this test process. Submit digital silence only.
int main(){
    using namespace GakuStage;
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    Microsoft::WRL::ComPtr<IXAudio2> xa;
    IXAudio2MasteringVoice* master{};
    IXAudio2SourceVoice* voice{};
    WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
    if(FAILED(XAudio2Create(&xa)) || FAILED(xa->CreateMasteringVoice(&master)) ||
       FAILED(xa->CreateSourceVoice(&voice,&fmt))){puts("No output endpoint");return 2;}
    BYTE zeros[48000]{};
    XAUDIO2_BUFFER packet{};
    packet.pAudioData=zeros;packet.AudioBytes=sizeof(zeros);packet.LoopCount=XAUDIO2_LOOP_INFINITE;
    assert(SUCCEEDED(voice->SubmitSourceBuffer(&packet)) && SUCCEEDED(voice->Start()));
    MovieAudio capture;
    std::atomic<int64_t> start{};
    auto path=std::filesystem::path(_wgetenv(L"TEMP"))/L"isolated-silence.pcm";
    if(!capture.Start(path,start)){puts("Process loopback failed");return 3;}
    start=MovieTime();Sleep(1200);capture.End();
    voice->DestroyVoice();master->DestroyVoice();xa.Reset();
    CoUninitialize();
    const auto bytes=std::filesystem::file_size(path);
    printf("Isolated engine, silent PCM: %llu bytes, %.4fs, packets=%d, failure=%d\n",
        bytes,bytes/192000.,int(capture.hasData.load()),int(capture.failed.load()));
    return capture.hasData && !capture.failed && bytes>192000 && bytes<260000 ?0:4;
}
