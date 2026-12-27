#include "../src/GakuStagePlugin.cpp"
#include <cassert>

namespace GakuStage {
struct PhotoTest {
    static void UseCapture(StagePhoto& photo,decltype(&StagePresent::Capture) callback){photo.capture=callback;}
    static bool Released(const StagePhoto& photo){
        return photo.phase==StagePhoto::Phase::Idle && photo.pixels.empty() && photo.preview.empty();
    }
};
struct MovieTest {
    using Session=StageMovie::Session;
    using PresentFn=HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
    inline static PresentFn present{};

    inline static uint64_t ticket{};
    inline static int arms{},cancels{};
    inline static bool longRun{};
    static GakuStatus Query(void*,const char* name,uint32_t,uint32_t,void* out) {
        if(!strcmp(name,GAKU_SERVICE_HOOKS) && _wgetenv(L"STAGE_FINAL_TEST")){
            auto& hooks=*static_cast<GakuHookService*>(out);
            hooks.abiVersion=1;hooks.structSize=sizeof(hooks);
            hooks.acquire=[](void*,void* original,void* fn,void** saved)->GakuStatus{
                present=reinterpret_cast<PresentFn>(fn);*saved=original;return GAKU_OK;};
            hooks.release=[](void*,void*)->GakuStatus{present=nullptr;return GAKU_OK;};
            return GAKU_OK;
        }
        assert(!strcmp(name,GAKU_SERVICE_HOOKS));
        return GAKU_E_UNAVAILABLE;
    }
    static bool Capture(const GakuHostApi&,GakuScreenshotServiceV1& s){
        s.structSize=sizeof(s);s.abiVersion=1;
        s.getCapabilities=[](void*,GakuScreenshotCapabilitiesV1* c)->GakuStatus{
            c->runtimeReady=1;c->windowWidth=longRun?1920:640;c->windowHeight=longRun?1080:360;return GAKU_OK;};
        s.armPresentCapture=[](void*,uint64_t t,uint32_t,uint32_t,uint32_t)->GakuStatus{
            assert(!ticket);ticket=t;++arms;return GAKU_OK;};
        s.cancelPresentCapture=[](void*)->GakuStatus{++cancels;ticket=0;return GAKU_OK;};
        s.consumePresentCapture=[](void*,uint64_t* t,void* dst,size_t n,GakuScreenshotFrameInfoV1* info,char*,uint32_t)->GakuStatus{
            assert(ticket && n==(longRun?1920*1080:640*360)*4);memset(dst,arms%255,n);*t=ticket;ticket=0;
            info->width=longRun?1920:640;info->height=longRun?1080:360;info->rowPitch=info->width*4;return GAKU_OK;};
        return true;
    }
    static void CheckMotionCapture(const std::filesystem::path& plugins){
        auto& st=State();
        st.pluginsDir=plugins.wstring();
        assert(st.mountStatus==GAKU_STAGE_STATUS_IDLE);
        auto& capture=st.motionCapture;
        auto& movie=capture.movie;
        GakuStageCaptureStateV1 status{};
        auto command=[&](const char* op,uint64_t id=0,const char* args=nullptr){
            return CaptureCommand(op,id,args,&status);
        };
        auto panel=[](const char* request){
            char response[4096]{};
            uint32_t bytes{};
            assert(WebPanel_HandleMessage(nullptr,request,sizeof(response),response,&bytes)==GAKU_OK);
            return std::string(response);
        };
        auto tick=[&]{capture.Tick(st.host,st.il2cpp,st.roarPerformance,nullptr);};
        assert(command("status")==GAKU_OK && !status.busy && !status.ticket);
        assert(status.abiVersion==1 && status.structSize==sizeof(status));
        assert(command("start",0,R"({"fps":61})")==GAKU_E_INVALID_ARGUMENT && *status.message && !capture.Busy());
        assert(command("start",0,"{")==GAKU_E_INVALID_ARGUMENT && !capture.Busy());
        assert(command("rangeSupport")==GAKU_E_INVALID_ARGUMENT && !capture.Busy());
        assert(command("startRange",0,"{}")==GAKU_E_INVALID_ARGUMENT && !capture.Busy());
        auto range=[&](const char* args){return CaptureCommandV2("startRange",0,args,60,nullptr,&status);};
        auto probe=[&]{return CaptureCommandV2("rangeSupport",0,nullptr,0,nullptr,&status);};
        assert(probe()==GAKU_OK && !status.busy && !status.ticket);
        assert(range(R"({"clean":true,"whole":true,"fps":60,"preRollFrames":3})")==GAKU_E_INVALID_ARGUMENT);
        constexpr auto offline=R"({"clean":true,"whole":true,"fps":60,"audio":false,"offline":true)";
        assert(range((std::string(offline)+"}").c_str())==GAKU_E_INVALID_ARGUMENT);
        auto withPreRoll=[&](const char* n){return std::string(offline)+R"(,"preRollFrames":)"+n+"}";};
        for(auto n:{"-1","1.5","null","true","\"3\"","4294967296"})
            assert(range(withPreRoll(n).c_str())==GAKU_E_INVALID_ARGUMENT && *status.message && !capture.Busy());
        for(auto n:{"0","4294967295"}){
            assert(range(withPreRoll(n).c_str())==GAKU_OK && status.ticket && status.whole);
            const auto id=status.ticket;
            assert(capture.preRollFrames==std::stoull(n) && !capture.preRollAccepted && movie.pendingTrack.exactFrames==60);
            assert(probe()==GAKU_OK && status.busy && !status.ticket && movie.requested);
            assert(range(withPreRoll("1").c_str())==GAKU_E_CONFLICT && !status.ticket && movie.requested);
            assert(CaptureCommandV2("stop",id,nullptr,0,nullptr,&status)==GAKU_OK && !capture.Busy());
        }
        assert(CaptureCommandV2("start",0,withPreRoll("9").c_str(),60,nullptr,&status)==GAKU_OK);
        assert(!capture.preRollFrames && !capture.preRollAccepted && capture.Offline());
        assert(CaptureCommandV2("stop",status.ticket,nullptr,0,nullptr,&status)==GAKU_OK && !capture.Busy());
        st.movie.requested=true;
        assert(probe()==GAKU_OK && status.busy && !status.ticket && st.movie.requested);
        assert(range(withPreRoll("1").c_str())==GAKU_E_CONFLICT && st.movie.requested);
        assert(command("photo")==GAKU_E_CONFLICT && status.busy && !status.ticket && *status.message);
        assert(command("start",0,"{}")==GAKU_E_CONFLICT && st.movie.requested);
        assert(command("stop")==GAKU_E_CONFLICT && st.movie.requested);
        st.movie.requested=false;

        constexpr auto whole=R"({"whole":true,"fps":60,"audio":true,"clean":true,"offline":true,"range":true,"legacyPresent":true,"syncPlay":false})";
        assert(command("start",0,whole)==GAKU_OK && status.busy && status.ticket && status.whole);
        const auto id=status.ticket;
        assert(movie.settings.window && !movie.settings.clean && !movie.settings.range && !movie.settings.offline);
        assert(movie.withAudio && movie.syncPlay && movie.rate==60);
        assert(command("status")==GAKU_OK && !status.ticket && status.busy && !strcmp(status.phase,"busy"));
        assert(command("photo")==GAKU_E_CONFLICT && !status.ticket);
        for(auto request:{
            R"({"id":3,"method":"stage.movie","params":{"op":"start"}})",
            R"({"id":3,"method":"stage.movie","params":{"op":"stop"}})",
            R"({"id":3,"method":"stage.photo","params":{"op":"take"}})"})
            assert(panel(request).find("Motion 正在拍摄")!=std::string::npos);
        assert(!st.movie.Busy() && !st.photo.Busy());
        uint32_t play=9;
        assert(CaptureUpdate(id+1,0,&play)==GAKU_E_CONFLICT && !play);
        assert(command("stop",id+1)==GAKU_E_CONFLICT && !status.ticket);
        assert(CaptureUpdate(id,0,&play)==GAKU_OK && !play);
        movie.requested=false;
        movie.session=std::make_unique<Session>();
        auto& session=*movie.session;
        std::promise<std::string> finish;
        session.job=finish.get_future();session.fps=60;session.ready=true;
        assert(CaptureUpdate(id,0,&play)==GAKU_OK && play);
        assert(CaptureUpdate(id,0,&play)==GAKU_OK && !play && !session.origin);
        assert(command("status",id)==GAKU_OK && !strcmp(status.phase,"starting") && status.ticket==id);
        assert(CaptureUpdate(id,1,&play)==GAKU_OK && !play && session.origin);
        session.encoded=60;session.duplicates=2;
        assert(command("status",id)==GAKU_OK && !strcmp(status.phase,"recording") && status.encoded==60);
        assert(!st.roarPlaying && !st.meniPlaying);
        assert(command("stop",id)==GAKU_OK && status.busy && !strcmp(status.phase,"finishing"));
        assert(command("start",0,"{}")==GAKU_E_CONFLICT);
        assert(CaptureUpdate(id,1,&play)==GAKU_E_CONFLICT);
        assert(panel(R"({"id":4,"method":"stage.photo","params":{"op":"take"}})").find("Motion 正在拍摄")!=std::string::npos);
        session.file=plugins.parent_path()/L"录像"/L"模拟结果.mp4";
        std::ofstream(session.file).put(0);
        finish.set_value("");tick();
        assert(command("status",id)==GAKU_OK && !status.busy && !status.ticket && status.encoded==60 && status.repeats==2);
        assert(strstr(status.path,"模拟结果.mp4") && !*status.message);
        assert(command("stop",id)==GAKU_E_CONFLICT);
        assert(command("start",0,R"({"syncPlay":true})")==GAKU_OK && !movie.syncPlay && status.ticket!=id);
        auto manual=status.ticket;
        assert(command("stop",id)==GAKU_E_CONFLICT && !status.ticket && movie.requested);
        assert(command("stop",manual)==GAKU_OK && !status.busy);
        assert(command("start",0,"{}")==GAKU_OK);
        capture.lastUpdate=GetTickCount64()-MotionCapture::timeoutMs-1;
        tick();
        assert(command("status")==GAKU_OK && !status.busy && strstr(status.message,"超时"));

        // An ordinary Stage preview excludes Motion, and remains an independent
        // preview after its release. Feed a synthetic frame to the PNG writer.
        std::string result,error;
        Value take;
        assert(GakuMotion::jsonlite::ParseText(R"({"op":"take"})",take,error));
        assert(!st.photo.Request(&take,st.pluginsDir,"stage",true,result));
        assert(command("start",0,"{}")==GAKU_E_CONFLICT);
        st.photo.Close(st.host);
        PhotoTest::UseCapture(capture.photo,Capture);
        assert(command("photo")==GAKU_OK && status.busy && status.ticket && !strcmp(status.phase,"photo"));
        const auto shot=status.ticket;
        assert(command("stop",shot)==GAKU_E_CONFLICT && command("start",0,"{}")==GAKU_E_CONFLICT);
        for(int i=0;i<2000 && capture.Busy();++i){tick();Sleep(1);}
        assert(command("status",shot)==GAKU_OK && !status.busy && !*status.message && strstr(status.photoPath,"Motion-"));
        assert(std::filesystem::file_size(std::filesystem::u8path(status.photoPath))>8 && PhotoTest::Released(capture.photo));
        PhotoTest::UseCapture(capture.photo,StagePresent::Capture);
        assert(arms==1 && !ticket);arms=0;
        assert(command("start",0,"{}")==GAKU_OK);
        capture.Close(st.host);
        assert(!capture.Busy() && !movie.Busy());
        st.captureShutdown=true;
        assert(command("start",0,"{}")==GAKU_E_SHUTTING_DOWN && *status.message);
        st.captureShutdown=false;
        st.pluginsDir.clear();
        puts("Motion capture: admission, isolation, play handshake, stale tickets, drain, timeout, PNG and shutdown OK");
    }
    static void CheckMotionWindow(const std::filesystem::path& plugins,const GakuHostApi& host,
                                  HWND window,IDXGISwapChain* chain,ID3D11Device* dev,ID3D11DeviceContext* ctx){
        // Only the hidden, synthetic window belonging to this test process.
        assert(camera_input::FindOwnUnityWindow()==window && !IsWindowVisible(window));
        auto& st=State();
        st.pluginsDir=plugins.wstring();
        auto& capture=st.motionCapture;
        auto& hook=StagePresent::Instance();
        hook.ReleaseIdle();
        assert(!present);
        auto draw=[&](unsigned color){
            winrt::com_ptr<ID3D11Texture2D> frame;
            assert(SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(frame.put()))));
            winrt::com_ptr<ID3D11RenderTargetView> view;
            assert(SUCCEEDED(dev->CreateRenderTargetView(frame.get(),nullptr,view.put())));
            float rgba[]{0,0,0,1};rgba[color]=1;
            ctx->ClearRenderTargetView(view.get(),rgba);
            assert(present);present(chain,0,0);
        };
        GakuStageCaptureStateV1 result{};
        const bool audio=_wgetenv(L"STAGE_MOTION_AUDIO_TEST")!=nullptr;
        Microsoft::WRL::ComPtr<IXAudio2> xa;
        IXAudio2MasteringVoice* master{};
        IXAudio2SourceVoice* voice{};
        BYTE zeros[48000]{};
        if(audio){
            // The test process exclusively supplies silence to its own loopback.
            assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
            WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
            assert(SUCCEEDED(XAudio2Create(&xa)) && SUCCEEDED(xa->CreateMasteringVoice(&master)) &&
                   SUCCEEDED(xa->CreateSourceVoice(&voice,&fmt)));
            XAUDIO2_BUFFER packet{};
            packet.pAudioData=zeros;packet.AudioBytes=sizeof(zeros);packet.LoopCount=XAUDIO2_LOOP_INFINITE;
            assert(SUCCEEDED(voice->SubmitSourceBuffer(&packet)) && SUCCEEDED(voice->Start()));
        }
        const auto args=audio?R"({"whole":true,"fps":30,"audio":true,"encoder":"h264_nvenc","size":"source"})":
            R"({"whole":true,"fps":30,"audio":false,"encoder":"h264_nvenc","size":"source"})";
        assert(CaptureCommand("start",0,args,&result)==GAKU_OK);
        const auto id=result.ticket;
        const auto deadline=MovieTime()+300000000;
        int64_t begin{};
        bool stopped{};
        while(capture.Busy() && MovieTime()<deadline){
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
            capture.Tick(host,st.il2cpp,st.roarPerformance,nullptr);
            if(!capture.Busy())break;
            if(!stopped){
                uint32_t play{};
                assert(CaptureUpdate(id,begin?1:0,&play)==GAKU_OK);
                if(play){
                    assert(!begin);
                    begin=MovieTime();
                    assert(CaptureUpdate(id,1,&play)==GAKU_OK && !play);
                    hook.ReleaseIdle(); // Still attached. This must be a no-op.
                    assert(present);
                }
                const auto elapsed=begin?MovieTime()-begin:0;
                if(elapsed>=20000000){
                    assert(CaptureCommand("stop",id,nullptr,&result)==GAKU_OK && result.busy);
                    stopped=true;
                }else draw(elapsed<10000000?0:1);
            }
            Sleep(5);
        }
        assert(CaptureCommand("status",id,nullptr,&result)==GAKU_OK);
        printf("Motion window movie: %s, frames=%llu, repeats=%llu, file=%s\n",
               result.message,result.encoded,result.repeats,result.path);
        assert(stopped && !result.busy && !result.ticket && !*result.message && result.encoded>=60);
        assert(capture.movie.lastGpuStatus=="present_nvenc" && std::filesystem::file_size(capture.movie.lastFile)>0);
        if(audio){voice->DestroyVoice();master->DestroyVoice();xa.Reset();CoUninitialize();}
        hook.ReleaseIdle();
        assert(!present && SUCCEEDED(chain->ResizeBuffers(0,0,0,DXGI_FORMAT_UNKNOWN,0)));
        assert(CaptureCommand("photo",0,nullptr,&result)==GAKU_OK);
        const auto shot=result.ticket;
        capture.Tick(host,st.il2cpp,st.roarPerformance,nullptr);
        hook.ReleaseIdle(); // A pending photo also pins the hook.
        draw(2);
        for(int i=0;i<3000 && capture.Busy();++i){
            capture.Tick(host,st.il2cpp,st.roarPerformance,nullptr);
            Sleep(1);
        }
        assert(CaptureCommand("status",shot,nullptr,&result)==GAKU_OK);
        printf("Motion window photo: %s, file=%s\n",result.message,result.photoPath);
        assert(!result.busy && !*result.message && *result.photoPath && *result.path);
        hook.ReleaseIdle();
        assert(!present);
        GakuScreenshotServiceV1 snap{};
        assert(StagePresent::Capture(host,snap) && present);
        hook.Close();
        assert(!present && SUCCEEDED(chain->ResizeBuffers(0,0,0,DXGI_FORMAT_UNKNOWN,0)));
        puts("Stage - Motion movie - Motion photo - Stage hook release and re-acquisition OK");
    }
    static void MotionOffline(const std::filesystem::path& plugins){
        auto& st=State();
        auto& il=st.il2cpp;
        auto& capture=st.motionCapture;
        auto& movie=capture.movie;
        st.pluginsDir=plugins.wstring();
        il.ready=true;
        il.runtimeThread=GetCurrentThreadId();
        GakuStageCaptureStateV1 result{};
        const auto dir=plugins.parent_path();
        auto render=[&](uint64_t index,uint64_t unity,void* target,uint32_t& action){
            return CaptureUpdateV2(result.ticket,index!=UINT64_MAX,index,unity,target,&action);
        };
        auto tick=[&]{capture.Tick(st.host,il,st.roarPerformance,nullptr);};
        auto drain=[&](uint64_t id){
            const auto limit=GetTickCount64()+30000;
            while(capture.Busy() && GetTickCount64()<limit){tick();Sleep(1);}
            assert(CaptureCommandV2("status",id,nullptr,0,nullptr,&result)==GAKU_OK);
            printf("Motion output %s %s frames=%llu repeats=%llu\n",result.path,result.message,result.encoded,result.repeats);
            assert(!result.ticket && !result.busy && !capture.clock.owned);
        };
        static float step{};
        capture.clock.get=[](){return step;};
        capture.clock.set=[](float value){step=value;};
        step=1.f/30;
        assert(!capture.clock.Begin(60,true) && step==1.f/30);
        step=0;
        assert(capture.clock.Begin(60,true));
        step=1.f/25;
        capture.clock.Restore();
        assert(step==1.f/25 && !capture.clock.owned);
        step=0;
        constexpr auto clean=R"({"whole":true,"clean":true,"fps":60,"audio":false})";
        constexpr auto offline=R"({"whole":true,"clean":true,"offline":true,"fps":60,"audio":false})";
        st.roarPlaying=true;
        assert(CaptureCommandV2("start",0,offline,60,nullptr,&result)==GAKU_E_CONFLICT);
        st.roarPlaying=false;
        st.startGate.pending=true;
        assert(CaptureCommandV2("start",0,offline,60,nullptr,&result)==GAKU_E_CONFLICT);
        st.startGate={};
        assert(CaptureCommandV2("start",0,offline,0,nullptr,&result)==GAKU_E_INVALID_ARGUMENT);
        assert(CaptureCommandV2("start",0,R"({"whole":true,"offline":true,"clean":true,"fps":60})",
                                60,nullptr,&result)==GAKU_E_INVALID_ARGUMENT);
        for(auto op:{"photo","start"}){
            assert(CaptureCommandV2(op,0,clean,0,nullptr,&result)==GAKU_OK);
            uint32_t action{};
            const auto id=result.ticket;
            assert(render(UINT64_MAX,0,nullptr,action)==GAKU_OK && !action);
            capture.admitted-=1001;
            assert(render(UINT64_MAX,1,nullptr,action)==GAKU_E_CONFLICT && !action);
            drain(id);
            assert(strstr(result.message,"净画面") && !present);
        }
        // 640x360 synthetic RenderTextures, with mocked Unity calls. Real
        // D3D11 copies, per-frame transfer, video encoder, PCM conversion and mux.
        winrt::com_ptr<ID3D11Device> dev;
        winrt::com_ptr<ID3D11DeviceContext> ctx;
        winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,dev.put(),nullptr,ctx.put()));
        D3D11_TEXTURE2D_DESC desc{640,360,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,
            D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,0,0};
        winrt::com_ptr<ID3D11Texture2D> input,output;
        winrt::check_hresult(dev->CreateTexture2D(&desc,nullptr,input.put()));
        winrt::check_hresult(dev->CreateTexture2D(&desc,nullptr,output.put()));
        auto stagingDesc=desc;
        stagingDesc.Usage=D3D11_USAGE_STAGING;
        stagingDesc.BindFlags=0;
        stagingDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        winrt::com_ptr<ID3D11Texture2D> readback;
        winrt::check_hresult(dev->CreateTexture2D(&stagingDesc,nullptr,readback.put()));
        static ID3D11DeviceContext* copy;
        static ID3D11Texture2D *camera,*scale,*cpu;
        copy=ctx.get();camera=input.get();scale=output.get();cpu=readback.get();
        static std::array<unsigned,640*360+8> photo{};
        static void* active{};
        static int pins{},destroyed{},blits{};
        il.domainGet=[]()->void*{return &ticket;};
        il.domainGetAssemblies=[](void* o,size_t* count){static void* assembly=o;*count=1;return &assembly;};
        il.gcNew=[](void* o,bool){++pins;return o;};
        il.gcFree=[](void*){assert(pins>0);--pins;};
        il.objectNew=[](void* type)->void*{
            if(!strcmp(static_cast<char*>(type),"RenderTexture"))return scale;
            assert(!strcmp(static_cast<char*>(type),"Texture2D"));
            return photo.data();
        };
        il.arrayLength=[](void* p)->uintptr_t{assert(p==photo.data());return 640*360;};
        il.assemblyGetImage=il.objectUnbox=il.gcTarget=[](void* o){return o;};
        il.classFromName=[](void*,const char*,const char* n)->void*{return const_cast<char*>(n);};
        il.classGetMethod=[](void*,const char* n,int)->void*{return const_cast<char*>(n);};
        struct Signature{char name[16];const char* result;std::vector<const char*> params;};
        static Signature methods[]{
            {"GetDataRaw","System.IntPtr",{"System.Int32"}},
            {"Request","UnityEngine.Rendering.AsyncGPUReadbackRequest",{"UnityEngine.Texture","System.Int32",
                "UnityEngine.TextureFormat","System.Action<UnityEngine.Rendering.AsyncGPUReadbackRequest>"}},
            {".ctor","System.Void",{"System.Int32","System.Int32","System.Int32"}},
            {"Blit","System.Void",{"UnityEngine.Texture","UnityEngine.RenderTexture"}}
        };
        il.classGetMethods=[](void*,void** iter)->void*{
            const auto i=reinterpret_cast<uintptr_t>(*iter);
            if(i>=std::size(methods))return nullptr;
            *iter=reinterpret_cast<void*>(i+1);return &methods[i];
        };
        il.methodGetName=[](void* m)->const char*{return static_cast<Signature*>(m)->name;};
        il.methodGetParamCount=[](void* m){return uint32_t(static_cast<Signature*>(m)->params.size());};
        il.methodGetParam=[](void* m,uint32_t i)->void*{return const_cast<char*>(static_cast<Signature*>(m)->params.at(i));};
        il.methodGetReturnType=[](void* m)->void*{return const_cast<char*>(static_cast<Signature*>(m)->result);};
        il.typeGetName=[](void* t){return static_cast<char*>(t);};
        il.freeMemory=[](void*){};
        il.runtimeInvoke=[](void* m,void* self,void** args,void**)->void*{
            auto name=std::string_view(static_cast<char*>(m));
            static unsigned w=640,h=360,type=2;
            static bool created=true,srgb=false;
            if(name=="get_graphicsDeviceType")return &type;
            if(name=="GetNativeTexturePtr"){static void* native;assert(self==scale);native=self;return &native;}
            if(name=="get_width")return &w;
            if(name=="get_height")return &h;
            if(name=="IsCreated" || name=="Create" || name=="get_supportsAsyncGPUReadback")return &created;
            if(name=="get_sRGB" || name=="get_sRGBWrite")return &srgb;
            if(name=="get_active")return active;
            if(name=="set_active"){active=args[0];return nullptr;}
            if(name=="Destroy"){assert(args[0]!=camera);++destroyed;return nullptr;}
            if(name==".ctor"){
                assert(*static_cast<unsigned*>(args[0])==640 && *static_cast<unsigned*>(args[1])==360);
                return nullptr;
            }
            if(name=="ReadPixels"){
                assert(active==camera && self==photo.data());
                copy->CopyResource(cpu,camera);
                D3D11_MAPPED_SUBRESOURCE map{};
                winrt::check_hresult(copy->Map(cpu,0,D3D11_MAP_READ,0,&map));
                for(unsigned row=0;row<h;++row)
                    memcpy(photo.data()+8+row*w,static_cast<const uint8_t*>(map.pData)+row*map.RowPitch,w*4);
                copy->Unmap(cpu,0);return nullptr;
            }
            if(name=="GetPixels32")return photo.data();
            if(name=="Blit"){
                assert(args[0]==camera && args[1]==scale);++blits;
                copy->CopyResource(scale,camera);
                return nullptr;
            }
            assert(name=="IssuePluginEvent");
            using Fn=void(__stdcall*)(int);
            (*static_cast<Fn*>(args[0]))(*static_cast<int*>(args[1]));
            return nullptr;
        };
        std::vector<unsigned> img(640*360,0xff0000ff);
        std::fill(img.begin()+640*180,img.end(),0xffff0000);
        ctx->UpdateSubresource(input.get(),0,nullptr,img.data(),640*4,0);
        {
            assert(CaptureCommandV2("photo",0,clean,0,nullptr,&result)==GAKU_OK);
            uint32_t action{};
            assert(render(UINT64_MAX,3,nullptr,action)==GAKU_OK && !action);
            assert(render(UINT64_MAX,4,camera,action)==GAKU_OK && !action);
            drain(result.ticket);
            assert(!*result.message && strstr(result.photoPath,"-clean-") && !active && !pins && destroyed==1);
            assert(PhotoTest::Released(capture.photo) && std::filesystem::file_size(std::filesystem::u8path(result.photoPath))>8);
            printf("Motion clean photo %s\n",result.photoPath);
        }
        const auto wave=dir/L"Motion-输入.wav";
        std::vector<int16_t> samples(48000*2);
        std::fill_n(&samples[24000*2],480*2,int16_t(12000));
        auto writeWave=[&]{
            std::ofstream file(wave,std::ios::binary);
            auto u32=[&](unsigned n){file.write(reinterpret_cast<char*>(&n),4);};
            file.write("RIFF",4);u32(192036);file.write("WAVEfmt ",8);u32(16);
            u32(0x00020001);u32(48000);u32(192000);u32(0x00100004);file.write("data",4);u32(192000);
            file.write(reinterpret_cast<char*>(samples.data()),192000);
            assert(file);
        };
        auto waveName=VideoExporter::util::WideToUtf8(wave.wstring());
        const auto begin=[&](uint64_t& unity,unsigned fps){
            uint32_t action{};
            const auto before=blits;
            assert(movie.requested && !movie.session && !step && !pins);
            assert(render(UINT64_MAX,++unity,nullptr,action)==GAKU_OK && !action && movie.requested);
            assert(render(UINT64_MAX,++unity,camera,action)==GAKU_OK && !action);
            assert(!movie.requested && movie.session && movie.session->fps==fps && !movie.session->write);
            assert(movie.session->sourceW==640 && movie.session->sourceH==360 && blits==before+1);
            assert(movie.session->events.source.get()==scale && pins==1 && !active);
            tick();
            // StageMovie::Begin has prepared an independent output texture.
            // Its warm-up copy must never be counted as a movie frame.
            bool armed=step==1.f/fps;
            const auto limit=GetTickCount64()+15000;
            while(!action && GetTickCount64()<limit){
                assert(render(UINT64_MAX,++unity,camera,action)==GAKU_OK);
                if(action && capture.Offline())assert(armed);
                armed=step==1.f/fps;
                tick();Sleep(2);
            }
            assert(action==GAKU_STAGE_CAPTURE_PLAY && armed==capture.Offline() && !movie.session->write);
            assert(movie.session->gpu && !movie.session->origin && blits==before+1);
        };
        movie.filePrefix=L"Motion-realtime";
        assert(CaptureCommandV2("start",0,clean,0,nullptr,&result)==GAKU_OK);
        {
            uint64_t unity=10;
            const auto id=result.ticket;
            uint32_t action{};
            begin(unity,60);
            assert(CaptureUpdateV2(id,1,UINT64_MAX,unity,camera,&action)==GAKU_OK && !action);
            assert(!movie.session->write && !step);
            for(unsigned i=0;i<20;++i){
                assert(CaptureUpdateV2(id,1,UINT64_MAX,++unity,camera,&action)==GAKU_OK && !action);
                assert(movie.session->write && !step);
                tick();Sleep(20);
            }
            assert(CaptureCommandV2("stop",id,nullptr,0,nullptr,&result)==GAKU_OK);
            drain(id);
            assert(result.encoded && !*result.message && strstr(result.path,"Motion-realtime-") && !pins && !active);
        }
        struct Take{unsigned rate,frames,preRoll;};
        for(auto [rate,frames,preRoll]:{Take{60,60,0},Take{120,120,0},Take{60,37,0},Take{60,60,9},Take{120,79,5}}){
            const bool partial=frames<rate;
            movie.filePrefix=preRoll?(partial?L"Motion-range-partial":L"Motion-range"):(partial?L"Motion-partial":L"Motion-offline");
            writeWave();
            StageMovie::OfflineTrack probe;
            probe.motionWave=wave;probe.exactFrames=rate+1;
            assert(!probe.LoadWave(rate));
            auto args=std::string(R"({"whole":true,"clean":true,"offline":true,"audio":true,"audioCodec":"alac","size":"source","fps":)")+
                std::to_string(rate)+R"(,"preRollFrames":)"+std::to_string(preRoll)+"}";
            assert(CaptureCommandV2(preRoll?"startRange":"start",0,args.c_str(),rate,waveName.c_str(),&result)==GAKU_OK);
            const auto id=result.ticket;
            uint64_t unity=100;
            uint32_t action{};
            begin(unity,rate);
            assert(movie.session->track.exactFrames==rate && movie.session->track.motionWave.empty());
            const std::string label=preRoll?(partial?"range-partial":"range"):(partial?std::string("partial"):std::to_string(rate));
            std::filesystem::rename(wave,dir/("input-"+label+".wav"));
            if(preRoll){
                // A visible magenta marker must be absent from the first encoded
                // sample. Take longer than the worker's four-second watchdog.
                const auto before=blits;
                std::fill(img.begin(),img.end(),0xffff00ff);
                ctx->UpdateSubresource(camera,0,nullptr,img.data(),640*4,0);
                movie.syncSince=MovieTime()-100000001;
                for(unsigned i=0;i<preRoll;++i){
                    if(!partial)Sleep(500);
                    const auto stamp=MovieTime();
                    assert(render(i,++unity,camera,action)==GAKU_OK && action==GAKU_STAGE_CAPTURE_ACCEPTED);
                    assert(movie.session && movie.session->gatedAt>=stamp && !movie.session->write && !movie.session->origin);
                    assert(blits==before && step==1.f/rate);
                    tick();
                }
                assert(CaptureCommandV2("status",id,nullptr,0,nullptr,&result)==GAKU_OK && result.ticket==id);
                assert(!result.encoded && !result.elapsed && !result.repeats && !*result.path);
            }
            for(unsigned i=0;i<frames;++i){
                // LSB-first ordinal at x=40+64*b, y=180. Flash and audio
                // pulse both start exactly at 0.5 s, regardless of wall time.
                std::fill(img.begin(),img.end(),i==rate/2?0xffffffff:0xff202020);
                for(unsigned y=140;y<220;++y)for(unsigned b=0;b<8;++b)
                    std::fill_n(&img[y*640+16+64*b],48,i&(1u<<b)?0xffffffff:0xff000000);
                ctx->UpdateSubresource(camera,0,nullptr,img.data(),640*4,0);
                assert(render(preRoll+i,++unity,camera,action)==GAKU_OK);
                bool last=i+1==unsigned(rate);
                assert(action==(last?GAKU_STAGE_CAPTURE_FINISHED:GAKU_STAGE_CAPTURE_ACCEPTED));
                assert(step==(last?0.f:1.f/rate));
                tick();
            }
            if(partial){
                assert(CaptureCommandV2("stop",id,nullptr,0,nullptr,&result)==GAKU_OK);
                capture.clock.set=[](float){};
                tick();assert(step && capture.clock.owned && capture.Busy());
                capture.clock.set=[](float value){step=value;};
                tick();assert(!step);
            }
            drain(id);
            assert(!*result.message && result.encoded==frames && !result.repeats && result.elapsed==double(frames)/rate);
            assert(!pins && !active && strstr(result.path,preRoll?"Motion-range-":partial?"Motion-partial-":"Motion-offline-"));
        }
        for(bool skipUnity:{true,false}){
            assert(CaptureCommandV2("start",0,offline,60,nullptr,&result)==GAKU_OK);
            uint64_t unity=10;
            uint32_t action{};
            begin(unity,60);
            assert(render(skipUnity?0:1,unity+(skipUnity?2:1),camera,action)==GAKU_E_CONFLICT);
            assert(!action && !step);
            drain(result.ticket);
            assert(*result.message && !result.encoded && !*result.path && !pins);
        }
        assert(destroyed==9);
        constexpr auto range=R"({"whole":true,"clean":true,"offline":true,"fps":60,"audio":false,"preRollFrames":3})";
        for(auto interruption:{"stop","pause","skip","unity","clock","missing","close"}){
            const std::string_view cause=interruption;
            const auto released=destroyed;
            assert(CaptureCommandV2("startRange",0,range,60,nullptr,&result)==GAKU_OK);
            const auto id=result.ticket;
            uint64_t unity=10;
            uint32_t action{};
            begin(unity,60);
            assert(render(0,++unity,camera,action)==GAKU_OK && action==GAKU_STAGE_CAPTURE_ACCEPTED);
            tick();
            if(cause=="stop")assert(CaptureCommandV2("stop",id,nullptr,0,nullptr,&result)==GAKU_OK);
            else if(cause=="close")capture.Close(st.host);
            else if(cause=="missing")tick();
            else{
                if(cause=="clock")step=1.f/25;
                assert(CaptureUpdateV2(id,cause!="pause",cause=="skip"?2:1,unity+(cause=="unity"?2:1),camera,&action)==GAKU_E_CONFLICT);
                assert(!action && !capture.clock.owned);
            }
            drain(id);
            assert(!*result.path && !result.encoded && !result.elapsed && !pins && !active && destroyed==released+1);
            if(cause!="stop" && cause!="close")assert(*result.message);
            assert(step==(cause=="clock"?1.f/25:0.f));
            step=0;
        }
        puts("Motion v2 clean PNG, realtime, offline 60/120 FPS exact, partial audio, range pre-roll and interruption checks OK");
    }
    static void OfflineQueue(){
        for(unsigned fps:{60u,120u}){
            StageMovie movie;
            movie.settings.offline=true;
            movie.session=std::make_unique<Session>();
            auto& s=*movie.session;
            s.fps=fps;s.write=4290;s.read=4290-StageMovie::slots;s.ready=true;
            const float parked=movie.OfflineTime();
            std::promise<std::string> worker;
            s.job=worker.get_future();
            assert(!movie.AwaitOfflineSlot(s));
            assert(movie.HoldingOfflineFrame() && !s.end && s.maxQueueWaitMs>=500);
            assert(!movie.AwaitOfflineSlot(s) && s.queueYields==2);
            if(fps==120){
                const auto until=GetTickCount64()+10000;
                while(GetTickCount64()<until){
                    assert(!movie.AwaitOfflineSlot(s));
                    assert(movie.HoldingOfflineFrame() && !s.end && s.write==4290);
                }
                assert(s.maxQueueWaitMs>=10000);
                printf("held frame 4290 for %llu ms across %u ticks\n",
                       static_cast<unsigned long long>(s.maxQueueWaitMs),s.queueYields);
            }
            assert(movie.OfflineTime()==parked && !s.skipped && !s.duplicates);
            const auto yields=s.queueYields;
            auto consumer=std::async(std::launch::async,[&]{Sleep(5);++s.read;});
            while(!movie.AwaitOfflineSlot(s))assert(!s.end && s.queueYields-yields<30);
            consumer.get();
            assert(!movie.HoldingOfflineFrame() && s.write==4290 && movie.OfflineTime()==parked);
            ++s.write;
            assert(std::abs(movie.OfflineTime()-parked-1.f/fps)<.00001f);
            if(fps==60){
                worker.set_value("encoder error");
                assert(!movie.AwaitOfflineSlot(s) && s.end && !movie.reason.empty());
            }else{
                assert(!movie.AwaitOfflineSlot(s) && movie.HoldingOfflineFrame());
                StageMovie::Stop(s,MovieTime());
                assert(!movie.AwaitOfflineSlot(s) && !movie.HoldingOfflineFrame() && movie.reason.empty());
                worker.set_value("");
            }
            s.job.get();
        }
        puts("PASS offline queue 60/120, frame 4290, delayed resume, encoder error and stop");
    }
    static void Run(){
        auto dir=std::filesystem::path(_wgetenv(L"TEMP"))/std::to_wstring(MovieTime());
        std::filesystem::create_directories(dir);
        GakuHostApi host{};host.queryService=Query;
        StageMovie movie;movie.capture=Capture;
        for(bool clean:{false,true})for(bool range:{false,true}){
            StageMovie real;
            GakuMotion::jsonlite::Value args;
            std::string result,error;
            auto json=std::string(R"({"op":"start","bars":true,"lyrics":true,"fps":60,"audio":false,"clean":)")+
                (clean?"true":"false")+(range?R"(,"range":true,"inPoint":0,"outPoint":10})":"}");
            assert(GakuMotion::jsonlite::ParseText(json,args,error));
            assert(!real.Command(&args,dir.wstring(),"trial",true,false,result,20,0));
            assert(!real.settings.offline && real.settings.Overlay()==clean && real.settings.bars==clean && real.settings.lyrics==clean);
            real.requested=false;
        }
        for(unsigned hz:{60u,120u}){
            StageMovie trial;
            GakuMotion::jsonlite::Value args;
            std::string result,error;
            assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","offline":true,"clean":true,"range":true,"inPoint":0,"outPoint":10,"fps":)"+std::to_string(hz)+R"(,"syncPlay":true,"audio":false})",args,error));
            assert(trial.Command(&args,dir.wstring(),"trial",true,false,result,20,1));
            assert(!trial.Command(&args,dir.wstring(),"trial",true,false,result,20,0));
            trial.requested=false;
            assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","offline":true,"fast":true,"clean":true,"range":true,"inPoint":0,"outPoint":10,"fps":)"+std::to_string(hz)+R"(,"syncPlay":true,"audio":false})",args,error));
            assert(!trial.Command(&args,dir.wstring(),"trial",true,false,result,20,0,{},nullptr,true));
            assert(trial.OfflineBusy()&&!trial.settings.fast);
            trial.requested=false;
            trial.session=std::make_unique<Session>();
            auto& s=*trial.session;
            s.settings=trial.settings;s.fps=trial.rate;s.ready=true;
            assert(trial.Offline() && trial.OfflineRate()==hz && s.FrameLimit()==10*hz && !trial.WantsRender());
            for(unsigned i=0;i<10*hz;++i){
                s.write=i;
                assert(std::abs(trial.OfflineTime()-double(i)/hz)<.000001);
            }
            trial.FailOffline("cancel");
            assert(!trial.Offline() && !movie.Offline());
        }
        {
            Session s;s.fps=60;
            for(int64_t n=0;n<600;++n){
                auto t=n*10000000/60+(n%2?87000:79000);
                auto i=s.PresentIndex(t);
                assert(i==n);
                s.lastSwapTime=t;s.lastSwapIndex=i;
            }
            assert(s.PresentIndex(602*10000000LL/60)==602);
            s.lastSwapIndex=0;s.lastSwapTime=0;
            assert(s.PresentIndex(10000000/180)==0);
            assert(s.PresentIndex(10000000/30)==2);
        }
        GakuMotion::jsonlite::Value a;
        std::string err,out;
        {
            StageMovie recovery;
            Session sample;
            UnityIl2CppBridge il{};
            for(int i=1;i<=3;++i){
                recovery.Fault(sample,"gpu_error");
                assert(!sample.end && recovery.faults==i && sample.skipped==i);
            }
            assert(!recovery.Command(&a,L"","",false,false,out));
            GakuMotion::jsonlite::Value status;
            assert(GakuMotion::jsonlite::ParseText(out,status,err));
            assert(status.IntPath("readbackFailures",0)==3 && !status.BoolPath("syncFallback",true));
            assert(status.StringPath("lastFault","")=="gpu_error");
        }
        {
            auto plugins=dir/L"plugins";
            auto photos=dir/L"照片", movies=dir/L"录像";
            std::filesystem::create_directories(photos);
            std::filesystem::create_directories(movies);
            assert(StageCaptureDirectory::Get(plugins,true)==dir/L"Captures/GakuStage");
            assert(StageCaptureDirectory::Save(plugins,false,photos));
            assert(StageCaptureDirectory::Save(plugins,true,movies));
            assert(StageCaptureDirectory::Get(plugins,true)==movies && StageCaptureDirectory::Get(plugins,false)==photos);
            CheckMotionCapture(plugins);
            if(_wgetenv(L"STAGE_MOTION_OFFLINE_TEST")){MotionOffline(plugins);return;}
            if(_wgetenv(L"STAGE_MOTION_CAPTURE_TEST"))return;
            StageMovie sync;
            assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","syncPlay":true})",a,err));
            assert(!sync.Command(&a,plugins.wstring(),"song",true,false,out,60,12));
            assert(sync.folder==movies && !sync.TakePlayRequest());
            sync.requested=false;
            sync.session=std::make_unique<Session>();
            auto& s=*sync.session;
            std::promise<std::string> task;s.job=task.get_future();
            assert(!sync.TakePlayRequest());
            s.ready=true;
            assert(!sync.Gate(s,MovieTime()) && sync.TakePlayRequest() && !sync.TakePlayRequest());
            sync.Observe(12,false);
            assert(!sync.Gate(s,MovieTime()) && !s.origin);
            sync.Observe(12,true);
            assert(sync.Gate(s,MovieTime()) && !sync.TakePlayRequest());
            task.set_value("");sync.Finish(host);
            StageRuntimeState* state=&State();
            state->timeSeconds=12;state->durationSeconds=60;state->roarPlaying=false;
            SetNativePlaying(*state,true);
            assert(state->timeSeconds==12 && state->roarPlaying && state->roarSeekPending);
            state->roarSeekPending=false;
            SetNativePlaying(*state,true);assert(!state->roarSeekPending);
            state->timeSeconds=60;SetExternalPlaying(*state,true);
            assert(state->timeSeconds==0 && state->meniPlaying);
            auto& st=*state;
            auto stopPanel=[]{
                char response[4096]{};
                uint32_t bytes{};
                assert(WebPanel_HandleMessage(nullptr,R"({"id":17,"method":"stage.movie","params":{"op":"stop"}})",
                    sizeof(response),response,&bytes)==GAKU_OK);
            };
            st.mountStatus=GAKU_STAGE_STATUS_LOADED;
            st.activeStageId="song";st.movie.stage="song";
            st.roarBundle="bundle";st.roarRunner.step=LiveBundleMountRunner::Step::Active;
            st.timeSeconds=17.25f;st.roarPlaying=true;
            st.roarSeekPending=st.roarActorSeekPending=false;
            auto& recording=st.movie;
            recording.session=std::make_unique<Session>();
            recording.session->ready=true;
            recording.session->origin=MovieTime()-10000000;
            std::promise<std::string> finish;
            recording.session->job=finish.get_future();
            stopPanel();
            const auto cutoff=recording.session->end.load();
            assert(cutoff && !st.roarPlaying && st.timeSeconds==17.25f);
            assert(!st.roarSeekPending && !st.roarActorSeekPending);
            st.roarPlaying=true;stopPanel();
            assert(st.roarPlaying && recording.session->end==cutoff);
            finish.set_value("");recording.Finish(host);
            stopPanel();assert(st.roarPlaying);
            recording.requested=true;recording.stage="previous";
            stopPanel();assert(st.roarPlaying);
            st.roarBundle.clear();st.sourceKind=GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE;
            recording.stage="song";recording.requested=true;recording.syncPlay=true;
            st.meniPlaying=true;st.show.seek=false;stopPanel();
            assert(!st.meniPlaying && !st.show.seek && st.timeSeconds==17.25f && !recording.Busy());
            st.meniFollow=true;st.meniPlaying=true;recording.requested=true;stopPanel();
            assert(st.meniPlaying && st.meniFollow);
            puts("Manual recording stop pauses Stage at current time; retry, idle, stale and Motion clocks OK");
            puts("Sync gate and separate capture directories OK");
        }
        if(auto exe=_wgetenv(L"STAGE_OFFLINE_AUDIO_TEST")){
            Session test;
            test.settings.offline=test.settings.range=test.settings.clean=true;
            test.settings.inPoint=.25f;test.settings.outPoint=1.25f;
            test.fps=120;test.track.hz=48000;
            test.track.samples.resize(48000*4);
            for(int i=12000;i<48000;++i){
                int16_t value=int16_t(14000*sin(6.283185307*440*i/48000.));
                memcpy(test.track.samples.data()+4*i,&value,2);
            }
            test.pcm=dir/"sample.m4a";
            assert(test.BakeAudio(exe));
            assert(std::filesystem::file_size(test.pcm)>2000);
            assert(!std::filesystem::exists(dir/"sample.s16le"));
            if(auto fixture=_wgetenv(L"STAGE_MUX_FIXTURE")){
                auto root=std::filesystem::path(fixture);
                for(bool offline:{false,true})for(bool alac:{false,true}){
                    Session s;
                    GakuMotion::jsonlite::Value options;
                    std::string error;
                    assert(GakuMotion::jsonlite::ParseText(alac?R"({"audioCodec":"alac"})":"{}",options,error));
                    assert(!s.settings.Parse(options));
                    assert(s.settings.audioCodec==(alac?"alac":"aac"));
                    s.settings.offline=offline;s.settings.range=true;s.settings.outPoint=2;
                    s.audio=true;s.fps=60;s.encoded=120;
                    s.raw=dir/"mux.video.mp4";
                    std::filesystem::copy_file(root/"input.mp4",s.raw);
                    s.pcm=dir/(offline?"music.m4a":"music.s16le");
                    if(offline){
                        std::ifstream data(root/"input.pcm",std::ios::binary);
                        s.track.hz=48000;
                        s.track.samples.assign(std::istreambuf_iterator<char>(data),{});
                        assert(s.track.samples.size()==384000 && s.BakeAudio(exe));
                    }else std::filesystem::copy_file(root/"input.pcm",s.pcm);
                    s.file=root/(std::string(offline?"offline-":"realtime-")+(alac?"alac":"aac")+".mp4");
                    assert(s.Mux(exe));
                }
            }
            if(auto folder=_wgetenv(L"STAGE_PORTABLE_FIXTURE")){
                const std::filesystem::path root(folder);
                for(bool alac:{false,true}){
                    Session s;
                    s.plugins=root/L"GakuLoader/plugins";
                    s.liveId="env_3d_live_all001-00-noon";
                    s.vocal=alac?"vocal-amao":"default";
                    s.settings.offline=s.settings.range=s.settings.clean=true;
                    s.settings.inPoint=10;s.settings.outPoint=12;
                    s.settings.audioCodec=alac?"alac":"aac";
                    s.audio=true;s.fps=120;s.encoded=240;
                    s.file=root/(alac?"vocal-alac.mp4":"default-aac.mp4");
                    s.raw=dir/"native.video.mp4";s.pcm=dir/"native.offline.m4a";
                    std::filesystem::copy_file(root/"input.mp4",s.raw);
                    assert(s.BakeAudio(exe));
                    assert(!std::filesystem::exists(dir/"native.offline.wav"));
                    assert(s.Mux(exe));
                    assert(std::filesystem::exists(s.file) && !std::filesystem::exists(s.pcm));
                }
                puts("Portable native + vocal AAC / ALAC mux OK");
            }
            puts("offline clock, sync, PCM audio OK");
            return;
        }
        if(auto clip=_wgetenv(L"STAGE_NV_4K")){
            // Real recording pipeline, with an in-process D3D11 frame producer.
            Session s;
            s.w=s.outW=3840;s.h=s.outH=2160;s.fps=120;
            s.settings.encoder="hevc_nvenc";s.settings.range=true;s.settings.outPoint=10;
            s.file=dir/"async4k.mp4";s.raw=dir/"async4k.video.mp4";
            s.finalApi.detach=[](void*){};
            winrt::com_ptr<ID3D11Device> dev;
            winrt::com_ptr<ID3D11DeviceContext> ctx;
            winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
                D3D11_SDK_VERSION,dev.put(),nullptr,ctx.put()));
            D3D11_TEXTURE2D_DESC desc{3840,2160,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},
                D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,0};
            winrt::com_ptr<ID3D11Texture2D> frame;
            winrt::check_hresult(dev->CreateTexture2D(&desc,nullptr,frame.put()));
            std::array<winrt::com_ptr<ID3D11Texture2D>,30> scene;
            std::ifstream video(clip,std::ios::binary);
            std::vector<unsigned> data(3840*2160);
            for(auto& t:scene){
                assert(video.read(reinterpret_cast<char*>(data.data()),data.size()*4));
                D3D11_SUBRESOURCE_DATA initial{data.data(),3840*4,0};
                winrt::check_hresult(dev->CreateTexture2D(&desc,&initial,t.put()));
            }
            s.SubmitFinal(frame.get());
            s.job=std::async(std::launch::async,[&]{return s.Run();});
            while(!s.ready && s.job.wait_for(std::chrono::milliseconds(1))!=std::future_status::ready){}
            assert(s.ready && s.gpuStatus=="present_nvenc");
            winrt::handle timer{CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS)};
            std::jthread watch([&](std::stop_token done){
                for(int i=0;!done.stop_requested();i++){
                    Sleep(1000);
                    fprintf(stderr,"4k %d w=%u r=%u enc=%u skip=%u\n",i,s.write.load(),s.read.load(),s.encoded.load(),s.skipped.load());
                    if(i>=20)std::_Exit(8);
                }
            });
            s.origin=MovieTime();
            for(unsigned n=1;n<=1200;++n){
                LARGE_INTEGER delay{};
                delay.QuadPart=MovieTime()-s.origin-(n-1)*10000000LL/120;
                if(delay.QuadPart<0){
                    assert(SetWaitableTimer(timer.get(),&delay,0,nullptr,nullptr,FALSE));
                    WaitForSingleObject(timer.get(),100);
                }
                ctx->CopyResource(frame.get(),scene[(n-1)%scene.size()].get());
                unsigned mark[36*48*12];
                for(unsigned i=0;i<36*48*12;++i)mark[i]=n&(1u<<((i/48)%12))?0xffffffff:0xff000000;
                D3D11_BOX area{96,360,0,672,396,1};
                ctx->UpdateSubresource(frame.get(),0,&area,mark,48*12*4,0);
                s.SubmitFinal(frame.get());
            }
            s.end=s.origin+100000000LL;s.cv.notify_all();
            auto result=s.job.get();
            printf("4K120 %s peak=%u frames=%u repeats=%u skipped=%u time=%.3f output=%s\n",
                result.c_str(),s.gpu->peakPending,s.encoded.load(),s.duplicates.load(),s.skipped.load(),
                (MovieTime()-s.origin)/1.e7,dir.filename().string().c_str());
            assert(result.empty() && s.encoded==1200 && s.gpu->peakPending>1);
            return;
        }
        if(_wgetenv(L"STAGE_WINDOW_TEST")){
            WNDCLASSW wc{};
            wc.lpszClassName=L"UnityWndClass";wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=DefWindowProcW;
            assert(RegisterClassW(&wc));
            const bool finalTest=_wgetenv(L"STAGE_FINAL_TEST")!=nullptr;
            StageWindowCapture::PhysicalPixels pixelsScope;
            RECT rect{0,0,finalTest?1920:320,finalTest?1080:180};
            AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
            HWND wnd=CreateWindowExW(WS_EX_NOACTIVATE,wc.lpszClassName,L"GakuStage capture test",
                WS_OVERLAPPEDWINDOW,60,60,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,nullptr);
            assert(wnd);
            if(!finalTest)ShowWindow(wnd,SW_SHOWNOACTIVATE);
            const bool delay=_wgetenv(L"STAGE_SYNC_TEST")!=nullptr;
            const bool direct=finalTest;
            const bool capped=direct && _wgetenv(L"STAGE_FINAL_60");
            const bool pace=capped && _wgetenv(L"STAGE_FINAL_PACE");
            const bool exact=capped && _wgetenv(L"STAGE_FINAL_RANGE");
            const bool jitter=capped && _wgetenv(L"STAGE_FINAL_JITTER");
            unsigned tick=0;
            int64_t startTick=0;
            unsigned submitted=0;
            winrt::handle timer{CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS)};
            std::vector<unsigned> pixels,caption;
            int64_t due{};

            winrt::com_ptr<IDXGISwapChain> chain;
            winrt::com_ptr<ID3D11Device> device;
            winrt::com_ptr<ID3D11DeviceContext> context;
            if(direct){
                host.abiVersion=1;host.structSize=sizeof(host);
                StageWindowCapture::PhysicalPixels physical;
                DXGI_SWAP_CHAIN_DESC sd{};
                sd.BufferCount=2;sd.OutputWindow=wnd;sd.Windowed=TRUE;sd.SampleDesc.Count=1;
                sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
                sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
                assert(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
                    D3D11_SDK_VERSION,&sd,chain.put(),device.put(),nullptr,context.put())));
                // Simulate the loader dispatch, without registering any other plugin.
                GakuScreenshotServiceV1 snap{};
                assert(StagePresent::Capture(host,snap) && present);
                GakuScreenshotCapabilitiesV1 caps{};
                assert(!snap.getCapabilities(snap.context,&caps) && caps.windowWidth==1920 && caps.windowHeight==1080);
                winrt::com_ptr<ID3D11Texture2D> frame;
                assert(SUCCEEDED(chain->GetBuffer(0,__uuidof(ID3D11Texture2D),frame.put_void())));
                winrt::com_ptr<ID3D11RenderTargetView> view;
                assert(SUCCEEDED(device->CreateRenderTargetView(frame.get(),nullptr,view.put())));
                const float red[]{1.f,0.f,0.f,0.f};
                context->ClearRenderTargetView(view.get(),red);
                assert(!snap.armPresentCapture(snap.context,42,1920,1080,GAKU_PIXEL_RGBA8_SRGB_TOPDOWN));
                assert(snap.armPresentCapture(snap.context,43,1920,1080,GAKU_PIXEL_RGBA8_SRGB_TOPDOWN)!=GAKU_OK);
                present(chain.get(),0,0);
                std::vector<unsigned> result(1920*1080);
                GakuScreenshotFrameInfoV1 info{};uint64_t id{};
                assert(!snap.consumePresentCapture(snap.context,&id,result.data(),result.size()*4,&info,nullptr,0));
                assert(id==42 && info.rowPitch==7680 && result.front()==0xff0000ffu && result.back()==result.front());
                puts("Standalone Present photo: BGRA to RGBA, alpha, busy and dimensions OK");
            }
            if(direct && _wgetenv(L"STAGE_MOTION_WINDOW_TEST")){
                CheckMotionWindow(dir/L"plugins",host,wnd,chain.get(),device.get(),context.get());
                DestroyWindow(wnd);
                return;
            }
            const bool overlay=_wgetenv(L"STAGE_WINDOW_OVERLAY")!=nullptr;
            int64_t sent{};
            assert(GakuMotion::jsonlite::ParseText(exact?R"({"op":"start","fps":60,"range":true,"inPoint":0,"outPoint":10,"size":"1440","audio":false,"encoder":"hevc_nvenc"})":capped?R"({"op":"start","fps":60,"size":"1440","audio":false,"encoder":"hevc_nvenc"})":direct?R"({"op":"start","fps":120,"size":"1440","audio":false,"encoder":"hevc_nvenc"})":overlay?R"({"op":"start","fps":120,"audio":false,"encoder":"h264_nvenc"})":delay?R"({"op":"start","syncPlay":true,"fps":30,"audio":false,"encoder":"h264_nvenc"})":
                R"({"op":"start","fps":30,"audio":false,"encoder":"h264_nvenc"})",a,err));
            assert(!movie.Command(&a,(dir/L"plugins").wstring(),"song",true,false,out,10.f));
            const auto deadline=MovieTime()+200000000;
            const bool early=_wgetenv(L"STAGE_WINDOW_EARLY")!=nullptr;
            const bool resize=_wgetenv(L"STAGE_WINDOW_RESIZE")!=nullptr;
            bool stopped=false;
            while(movie.Busy() && MovieTime()<deadline){
                MSG msg{};
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
                if(pace)StageFrameCap::Pace(60);
                const auto t=MovieTime();
                if(exact){
                    float position=pace?(movie.session && movie.session->origin?float(t-movie.session->origin)/1.e7f:0.f):float(submitted)/60.f;
                    stopped=position>=10.f;
                    movie.Observe(position,!stopped,stopped);
                    movie.Tick(host,"song",true);
                }
                if(direct){
                    winrt::com_ptr<ID3D11Texture2D> back;
                    assert(SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(back.put()))));
                    D3D11_TEXTURE2D_DESC d{};back->GetDesc(&d);
                    if(pixels.empty()){
                        pixels.assign(size_t(d.Width)*d.Height,0xffdc1e14);
                        caption=pixels;
                        HDC dc=CreateCompatibleDC(nullptr);
                        BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),LONG(d.Width),-LONG(d.Height),1,32,BI_RGB};
                        void* data{};auto dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
                        auto prior=SelectObject(dc,dib);
                        memcpy(data,pixels.data(),pixels.size()*4);
                        RECT top{0,0,LONG(d.Width),180},bottom{0,900,LONG(d.Width),1080};
                        for(auto bar:{top,bottom})FillRect(dc,&bar,(HBRUSH)GetStockObject(BLACK_BRUSH));
                        SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
                        TextOutW(dc,800,950,L"Stage 123",9);GdiFlush();
                        memcpy(caption.data(),data,caption.size()*4);
                        SelectObject(dc,prior);DeleteObject(dib);DeleteDC(dc);
                    }
                    auto* image=&pixels;
                    if(movie.session && movie.session->origin && !movie.session->end)++submitted;
                    if(movie.session && movie.session->origin && t-movie.session->origin<10000000){
                        image=&caption;
                    }
                    for(unsigned y=60;y<90;++y)(*image)[(y+200)*d.Width+(t/40000)%d.Width]=0xffffffff;
                    // Each submitted frame carries an independently decodable 12-bit ID.
                    if(capped)for(unsigned y=360;y<396;++y)
                        for(unsigned bit=0;bit<12;++bit)
                            std::fill_n(image->data()+y*d.Width+96+bit*48,36,(submitted>>bit)&1?0xffffffff:0xff000000);
                    context->UpdateSubresource(back.get(),0,nullptr,image->data(),d.Width*4,0);
                    if(present)present(chain.get(),0,0);else chain->Present(0,0);
                }else{
                auto dc=GetDC(wnd);
                RECT r{0,0,320,180};
                auto brush=CreateSolidBrush(RGB(220,30,20));
                FillRect(dc,&r,brush);DeleteObject(brush);
                int x=int(t/100000%250);RECT mark{x,30,x+40,70};
                FillRect(dc,&mark,(HBRUSH)GetStockObject(WHITE_BRUSH));
                if(overlay && movie.session && movie.session->origin && t-movie.session->origin<10000000){
                    RECT top{0,0,320,24},bottom{0,156,320,180};
                    for(auto bar:{top,bottom})FillRect(dc,&bar,(HBRUSH)GetStockObject(BLACK_BRUSH));
                    SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
                    TextOutW(dc,120,158,L"Stage 123",9);
                }
                ReleaseDC(wnd,dc);
                }
                if(!exact)movie.Tick(host,"song",true);
                if(delay){
                    if(movie.TakePlayRequest()){assert(!sent);sent=t;}
                    if(sent && t-sent<15000000 && movie.session)assert(!movie.session->origin && !movie.session->write);
                    movie.Observe(12,sent && t-sent>=15000000);
                }
                if(!exact && !stopped && movie.session && movie.session->origin && t-movie.session->origin>(early?1:resize?7000000:capped?100000000:20000000)){
                    stopped=true;
                    if(resize){SetWindowPos(wnd,nullptr,0,0,400,250,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);continue;}
                    assert(GakuMotion::jsonlite::ParseText(R"({"op":"stop"})",a,err));
                    assert(!movie.Command(&a,dir.wstring(),"song",true,false,out));
                }
                if(pace)continue;
                if(direct){
                    if(!due)due=t;
                    if(capped){
                        if(!startTick)startTick=t;
                        ++tick;
                        due=startTick+int64_t(tick)*10000000/60+(jitter && tick%2?24000:0);
                    }else due+=100000;
                    LARGE_INTEGER delayTicks{};delayTicks.QuadPart=MovieTime()-due;
                    if(delayTicks.QuadPart<0){
                        assert(SetWaitableTimer(timer.get(),&delayTicks,0,nullptr,nullptr,FALSE));
                        WaitForSingleObject(timer.get(),100);
                    }else due=MovieTime();
                }else Sleep(overlay?4:10);
            }
            if(delay)assert(sent && movie.lastFile.parent_path()==dir/L"录像");
            if(direct){
                printf("submitted=%u\n",submitted);
                printf("final route=%s frames=%u repeats=%u\n",movie.lastGpuStatus.c_str(),movie.lastEncoded,movie.lastRepeats);
                assert(movie.lastGpuStatus=="present_nvenc");
                assert(SUCCEEDED(chain->ResizeBuffers(0,0,0,DXGI_FORMAT_UNKNOWN,0)));
                StagePresent::Instance().Close();
            }
            DestroyWindow(wnd);
            printf("Window capture: %s, Present requests=%d, %s\n",movie.reason.c_str(),arms,dir.filename().string().c_str());
            if(overlay)printf("overlay %s frames=%u repeats=%u\n",movie.lastGpuStatus.c_str(),movie.lastEncoded,movie.lastRepeats);
            if(movie.Busy() || arms || !stopped || (!early && (resize==movie.reason.empty() || movie.lastFile.empty())))exit(1);
            return;
        }
        if(_wgetenv(L"STAGE_MOVIE_STRESS")){
            longRun=true;
            CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            Microsoft::WRL::ComPtr<IXAudio2> xa;
            IXAudio2MasteringVoice* master{};IXAudio2SourceVoice* voice{};
            WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
            assert(SUCCEEDED(XAudio2Create(&xa)) && SUCCEEDED(xa->CreateMasteringVoice(&master)) &&
                SUCCEEDED(xa->CreateSourceVoice(&voice,&fmt)));
            BYTE zeros[48000]{};XAUDIO2_BUFFER packet{};
            packet.pAudioData=zeros;packet.AudioBytes=sizeof(zeros);packet.LoopCount=XAUDIO2_LOOP_INFINITE;
            assert(SUCCEEDED(voice->SubmitSourceBuffer(&packet)) && SUCCEEDED(voice->Start()));
            assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","legacyPresent":true,"fps":60,"audio":true})",a,err));
            const bool interval=_wgetenv(L"STAGE_RANGE_STRESS")!=nullptr;
            if(interval)assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","legacyPresent":true,"fps":60,"audio":true,"range":true,"inPoint":1,"outPoint":31})",a,err));
            assert(!movie.Command(&a,(dir/L"plugins").wstring(),"song",true,false,out,40,0));
            int64_t readyAt{};
            std::vector<int64_t> cost;
            auto deadline=MovieTime()+650000000;
            while(movie.Busy() && MovieTime()<deadline){
                const auto now=MovieTime();
                if(interval && movie.session && movie.session->ready){
                    if(!readyAt)readyAt=now;
                    double wall=(now-readyAt)/1.e7;
                    movie.Observe(float(wall-std::clamp(wall-15.,0.,5.)),wall<15. || wall>=20.);
                }
                if(!interval && movie.session && movie.session->origin && !movie.session->end &&
                    now-movie.session->origin>=300000000)StageMovie::Stop(*movie.session,now);
                auto before=ticket;
                movie.Tick(host,"song",true);
                if(before)cost.push_back(MovieTime()-now);
                Sleep(2);
            }
            voice->DestroyVoice();master->DestroyVoice();xa.Reset();CoUninitialize();
            printf("Stress: %s, %d arms, folder %s\n",movie.reason.c_str(),arms,dir.filename().string().c_str());
            assert(!movie.Busy() && movie.reason.empty() && !cost.empty());
            std::sort(cost.begin(),cost.end());
            printf("Mock Present + tick p50 %.3f ms p95 %.3f ms, no GPU readback\n",
                cost[cost.size()/2]/10000.,cost[cost.size()*95/100]/10000.);
            return;
        }
        assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","legacyPresent":true,"fps":30,"audio":false})",a,err));
        assert(movie.Command(&a,(dir/L"plugins").wstring(),"song",true,true,out));
        assert(!movie.Command(&a,(dir/L"plugins").wstring(),"song",true,false,out));
        for(int i=0;i<4000 && movie.Busy();i++){
            movie.Tick(host,arms>20?"other":"song",true);Sleep(6);
        }
        printf("Active test: %s (%d arms)\n",movie.reason.c_str(),arms);
        assert(!movie.Busy() && arms==21 && !ticket && std::filesystem::file_size(movie.lastFile)>0);
        // Force a full producer queue. No new capture or waiting for a slot.
        movie.session=std::make_unique<Session>();
        auto& full=*movie.session;
        movie.stage="song";full.ready=true;full.write=StageMovie::slots;full.fps=60;
        std::promise<std::string> slow;
        full.job=slow.get_future();
        auto began=MovieTime();
        for(int i=0;i<20;++i)movie.Tick(host,"song",true);
        assert(arms==21 && full.skipped==20 && MovieTime()-began<500000);
        slow.set_value("");movie.Finish(host);
        puts("Full queue: 20 ticks without arming or waiting");
        // One packet crosses two pauses. Keep only the three audible spans.
        MovieCuts cuts;
        cuts.Hold(true,1010000);cuts.Hold(false,1030000);
        cuts.Hold(true,1040000);cuts.Hold(false,1060000);
        std::vector<UINT32> audioFrames(336);
        for(unsigned i=0;i<audioFrames.size();++i)audioFrames[i]=i;
        MovieSamples samples;
        std::ostringstream pcm;
        samples.Range(pcm,cuts,1000000,1000000,(BYTE*)audioFrames.data(),336,false);
        auto kept=pcm.str();
        assert(kept.size()==144*4);
        for(unsigned i=0;i<3;i++)assert(!memcmp(kept.data()+i*48*4,audioFrames.data()+i*144,48*4));
        assert(cuts.At(1005000).removed==0 && cuts.At(1070000).removed==40000);
        assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","legacyPresent":true,"range":true,"inPoint":2,"outPoint":3,"audio":false})",a,err));
        auto arm=[&](float duration,float pos){return movie.Command(&a,(dir/L"plugins").wstring(),"song",true,false,out,duration,pos);};
        assert(arm(2,0) && arm(5,2.2f) && !movie.Busy());
        assert(!arm(5,0));
        auto tick=[&](float t,bool play,bool ended=false){
            movie.Observe(t,play,ended);movie.Tick(host,"song",true);Sleep(3);
        };
        auto waitReady=[&]{
            auto deadline=MovieTime()+200000000;
            while(movie.Busy() && (!movie.session || !movie.session->ready) && MovieTime()<deadline)tick(1,true);
            assert(movie.session && movie.session->ready);
        };
        auto finish=[&]{
            auto deadline=MovieTime()+150000000;
            while(movie.Busy() && MovieTime()<deadline){movie.Tick(host,"song",true);Sleep(4);}
            assert(!movie.Busy() && !ticket);
        };
        waitReady();
        tick(2,false);assert(arms==21);
        tick(2,true);assert(arms==22);
        auto& clip=*movie.session;
        while(clip.Elapsed(MovieTime())<5000000)tick(2.4f,true);
        tick(2.5f,false);auto before=arms;
        auto frozen=clip.Elapsed(MovieTime());
        auto resume=MovieTime()+42000000;
        while(MovieTime()<resume)tick(2.5f,false);
        assert(movie.Busy() && arms==before && clip.Elapsed(MovieTime())==frozen);
        tick(2.5f,true);
        while(clip.Elapsed(MovieTime())<10000000)tick(2.9f,true);
        before=arms;tick(3,true);finish();
        std::filesystem::copy_file(movie.lastFile,dir/"interval.mp4");
        assert(before==arms && movie.reason.empty() && std::filesystem::file_size(movie.lastFile)>0);
        assert(!arm(5,0));waitReady();movie.Interrupt(true);finish();
        assert(!movie.reason.empty() && movie.lastFile.empty());
        assert(!arm(5,0));tick(2.8f,true);finish();
        assert(!movie.reason.empty() && movie.lastFile.empty());
        assert(!arm(5,0));waitReady();tick(2,true);tick(0,true,true);finish();
        assert(std::filesystem::file_size(movie.lastFile)>0);
        puts("Interval: delayed start, 4.2s pause, resume, exclusive stop, seek cancellation, missed start, loop and PCM cuts OK");
        MovieSettings cfg;
        GakuMotion::jsonlite::Value bad;
        assert(GakuMotion::jsonlite::ParseText(R"({"format":"webm","encoder":"h264_nvenc"})",bad,err));
        assert(cfg.Parse(bad));
        assert(GakuMotion::jsonlite::ParseText(R"({"size":"custom","width":1919,"height":1080})",bad,err));
        assert(cfg.Parse(bad));
        assert(!MovieSettings::Rate(61));
        unsigned x{},y{};
        assert(GakuMotion::jsonlite::ParseText(R"({"size":"1602"})",bad,err));
        assert(!cfg.Parse(bad));
        cfg.Dimensions(3840,2188,x,y);
        assert(x==2848 && y==1602);
        for(auto dim:{720,1080,1440,1602,2160}){
            cfg.size=std::to_string(dim);cfg.Dimensions(720,1280,x,y);
            assert(x==dim && y==dim*16/9);
        }
        for(auto codec:{"invalid","ffv1","prores_ks","libvpx-vp9"}){
            MovieSettings blocked;blocked.encoder=codec;
            for(auto ext:{"mp4","mov","mkv","webm"}){blocked.format=ext;assert(!blocked.Compatible());}
        }
        {
            MovieSettings rates;Value args;
            assert(GakuMotion::jsonlite::ParseText(R"({"bitrateMbps":12,"audioKbps":192})",args,err));
            assert(!rates.Parse(args) && rates.bitrateMbps==12 && rates.audioKbps==192);
            for(auto json:{R"({"bitrateMbps":201})",R"({"bitrateMbps":-1})",R"({"bitrateMbps":1.5})",R"({"audioKbps":96})"}){
                assert(GakuMotion::jsonlite::ParseText(json,args,err) && rates.Parse(args));
            }
        }
        const bool direct=_wgetenv(L"STAGE_GPU_TEST")!=nullptr;
        winrt::com_ptr<ID3D11Device> device;
        winrt::com_ptr<ID3D11DeviceContext> context;
        UnityIl2CppBridge il{};
        if(direct){
            winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
                D3D11_SDK_VERSION,device.put(),nullptr,context.put()));
            il.ready=true;
            il.domainGet=[]()->void*{return &ticket;};
            il.domainGetAssemblies=[](void* o,size_t* count){static void* assembly=o;*count=1;return &assembly;};
            il.assemblyGetImage=il.objectUnbox=[](void* o){return o;};
            il.classFromName=[](void* o,const char*,const char*){return o;};
            il.classGetMethod=[](void*,const char* n,int)->void*{return const_cast<char*>(n);};
            il.runtimeInvoke=[](void* m,void* self,void** a,void**)->void*{
                auto name=std::string_view(static_cast<char*>(m));
                if(name=="get_graphicsDeviceType"){static int type=2;return &type;}
                if(name=="GetNativeTexturePtr"){static void* native;native=self;return &native;}
                assert(name=="IssuePluginEvent");
                using Fn=void(__stdcall*)(int);
                (*static_cast<Fn*>(a[0]))(*static_cast<int*>(a[1]));
                return nullptr;
            };
        }
        if(direct){
            Session unavailable;
            unavailable.settings.offline=unavailable.settings.clean=unavailable.audio=true;
            unavailable.settings.window=false;
            unavailable.w=unavailable.outW=2560;unavailable.h=unavailable.outH=1440;
            unavailable.fps=120;unavailable.pcm=dir/"unexpected.m4a";
            assert(unavailable.Run().find("ineligible")!=std::string::npos && !std::filesystem::exists(unavailable.pcm));
            for(bool offline:{true,false})for(unsigned rate:{60u,120u})for(bool middle:{false,true}){
                Session fit;
                fit.settings.window=false;
                fit.settings.offline=offline;fit.settings.clean=fit.settings.range=fit.fitClean=true;
                fit.settings.bars=fit.settings.lyrics=true;
                fit.settings.encoder="hevc_nvenc";fit.settings.outPoint=12.f/rate;
                fit.settings.size=middle?"1602":rate==120?"1440":"2160";
                fit.settings.Dimensions(3840,2188,fit.outW,fit.outH);
                fit.w=fit.outW;fit.h=fit.outH;
                fit.fps=rate;
                fit.file=dir/(std::string(middle?"1602-":"")+(offline?"fit-":"real-")+std::to_string(rate)+".mp4");
                fit.raw=fit.file;fit.raw.replace_extension(".video.mp4");
                fit.pcm=fit.file;fit.pcm.replace_extension(".offline.m4a");
                D3D11_TEXTURE2D_DESC d{};
                d.Width=3840;d.Height=2188;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
                d.Format=DXGI_FORMAT_R8G8B8A8_TYPELESS;
                d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
                winrt::com_ptr<ID3D11Texture2D> texture;
                winrt::check_hresult(device->CreateTexture2D(&d,nullptr,texture.put()));
                std::vector<unsigned> pixels(d.Width*d.Height,0xff0000ffu);
                std::fill_n(pixels.begin(),pixels.size()/2,0xffff0000u);
                // An off-centre stripe reveals vertical squeezing even when the bars look correct.
                std::fill_n(pixels.begin()+d.Width*(d.Height*3/4),d.Width*32,0xff00ffffu);
                context->UpdateSubresource(texture.get(),0,nullptr,pixels.data(),d.Width*4,0);
                assert(fit.events.Connect(il,texture.get()));
                fit.job=std::async(std::launch::async,[&]{return fit.Run();});
                while(!fit.ready && fit.job.wait_for(std::chrono::milliseconds(5))!=std::future_status::ready){}
                assert(fit.ready && fit.gpu);
                fit.origin=MovieTime();
                for(unsigned i=0;i<12;i++){
                    while(fit.Full()){assert(fit.job.wait_for(std::chrono::milliseconds(1))!=std::future_status::ready);}
                    unsigned n=i%StageMovie::slots;
                    fit.frames[n].index=i;
                    auto& layer=fit.frames[n].overlay;
                    layer={};
                    if(i>=3 && i<9)layer.aspect=2.35f;
                    if(i>=6 && i<11){
                        layer.original="ただ月光を待ってる";
                        layer.chinese="海奏摇篮曲";
                        layer.jp.size=layer.zh.size=42;
                        layer.jp.width=layer.zh.width=100;
                        layer.jp.topAligned=true;layer.jp.alignment=258;
                        layer.jp.y=7.593f;layer.zh.y=6;
                        layer.zh.characterSpacing=2;
                        if(i==7 || i==10){
                            layer.jp.x=30;layer.jp.y=32;layer.jp.width=40;
                            layer.jp.alignment=257;layer.jp.outlineWidth=.4f;
                            layer.zh.x=70;layer.zh.y=18;layer.zh.width=40;
                            layer.zh.alignment=516;layer.zh.size=52;
                        }
                        layer.zh.font="msyh.ttc";
                        layer.zh.color={0,1,0,1};
                        layer.font=std::filesystem::path(_wgetenv(L"WINDIR"))/L"Fonts/msyh.ttc";
                        if(auto* path=_wgetenv(L"STAGE_TEST_FONT"))layer.font=path;
                    }
                    auto transfer=fit.gpu->Start(n);
                    assert(fit.events.Post(il,n,[transfer]{transfer->Copy();}));
                    ++fit.write;fit.cv.notify_one();
                }
                StageMovie::Stop(fit,MovieTime());
                auto result=fit.job.get();if(!result.empty())fprintf(stderr,"%s\n",result.c_str());
                assert(result.empty() && fit.encoded==12 && !fit.duplicates);
                printf("3840x2188 -> %ux%u %u fps offline GPU fit OK\n",fit.w,fit.h,rate);
            }
        }
        int seq=0;
        for(auto [container,encoder,fps]:std::initializer_list<std::tuple<std::string,std::string,int>>{
            {"mp4","auto",30},{"mp4","auto",60},{"mkv","h264_nvenc",24},{"mov","hevc_nvenc",25},
            {"mov","h264_nvenc",48},{"mp4","hevc_nvenc",50},{"mov","h264_nvenc",90},
            {"mkv","hevc_nvenc",120},{"mkv","hevc_nvenc",30}}){
            ++seq;
            Session s;s.settings.window=false;s.settings.clean=true;s.fps=fps;s.w=3840;s.h=2160;StageMovie::Size(s);
            assert(s.outW==1920 && s.outH==1080);
            s.settings.format=container;s.settings.encoder=encoder;
            if(seq%2==0){s.settings.bitrateMbps=12;s.settings.audioKbps=192;}
            s.w=seq<=2?1920:320;s.h=seq<=2?1080:180;
            if(seq>2){s.outW=384;s.outH=256;}
            winrt::com_ptr<ID3D11Texture2D> texture;
            winrt::com_ptr<ID3D11RenderTargetView> target;
            if(direct){
                if(fps==120){s.outW=2560;s.outH=1440;}
                s.w=s.outW;s.h=s.outH;
                D3D11_TEXTURE2D_DESC d{};
                d.Width=s.w;d.Height=s.h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
                d.Format=DXGI_FORMAT_R8G8B8A8_TYPELESS;
                d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
                winrt::check_hresult(device->CreateTexture2D(&d,nullptr,texture.put()));
                D3D11_RENDER_TARGET_VIEW_DESC view{};
                view.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                view.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
                winrt::check_hresult(device->CreateRenderTargetView(texture.get(),&view,target.put()));
                assert(s.events.Connect(il,texture.get()));
            }
            const auto name=seq<=2?std::to_string(fps):encoder+"-"+std::to_string(fps);
            s.file=dir/(name+"."+container);
            s.raw=s.file;s.raw.replace_extension(".video."+container);s.pcm=s.file;s.pcm.replace_extension(".pcm");
            s.settings.range=true;s.settings.outPoint=3;
            s.origin=MovieTime();
            s.cuts.Hold(true,s.origin+15000000);s.cuts.Hold(false,s.origin+55000000);
            assert(s.Index(s.origin+3604LL*10000000)==3600*fps);
            auto start=MovieTime();
            s.job=std::async(std::launch::async,[&]{return s.Run();});
            while(!s.ready && s.job.wait_for(std::chrono::milliseconds(5))!=std::future_status::ready){}
            assert(s.ready && (!direct || s.gpu));
            start=MovieTime();
            for(int i=0;i<fps*3;++i){
                if(i==fps/2 || i==fps+2)continue;
                while(s.write-s.read>=StageMovie::slots)Sleep(1);
                auto& slot=s.frames[s.write%StageMovie::slots];slot.index=s.Index(s.origin+i*10000000LL/fps+(i*2>=3*fps?40000000:0));
                if(direct){
                    float c=(i==fps || i==fps*2)?1.f:0.f;
                    float rgba[]{c,c,c,1};
                    context->ClearRenderTargetView(target.get(),rgba);
                    unsigned n=s.write%StageMovie::slots;
                    auto frame=s.gpu->Start(n);
                    assert(s.events.Post(il,n,[frame]{frame->Copy();}));
                }else memset(slot.rgba.data(),i==fps || i==fps*2?255:0,slot.rgba.size());
                ++s.write;s.cv.notify_one();
            }
            StageMovie::Stop(s,s.origin+70000000);
            auto problem=s.job.get();if(!problem.empty())printf("%s %s\n",encoder.c_str(),problem.c_str());assert(problem.empty() && s.encoded==fps*3 && s.duplicates==2);
            printf("%s %d: %u frames, repeats=%u, %.2fs encode incl. pipe close, %s\n",encoder.c_str(),fps,s.encoded.load(),
               s.duplicates.load(),(MovieTime()-start)/1.e7,s.actual.c_str());
            s.pcm=s.file;s.pcm.replace_extension(".s16le");
            auto final=s.file;s.file=dir/(name+"-av."+container);s.raw=final;
            MovieSamples samples;
            std::ofstream audio(s.pcm,std::ios::binary);std::vector<short> pulse(4800*2);
            for(size_t j=0;j<pulse.size();++j)pulse[j]=short(16000*sin(6.283185307*880*(j/2)/48000.));
            for(int k:{1,2})samples.Range(audio,s.cuts,s.origin+k*10000000+(k==2?40000000:0),s.origin,(BYTE*)pulse.data(),4800,false);
            assert(samples.written==100800);audio.close();
            s.audio=true; assert(s.hardware && (s.actual=="h264_nvenc" || s.actual=="hevc_nvenc"));
            auto probe=StageMovie::Pipeline::Probe("");assert(s.Mux(probe.ffmpegPath));
        }
        printf("output %s\n",dir.filename().string().c_str());
    }
};
}
int main(int argc,char** argv){
    GakuStage::MovieTest::OfflineQueue();
    if(argc==2 && !strcmp(argv[1],"--offline-queue"))return 0;
    GakuStage::MovieTest::Run();
}
