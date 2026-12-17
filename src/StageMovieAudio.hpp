#pragma once
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl/implements.h>
#include <thread>
#include <fstream>
#pragma comment(lib,"Mmdevapi.lib")

namespace GakuStage {
// WASAPI packet timestamps use QPC converted to 100 ns units.
inline int64_t MovieTime() {
    LARGE_INTEGER now{},freq{};
    QueryPerformanceCounter(&now); QueryPerformanceFrequency(&freq);
    return (now.QuadPart/freq.QuadPart)*10000000 +
        (now.QuadPart%freq.QuadPart)*10000000/freq.QuadPart;
}
struct GameAudioActivation final: Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
    IActivateAudioInterfaceCompletionHandler,Microsoft::WRL::FtmBase> {
    HANDLE done=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    Microsoft::WRL::ComPtr<IAudioClient> client;
    ~GameAudioActivation(){ if(done)CloseHandle(done); }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override {
        Microsoft::WRL::ComPtr<IUnknown> value;
        HRESULT hr=E_FAIL;
        if(SUCCEEDED(op->GetActivateResult(&hr,&value)) && SUCCEEDED(hr) && value) value.As(&client);
        SetEvent(done);
        return S_OK;
    }
};

// Keep original QPC stamps, including for GPU requests completed after a pause.
class MovieCuts {
    struct Cut { int64_t from,to,prior; };
    std::mutex mutex;
    std::vector<Cut> cuts;
public:
    void Hold(bool pause,int64_t now){
        std::lock_guard lock(mutex);
        if(!cuts.empty() && !cuts.back().to){
            if(!pause)cuts.back().to=now;
        }else if(pause){
            auto prior=cuts.empty()?0:cuts.back().prior+cuts.back().to-cuts.back().from;
            cuts.push_back({now,0,prior});
        }
    }
    struct Span { int64_t removed,next; bool muted; };
    Span At(int64_t stamp){
        std::lock_guard lock(mutex);
        auto it=std::upper_bound(cuts.begin(),cuts.end(),stamp,[](auto t,const Cut& c){return t<c.from;});
        auto next=it==cuts.end()?0:it->from;
        if(it==cuts.begin())return {0,next,false};
        const auto& c=*--it;
        if(!c.to || stamp<c.to)return {c.prior+stamp-c.from,c.to,true};
        return {c.prior+c.to-c.from,next,false};
    }
};

struct MovieSamples {
    int64_t written{};
    bool packet{};
    // Keep gaps silent instead of sliding later sound into the gap.
    void Push(std::ostream& file,int64_t time,int64_t origin,const BYTE* bytes,UINT32 frames,bool silent) {
        constexpr char zeros[4096]{};
        auto sample=(time-origin)*48000/10000000;
        if(sample+frames<=written)return;
        if(sample> written+48000LL*60*60*12)throw std::runtime_error("timestamp");
        if(packet && std::abs(sample-written)<24)sample=written;
        const auto skip=std::max<int64_t>(0,written-sample);
        auto blank=(std::max<int64_t>(0,sample-written)+(silent?frames-skip:0))*4;
        while(blank>0) {
            auto n=std::min<int64_t>(blank,sizeof(zeros));
            file.write(zeros,n); blank-=n;
        }
        if(!silent)file.write(reinterpret_cast<const char*>(bytes)+skip*4,(frames-skip)*4);
        written=sample+frames;packet=true;
    }
    // A WASAPI packet can straddle either edge. Do not hold the cuts lock over file I/O.
    void Range(std::ostream& file,MovieCuts& cuts,int64_t time,int64_t origin,const BYTE* bytes,UINT32 frames,bool silent){
        for(UINT32 i=0;i<frames;){
            auto stamp=time+int64_t(i)*10000000/48000;
            auto span=cuts.At(stamp);
            UINT32 limit=span.next ? UINT32(std::clamp<int64_t>(((span.next-time)*48000+9999999)/10000000,i+1,frames)) : frames;
            if(!span.muted)Push(file,stamp-span.removed,origin,silent?nullptr:bytes+4*i,limit-i,silent);
            i=limit;
        }
    }
};
class MovieAudio {
    std::jthread thread;
    void Pump(std::stop_token stop,const std::filesystem::path& path,const std::atomic<int64_t>& origin,const std::atomic<int64_t>* end,MovieCuts* cuts) {
        using namespace Microsoft::WRL;
        auto handler=Make<GameAudioActivation>();
        if(!handler || !handler->done)return;
        AUDIOCLIENT_ACTIVATION_PARAMS params{};
        params.ActivationType=AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        params.ProcessLoopbackParams.TargetProcessId=GetCurrentProcessId();
        params.ProcessLoopbackParams.ProcessLoopbackMode=PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        PROPVARIANT prop{}; prop.vt=VT_BLOB;
        prop.blob.cbSize=sizeof(params);prop.blob.pBlobData=reinterpret_cast<BYTE*>(&params);
        ComPtr<IActivateAudioInterfaceAsyncOperation> op;
        if(FAILED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,__uuidof(IAudioClient),
            &prop,handler.Get(),&op)) || WaitForSingleObject(handler->done,6000)!=WAIT_OBJECT_0 || !handler->client)return;
        auto& client=handler->client;
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        ComPtr<IAudioCaptureClient> capture;
        if(FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK|
             AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,2000000,0,&fmt,nullptr)) ||
           FAILED(client->GetService(IID_PPV_ARGS(&capture))))return;
        std::ofstream file;
        file.exceptions(std::ios::badbit|std::ios::failbit);
        file.open(path,std::ios::binary);
        if(FAILED(client->Start()))return;
        ready=true;
        MovieSamples samples;
        while(!stop.stop_requested()){
            Sleep(5);
            for(;;){
                BYTE* ptr=nullptr;UINT32 frames{};DWORD flags{};UINT64 qpc{};
                auto hr=capture->GetBuffer(&ptr,&frames,&flags,nullptr,&qpc);
                if(hr==AUDCLNT_S_BUFFER_EMPTY)break;
                if(FAILED(hr))return;
                const auto start=origin.load();
                if(start && frames){
                    auto time=(flags&AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)||!qpc ?
                        MovieTime()-int64_t(frames)*10000000/48000:int64_t(qpc);
                    const auto until=end?end->load():0;
                    auto usable=until ? std::clamp<int64_t>((until-time)*48000/10000000,0,frames) : frames;
                    if(usable && cuts)samples.Range(file,*cuts,time,start,ptr,UINT32(usable),(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0);
                    else if(usable)samples.Push(file,time,start,ptr,UINT32(usable),(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0);
                }
                if(FAILED(capture->ReleaseBuffer(frames)))return;
            }
        }
        client->Stop();file.close();
        hasData=samples.packet;
    }
public:
    std::atomic<bool> ready{},failed{},hasData{};
    bool Start(const std::filesystem::path& path,const std::atomic<int64_t>& origin,const std::atomic<int64_t>* end=nullptr,MovieCuts* cuts=nullptr){
        thread=std::jthread([this,path,&origin,end,cuts](std::stop_token stop){
            auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            if(SUCCEEDED(hr)){
                try{Pump(stop,path,origin,end,cuts);}catch(...){failed=true;}
                CoUninitialize();
            }
            if(!stop.stop_requested() || !ready)failed=true;
        });
        while(!ready && !failed)Sleep(5);
        return ready && !failed;
    }
    void End(){if(thread.joinable()){thread.request_stop();thread.join();}}
    ~MovieAudio(){End();}
};
}
