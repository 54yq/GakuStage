#pragma once
#include "StageMovieAudio.hpp"
#include "RoarAudio.hpp"
#include "StageWindowCapture.hpp"
#include "StageMovieSettings.hpp"
#include "StageMovieReadback.hpp"
#include "StageMovieColor.hpp"
#include "StageMovieGpu.hpp"
#include "../include/GakuFinalFrame.h"
#include "StageMovieRenderEvents.hpp"
#include "../include/VideoExporter/FfmpegPipeline.hpp"
#include <condition_variable>
#include <thread>

namespace GakuStage {
class StageMovie {
    friend struct MovieTest;
    friend class MotionCapture;
    const wchar_t* filePrefix=L"Stage";
    using Pipeline=VideoExporter::FfmpegPipeline;
    using Service=GakuScreenshotServiceV1;
    decltype(&StagePresent::Capture) capture=StagePresent::Capture;
    MovieOverlay (*readOverlay)(const MovieSettings&){};
    struct Frame { MovieOverlay overlay; std::vector<uint8_t> rgba,planes; int64_t index{}; };
    static constexpr unsigned slots=4;
    struct OfflineTrack {
        std::vector<uint8_t> samples;
        unsigned hz{};
        // Motion supplies a local, rendered PCM16 wave. It retains ownership.
        std::filesystem::path motionWave;
        uint64_t exactFrames{};
        bool LoadWave(unsigned fps) {
            if(motionWave.empty() || !exactFrames || !fps)return false;
            // The client may unload while we are reading. Let it remove its
            // private WAV and finish this snapshot using only our open handle.
            HANDLE file=CreateFileW(motionWave.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                                    nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
            if(file==INVALID_HANDLE_VALUE)return false;
            struct Close {HANDLE file;~Close(){CloseHandle(file);}} close{file};
            LARGE_INTEGER size{};
            const auto bytes=exactFrames*48000/fps*4;
            if(!bytes || bytes>INT32_MAX || !GetFileSizeEx(file,&size) || size.QuadPart!=int64_t(44+bytes))return false;
            auto read=[file](void* data,DWORD n){DWORD got{};return ReadFile(file,data,n,&got,nullptr) && got==n;};
            std::array<uint8_t,44> hdr{};
            if(!read(hdr.data(),DWORD(hdr.size())))return false;
            auto le=[&](unsigned offset){uint32_t n{};std::memcpy(&n,hdr.data()+offset,4);return n;};
            const bool valid=!std::memcmp(hdr.data(),"RIFF",4) && !std::memcmp(hdr.data()+8,"WAVEfmt ",8) &&
                le(4)==bytes+36 && le(16)==16 && le(20)==0x00020001 && le(24)==48000 &&
                le(28)==192000 && le(32)==0x00100004 && !std::memcmp(hdr.data()+36,"data",4) &&
                le(40)==bytes;
            if(!valid)return false;
            samples.resize(size_t(bytes));
            if(!read(samples.data(),DWORD(bytes)))return false;
            hz=48000;
            motionWave.clear();
            return true;
        }
    } pendingTrack;
    struct Session {
        OfflineTrack track;
        unsigned w{},h{},outW{},outH{},fps{},sourceW{},sourceH{};
        bool audio{},fitClean{};
        std::filesystem::path plugins;
        std::string liveId,vocal;
        bool BakeAudio(const std::wstring& ffmpegPath,unsigned recordedFrames=0){
            if(track.hz){
                // RoarAudio has already validated stereo 16-bit PCM. Trim at
                // sample boundaries and pad a silent tail to the video length.
                const auto first=size_t(std::llround(settings.inPoint*double(track.hz)))*4;
                const auto bytes=size_t(std::llround(double(recordedFrames?recordedFrames:FrameLimit())*track.hz/fps))*4;
                auto rawPath=pcm;rawPath.replace_extension(L".s16le");
                if(!bytes||std::filesystem::exists(rawPath))return false;
                std::ofstream out(rawPath,std::ios::binary|std::ios::_Noreplace);
                if(!out)return false;
                const size_t count=first<track.samples.size()?std::min(bytes,track.samples.size()-first):0;
                if(count)out.write(reinterpret_cast<const char*>(track.samples.data()+first),count);
                if(count<bytes){out.seekp(bytes-1);out.put(0);}
                out.close();
                std::vector<std::wstring> args{L"-nostdin",L"-n",L"-v",L"error",L"-f",L"s16le",L"-ar",std::to_wstring(track.hz),L"-ac",L"2",L"-i",rawPath.wstring()};
                settings.AddAudio(args);args.push_back(pcm.wstring());
                DWORD code=1;std::string output,error;
                bool ok=out&&Pipeline::RunProcessCapture(ffmpegPath,args,90000,code,output,error,&abort)&&!code;
                std::error_code ec;std::filesystem::remove(rawPath,ec);
                return ok;
            }
            const auto prepare=plugins/L"GakuStage/Prepare";
            const auto python=prepare/L"python.exe",worker=prepare/L"stage_offline_audio.py";
            auto wav=pcm;wav.replace_extension(L".wav");
            if(std::filesystem::exists(wav) || std::filesystem::exists(pcm))return false;
            struct TemporaryWave {
                std::filesystem::path path;
                ~TemporaryWave(){std::error_code ec;std::filesystem::remove(path,ec);}
            } temporary{wav};
            DWORD code=1;
            std::string error,output;
            std::vector<std::wstring> args{L"-B",L"-X",L"utf8",worker.wstring(),plugins.parent_path().parent_path().wstring(),
                std::wstring(liveId.begin(),liveId.end()),vocal.empty()?L"default":std::wstring(vocal.begin(),vocal.end()),
                std::to_wstring(settings.inPoint),std::to_wstring(settings.inPoint+double(FrameLimit())/fps),wav.wstring(),ffmpegPath};
            if(!Pipeline::RunProcessCapture(python.wstring(),args,45000,code,output,error,&abort) || code)return false;
            args={L"-nostdin",L"-n",L"-v",L"error",L"-i",wav.wstring()};
            settings.AddAudio(args);args.push_back(pcm.wstring());
            if(!Pipeline::RunProcessCapture(ffmpegPath,args,90000,code,output,error,&abort) || code)return false;
            return true;
        }
        HWND window{};
        int64_t captureInterval=-1;unsigned windowFrames{};
        MovieSettings settings;
        std::string ffmpeg,actual;
        unsigned slowReads{};
        GakuFinalFrameService finalApi{};
        winrt::com_ptr<ID3D11Device> swapDevice;
        D3D11_TEXTURE2D_DESC swapDesc{};
        std::atomic<bool> identified{},swapChanged{};
        int64_t lastSwapIndex=-1,lastSwapTime=-1;
        int64_t PresentIndex(int64_t elapsed) const {
            // At equal rates, jitter across half a frame must not alternate
            // a duplicate and a drop. Keep the next slot only for matching
            // cadence, with a bounded error vs. the audio clock.
            const auto units=elapsed*fps;
            const auto next=lastSwapIndex+1;
            if(lastSwapTime>=0){
                const auto spacing=(elapsed-lastSwapTime)*fps;
                if(spacing>=6500000 && spacing<=13500000 &&
                   std::abs(units-next*10000000)<9000000)return next;
            }
            return (units+5000000)/10000000;
        }
        std::string swapFallback="service_missing";
        void Detach(){
            if(finalApi.detach){finalApi.detach(this);finalApi={};}
        }
        ~Session(){Detach();}
        static void Present(void* owner,void* texture) noexcept {
            auto& s=*static_cast<Session*>(owner);
            try{s.SubmitFinal(static_cast<ID3D11Texture2D*>(texture));}
            catch(...){s.swapChanged=true;}
        }
        void SubmitFinal(ID3D11Texture2D* texture){
            if(!texture || end || abort || swapChanged)return;
            if(!identified){
                texture->GetDesc(&swapDesc);
                texture->GetDevice(swapDevice.put());
                identified=true;
                return;
            }
            if(!ready || !origin)return;
            const auto stamp=MovieTime();
            ++windowFrames;
            if(stamp<origin || (settings.range && cuts.At(stamp).muted))return;
            const auto elapsed=Elapsed(stamp);
            const auto i=PresentIndex(elapsed);
            if(i<=lastSwapIndex || i>=FrameLimit())return;
            if(Full()){++skipped;return;}
            D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
            winrt::com_ptr<ID3D11Device> dev;texture->GetDevice(dev.put());
            if(dev.get()!=swapDevice.get() || d.Width!=swapDesc.Width || d.Height!=swapDesc.Height ||
               d.Format!=swapDesc.Format || d.SampleDesc.Count!=1){swapChanged=true;return;}
            const auto slot=write.load();
            frames[slot%slots].index=lastSwapIndex<0?0:i;
            // Borrow only until CopyResource has been submitted. Never pin a swap-chain buffer.
            gpu->Start(slot)->Copy(texture);
            lastSwapIndex=frames[slot%slots].index;
            lastSwapTime=elapsed;
            ++write;cv.notify_one();
        }
        bool PrepareFinal(){
            if(!finalApi.detach)return false;
            const auto until=GetTickCount64()+1200;
            while(!identified && !end && GetTickCount64()<until)Sleep(2);
            if(!identified){swapFallback="present_timeout";return false;}
            if(swapDesc.Width!=w || swapDesc.Height!=h || uint64_t(w)*outH!=uint64_t(h)*outW){
                swapFallback="shape";return false;
            }
            auto candidate=std::make_unique<MovieGpu>();
            if(settings.DirectCandidate() && candidate->OpenFinal(swapDevice,swapDesc,outW,outH,fps,actual=="hevc_nvenc",settings.bitrateMbps,settings.Quality(actual),settings.peakMbps)){
                gpuStatus="present_nvenc";
            }else{
                candidate=std::make_unique<MovieGpu>();
                if(!candidate->OpenRaw(swapDevice,swapDesc,outW,outH,true,false)){
                    swapFallback=candidate->error;return false;
                }
                gpuStatus="present_ffmpeg";
            }
            gpu=std::move(candidate);swapFallback="none";
            return true;
        }
        bool packed{},seeded{};
        MovieRenderEvents events;
        std::unique_ptr<MovieGpu> gpu;
        std::string gpuStatus="ineligible";
        bool announced{};
        MovieReadback::Buffers buffers;
        std::atomic<unsigned> converted{};
        int64_t harvestTime{},submitTime{},pipeTime{};
        unsigned harvestCalls{},pipeCalls{};
        MovieCuts cuts;
        std::atomic<int64_t> gatedAt{};
        bool paused{},closing{};
        int64_t cutoff{};
        int64_t Elapsed(int64_t stamp){
            return stamp-origin.load()-(settings.range?cuts.At(stamp).removed:0);
        }
        std::filesystem::path outputStem,file,raw,pcm;
        std::atomic<int64_t> origin{},end{};
        std::atomic<unsigned> write{},read{},encoded{},duplicates{};
        std::atomic<bool> ready{},hardware{},abort{};
        Frame frames[slots];
        std::condition_variable cv;
        std::mutex wait;
        std::future<std::string> job;
        // Only the game thread accesses the pending Present request.
        uint64_t token{},pending{};
        int64_t armed{},nextDue{};
        std::atomic<unsigned> skipped{};
        // Only the producer updates these counters. One stall may span several ticks.
        uint64_t fullSince{},maxQueueWaitMs{};
        unsigned queueYields{};
        bool Full() const { return write.load()-read.load()>=slots; }
        void* provider{};
        int64_t FrameLimit() const {
            if(track.exactFrames)return static_cast<int64_t>(track.exactFrames);
            // UI markers are in milliseconds. Count output instants strictly before the out point.
            auto ms=std::llround(settings.outPoint*1000.)-std::llround(settings.inPoint*1000.);
            return settings.range ? std::max<int64_t>(1,(ms*fps+999)/1000) : INT64_MAX;
        }
        int64_t Index(int64_t t){return (Elapsed(t)*fps+5000000)/10000000;}
        void Schedule(int64_t stamp){
            // Clean captures are timestamped at submission. Accept the first
            // render that rounds to the next distinct presentation index.
            const auto i=Index(stamp);
            const auto threshold=settings.clean ? ((2*i+1)*5000000+fps-1)/fps :
                (i+1)*10000000/fps-15000;
            nextDue=stamp+threshold-Elapsed(stamp);
        }
        // Streaming Matroska, V_UNCOMPRESSED I420 or RGBA, microsecond timestamps.
        // One keyframe per cluster. These bytes go only to FFmpeg stdin.
        bool Timestamp(Pipeline& pipe,size_t bytes,std::string& error)const{
            std::vector<uint8_t> b;
            auto be=[&](uint64_t n,int len){
                while(len)b.push_back(static_cast<uint8_t>(n>>(8*--len)));
            };
            auto start=[&](unsigned id,int len){
                be(id,len);b.push_back(0);return b.size()-1;
            };
            auto finish=[&](size_t at){b[at]=uint8_t(0x80|(b.size()-at-1));};
            if(!encoded){
                auto ebml=start(0x1a45dfa3,4);
                be(0x428288,3);be(0x6d6174726f736b61ULL,8); // DocType matroska
                be(0x42878104,4);be(0x42858102,4);finish(ebml);
                be(0x18538067,4);be(0x01ffffffffffffffULL,8);
                auto info=start(0x1549a966,4);
                be(0x2ad7b18203e8ULL,6); // TimestampScale = 1000 ns
                be(0x4d808147,4);be(0x57418147,4);finish(info);
                auto tracks=start(0x1654ae6b,4),track=start(0xae,1);
                be(0xd78101,3);be(0x73c58101,4);be(0x838101,3);
                be(0x23e38384,4);be(1000000000ULL/fps,4);
                constexpr std::string_view codec="V_UNCOMPRESSED";
                be(0x86,1);be(0x80|codec.size(),1);b.insert(b.end(),codec.begin(),codec.end());
                auto video=start(0xe0,1);
                be(0xb082,2);be(w,2);be(0xba82,2);be(h,2);
                be(0x2eb52484,4);be(packed?0x49343230:0x52474241,4);
                finish(video);finish(track);finish(tracks);
            }
            be(0x1f43b675,4);be(0x10000000ULL+bytes+19,4);
            be(0xe788,2);be((encoded.load()*1000000ULL+fps/2)/fps,8);
            be(0xa3,1);be(0x10000000ULL+bytes+4,4);be(0x81000080,4);
            return pipe.WriteFrame(b.data(),b.size(),error);
        }
        bool Direct()const{return gpu && !gpu->Raw();}
        bool Emit(Pipeline& pipe,const Frame& frame,std::string& error) {
            const auto began=MovieTime();
            if(gpu){
                if(gpu->Raw()){
                    const auto& pixels=gpu->Pixels();
                    if(!pipe.WriteFrame(pixels.data(),pixels.size(),error))return false;
                }else if(!gpu->Encode(encoded.load()))return false;
                pipeTime+=MovieTime()-began;++pipeCalls;++encoded;return true;
            }
            const auto& data=packed?frame.planes:frame.rgba;
            if(settings.clean && !Timestamp(pipe,data.size(),error))return false;
            if(!pipe.WriteFrame(data.data(),data.size(),error))return false;
            pipeTime+=MovieTime()-began;++pipeCalls;
            ++encoded;
            return true;
        }
        bool PadTo(Pipeline& pipe,const Frame& previous,int64_t count,std::string& error) {
            if(settings.clean && !gpu && encoded && count>encoded){
                duplicates+=unsigned(count-encoded.load());
                encoded=unsigned(count-1);
                return Emit(pipe,previous,error);
            }
            while(encoded<count && !abort) {
                if(!Emit(pipe,previous,error))return false;
                ++duplicates;
            }
            return !abort;
        }
        bool Mux(const std::wstring& exe) {
            auto output=file;output.replace_extension(L".joining"+settings.Ext());
            std::vector<std::wstring> args{L"-nostdin",L"-n",L"-v",L"error",L"-i",raw.wstring()};
            if(audio && settings.offline)args.insert(args.end(),{L"-i",pcm.wstring()});
            else if(audio)args.insert(args.end(),{L"-f",L"s16le",L"-ar",L"48000",L"-ac",L"2",L"-i",pcm.wstring()});
            args.insert(args.end(),{L"-c:v",L"copy"});
            if(audio && settings.offline)args.insert(args.end(),{L"-c:a",L"copy",L"-t",std::to_wstring(double(encoded)/fps)});
            else if(audio){
                args.insert(args.end(),{L"-af",L"apad",L"-t",std::to_wstring(double(encoded)/fps)});
                settings.AddAudio(args);
            }
            if(settings.format=="mp4" || settings.format=="mov")
                args.insert(args.end(),{L"-movflags",L"+faststart"});
            args.push_back(output.wstring());
            std::string out,err;DWORD code{};
            if(!Pipeline::RunProcessCapture(exe,args,180000,code,out,err,&abort) || code ||
               !MoveFileW(output.c_str(),file.c_str()))return false;
            std::error_code ec;
            std::filesystem::remove(raw,ec);if(audio)std::filesystem::remove(pcm,ec);
            return true;
        }
        std::string Run(){
            struct Drain {Session* s;~Drain(){s->Detach();}} drain{this};
            const bool motionMusic=audio && settings.offline && track.exactFrames;
            if(motionMusic && !track.LoadWave(fps))return "Motion 的离线音轨格式或采样长度不符，未开始导出。";
            auto probe=Pipeline::Probe(ffmpeg,false);
            if(!probe.available)return "无法启动 FFmpeg，请检查 GakuStage/Tools/FFmpeg/ffmpeg.exe 或 Recorder.json 中指定的路径。";
            if(end)return "已取消准备。";
            if(!settings.Compatible())return "不支持的编码组合。";
            actual=settings.encoder;
            if(actual=="auto")actual="h264_nvenc";
            auto verify=[&](const char* name){
                if(end || abort)return false;
                std::vector<std::wstring> args{L"-nostdin",L"-v",L"error",L"-f",L"lavfi",L"-i",
                    L"color=black:s="+std::to_wstring(outW)+L"x"+std::to_wstring(outH)+L":r="+std::to_wstring(fps)};
                if(audio)args.insert(args.end(),{L"-f",L"lavfi",L"-i",L"anullsrc=r=48000:cl=stereo"});
                args.insert(args.end(),{L"-frames:v",L"1",L"-t",L"0.05",L"-threads",L"4"});
                Pipeline::AppendVideoEncoderArgs(args,name,"yuv420p",settings.Quality(name),settings.bitrateMbps,settings.offline,settings.peakMbps,settings.nvencP7);
                if(audio)settings.AddAudio(args);
                args.insert(args.end(),{L"-f",L"null",L"-"});
                std::string output,error;DWORD code=1;
                return Pipeline::RunProcessCapture(probe.ffmpegPath,args,12000,code,output,error,&abort) && !code;
            };
            StageWindowCapture output;
            if(settings.window && !PrepareFinal()){
                Detach();
                if(end)return "已取消准备。";
                try{output.Start(window,w,h,fps);captureInterval=output.intervalTicks;}
                catch(...){return "无法启动 Windows 游戏窗口捕获，请检查窗口和系统捕获支持。";}
                if(settings.DirectCandidate() && output.gpuCrop && uint64_t(w)*outH==uint64_t(h)*outW){
                    auto candidate=std::make_unique<MovieGpu>();
                    if(candidate->Open(output.gpuCrop.get(),outW,outH,fps,actual=="hevc_nvenc",settings.Quality(actual),true,settings.bitrateMbps,false,false,settings.peakMbps)){
                        gpu=std::move(candidate);gpuStatus="window_nvenc_async";
                    }else gpuStatus=candidate->error;
                }
            }
            if(events.source){
                auto deadline=GetTickCount64()+850;
                while(!end && !events.observed->load() && GetTickCount64()<deadline)Sleep(2);
                if(!end && events.observed->load()){
                    auto candidate=std::make_unique<MovieGpu>();
                    if(settings.DirectCandidate() && candidate->Open(events.source.get(),w,h,fps,actual=="hevc_nvenc",settings.Quality(actual),false,settings.bitrateMbps,fitClean,settings.offline,settings.peakMbps,settings.nvencP7,settings.lightSharpen)){
                        gpu=std::move(candidate);gpuStatus="d3d11_nvenc";
                    }else{
                        candidate=std::make_unique<MovieGpu>();
                        if(candidate->OpenRaw(events.source.get(),w,h,fitClean,settings.lightSharpen)){
                            gpu=std::move(candidate);gpuStatus="d3d11_ffmpeg";
                        }else gpuStatus=candidate->error;
                    }
                }else gpuStatus="event_unavailable";
            }
            if((settings.Overlay() || settings.offline) && !gpu)
                return "无法准备 D3D11 画面传输，未启动音轨。原因 "+gpuStatus;
            if(!Direct()){
                actual=settings.SelectPipeCodec(verify);
                if(end || abort)return "已取消准备。";
                if(actual.empty() && settings.ExplicitNvenc())return "所选码率模式需要可用的 NVIDIA NVENC 编码器。";
                if(actual.empty())return settings.encoder=="auto" ?
                    "没有可用的编码器，请检查 FFmpeg 是否包含 libx264 或 libx265。" :
                    "所选编码器 "+settings.encoder+" 不可用，请检查 FFmpeg、驱动和分辨率，或选择自动。";
            }
            // Auto may select a different codec during the FFmpeg probe.
            if(!outputStem.empty()){
                file=outputStem.parent_path()/settings.OutputName(outputStem.filename().wstring(),actual);
                raw=file;raw.replace_extension(L".video"+settings.Ext());
                pcm=file;pcm.replace_extension(settings.offline?L".offline.m4a":L".s16le");
            }
            hardware=actual!="libx264" && actual!="libx265";
            std::filesystem::create_directories(file.parent_path());
            if(std::filesystem::space(file.parent_path()).available<256ull*1024*1024)return "磁盘剩余空间不足 256 MB。";
            if(std::filesystem::exists(file) || std::filesystem::exists(raw) || std::filesystem::exists(pcm))
                return "目标文件已存在，请重试。";
            // Prepare native music before the Live clock starts or the encoder inherits handles.
            const bool nativeMusic=audio && settings.offline && !track.hz && !motionMusic;
            struct PendingMusic {
                std::filesystem::path path;
                ~PendingMusic(){if(!path.empty()){std::error_code ec;std::filesystem::remove(path,ec);}}
            } pendingMusic;
            if(nativeMusic){
                auto base=plugins/L"GakuStage";
                for(auto rel:{L"NativeAudio.json",L"Prepare/python.exe",L"Prepare/stage_offline_audio.py",
                              L"Prepare/stage_timeline_delta.py",L"Prepare/libzstd.dll",L"Tools/AudioDecoder/9650d164.bin"})
                    if(!std::filesystem::is_regular_file(base/rel))
                        return "离线原声组件缺失，请重新安装完整的 Stage 精简包，或手动选择静音。";
                pendingMusic.path=pcm;
                if(!BakeAudio(probe.ffmpegPath))
                    return end || abort ? "已取消准备。" : "当前版本的原声准备失败，请检查歌曲缓存、离线原声组件和编码设置。";
                if(end || abort)return "已取消准备。";
            }
            if(!gpu)for(auto& frame:frames)frame.rgba.resize(size_t(w)*h*4);
            if(settings.clean && !gpu)for(auto& buffer:buffers)buffer.resize(size_t(w)*h*4);
            packed=!gpu && settings.clean && MovieColor::Supported(w,h);
            Frame previous;
            std::jthread converter;
            if(packed){
                for(auto& frame:frames)frame.planes.resize(size_t(w)*h*3/2);
                previous.planes.resize(size_t(w)*h*3/2);
                // read <= converted <= write. Each slot is exclusively owned
                // until the corresponding counter publishes it to the next step.
                converter=std::jthread([this](std::stop_token stop){
                    while(!stop.stop_requested()){
                        const unsigned i=converted.load();
                        if(i==write){
                            std::unique_lock lock(wait);
                            cv.wait_for(lock,std::chrono::milliseconds(2),[&]{return i!=write || stop.stop_requested();});
                            continue;
                        }
                        auto& f=frames[i%slots];
                        MovieColor::Pack(f.rgba.data(),f.planes.data(),w,h);
                        ++converted;converted.notify_one();
                    }
                });
            }else if(!gpu)previous.rgba.resize(size_t(w)*h*4);
            MovieAudio sound;
            if(audio && !settings.offline && !sound.Start(pcm,origin,&end,settings.range?&cuts:nullptr))return "无法启动游戏进程内录，请检查 Windows 音频支持，或选择静音录制。";
            Pipeline pipe;
            VideoExporter::CapturePipeOptions opt;
            // GPU transforms already produce top-down RGBA at the requested output size.
            opt.bgra=settings.window && !gpu;opt.timestampedRgba=settings.clean && !gpu;opt.encodedInput=Direct();
            opt.width=gpu?outW:w;opt.height=gpu?outH:h;opt.fpsNum=fps;opt.tempVideoPath=raw;
            if(!gpu && (w!=outW || h!=outH)){opt.outputWidth=outW;opt.outputHeight=outH;}
            opt.nvencP7=settings.nvencP7;opt.offlineNvenc=settings.offline;opt.requestedCodec=actual;opt.bitrateMbps=settings.bitrateMbps;
            opt.crf=settings.Quality(actual);opt.peakMbps=settings.peakMbps;
            std::string codec,error;
            if(end)return "已取消准备。";
            if(!pipe.StartCapturePipe(opt,probe,codec,error) || codec!=actual)return "无法启动 FFmpeg 编码管道。";
            // Start only after the video child has inherited its pipes. Otherwise
            // the audio worker's stdout can remain open until video EOF.
            std::future<bool> music;

            // Drain before closing the pipe on every return, including cancellation.
            std::string packetError;
            struct OutputGuard {
                MovieGpu* gpu;
                ~OutputGuard(){if(gpu)gpu->Finish();}
            } outputGuard{Direct()?gpu.get():nullptr};
            if(Direct())gpu->StartOutput([&](const void* data,size_t size){
                return pipe.WriteFrame(data,size,packetError);
            });
            std::atomic<bool> captureFailed{};
            std::jthread capture;
            if(settings.window && !finalApi.detach){
                capture=std::jthread([&](std::stop_token stop){
                    try{
                        winrt::init_apartment(winrt::apartment_type::multi_threaded);
                        struct Apartment{~Apartment(){winrt::uninit_apartment();}} apartment;
                        int64_t lastIndex=-1;
                        while(!stop.stop_requested() && !end && !abort){
                            if(!origin){
                                std::unique_lock lock(wait);
                                cv.wait_for(lock,std::chrono::milliseconds(10),[&]{return origin.load() || end.load();});
                                continue;
                            }
                            uint8_t accepted{};
                            const auto slot=write.load()%slots;
                            auto& dst=frames[slot];
                            bool received=false;
                            if(!output.Read(w,h,[&](int64_t stamp)->uint8_t*{
                                received=true;++windowFrames;
                                if(stamp<origin || (settings.range && cuts.At(stamp).muted))return nullptr;
                                const auto i=Index(stamp);
                                if(i<=lastIndex || i>=FrameLimit())return nullptr;
                                if(Full()){++skipped;return nullptr;}
                                dst.index=lastIndex<0?0:i;
                                lastIndex=i;
                                return gpu?&accepted:dst.rgba.data();
                            },bool(gpu))){
                                if(!received)Sleep(1);
                                continue;
                            }
                            if(end || stop.stop_requested())break;
                            if(gpu)gpu->Start(write.load())->Copy();
                            ++write;cv.notify_one();
                        }
                    }catch(...){captureFailed=true;cv.notify_one();}
                });
            }
            ready=true;
            auto last=MovieTime();
            auto spaceCheck=last;
            std::string issue;
            while(!abort) {
                if(MovieTime()-spaceCheck>=10000000){
                    spaceCheck=MovieTime();
                    if(std::filesystem::space(file.parent_path()).available<128ull*1024*1024){
                        issue="磁盘空间不足，已停止采集。";break;
                    }
                }
                if(swapChanged){issue="游戏最终画面尺寸或设备变化，已停止录制。";break;}
                if(end)Detach();
                if(captureFailed){issue="游戏窗口尺寸变化或捕获中断，已停止录制。";break;}
                if(end && capture.joinable())capture.join();
                if(read==write) {
                    if(end){Detach();if(capture.joinable())capture.join();if(read==write)break;else continue;}
                    if(sound.failed){issue="音频中断，录制已停止。";break;}
                    if(MovieTime()-std::max(last,gatedAt.load())>40000000){issue="长时间未收到游戏画面，已停止。";break;}
                    std::unique_lock lock(wait);
                    if(settings.window && !origin)
                        cv.wait_for(lock,std::chrono::milliseconds(20),[&]{return origin.load() || end.load();});
                    else cv.wait_for(lock,std::chrono::milliseconds(settings.window?2:20),[&]{return read!=write || end.load();});
                    continue;
                }
                if(packed)converted.wait(read.load());
                auto& next=frames[read%slots];
                if(track.exactFrames && next.index!=encoded.load())return "Motion 离线画面序号中断。";
                last=MovieTime();
                if(next.index>encoded+fps*3){issue="游戏输出间隔超过 3 秒，已保留此前内容。";break;}
                if(gpu){
                    // Reuse the last GPU surface for missing CFR samples before replacing it.
                    if(encoded && next.index<FrameLimit() && !PadTo(pipe,previous,next.index,error))
                        return "GPU 补帧失败。"+gpu->error;
                    if(settings.Overlay() && !gpu->SetOverlay(next.overlay))return "歌词或黑边合成失败。"+gpu->error;
                    if(!gpu->Receive(read.load())){
                        if(!settings.offline && gpu->error=="transfer_busy"){++read;continue;}
                        return "GPU 纹理交接失败。"+gpu->error;
                    }
                }
                if(next.index>=encoded && next.index<FrameLimit()) {
                    if(settings.clean && !gpu && next.index>encoded){
                        duplicates+=unsigned(next.index-encoded.load());
                        if(!encoded && !Emit(pipe,next,error))return "首帧写入失败。";
                        encoded=unsigned(next.index);
                    }
                    if(!PadTo(pipe,previous,next.index,error) || !Emit(pipe,next,error))
                        return std::string("视频写入失败，请检查编码器与磁盘空间。")+(gpu?gpu->error:"");
                    if(packed)previous.planes.swap(next.planes);else previous.rgba.swap(next.rgba);
                }
                ++read;
                if(audio && settings.offline && !nativeMusic && !motionMusic && encoded && !music.valid())
                    music=std::async(std::launch::async,[this,exe=probe.ffmpegPath]{return BakeAudio(exe);});
            }
            if(settings.range && end && !origin){
                if(gpu)gpu->Finish();
                sound.End();pipe.FinishCapturePipe(true,error);
                std::error_code ec;
                std::filesystem::remove(raw,ec);
                if(audio && !motionMusic)std::filesystem::remove(pcm,ec);
                return {};
            }
            if(!encoded && !issue.empty())return issue;
            if(abort || !encoded)return "未取得有效画面，未生成成片。";
            if(!issue.empty() && !end)end=MovieTime();
            if(end && issue.empty()){
                auto total=settings.offline ? int64_t(encoded.load()) : std::min(Index(end),FrameLimit());
                if(!settings.offline && settings.range && closing && FrameLimit()-total<=std::max(2u,fps/10))
                    total=FrameLimit();
                if(total>encoded+fps*3)issue="画面中断，已保留此前内容。";
                else if(!PadTo(pipe,previous,total,error))return "视频收尾失败。";
            }
            if(audio && !settings.offline){Sleep(65);sound.End();}
            if(Direct() && !gpu->Finish())return "NVENC 异步输出未完成。"+gpu->error+packetError;
            if(!pipe.FinishCapturePipe(false,error))return "FFmpeg 未正常结束，请检查磁盘或编码器。";
            if(audio){
                if(settings.offline){
                    // Trim the rendered PCM to the actual frame count, including
                    // a user stop. Never use elapsed wall time for this audio.
                    if(motionMusic && !BakeAudio(probe.ffmpegPath,encoded.load()))return "Motion 音轨编码失败，已保留无声视频。";
                    if(!nativeMusic && !motionMusic && (!music.valid() || !music.get()))return "未能生成当前 Live 的音轨，已保留无声视频。请检查音源、游戏缓存和编码设置。";
                }else if(!sound.hasData || sound.failed)return "未取得完整的游戏音频，已保留无声视频。";
                pendingMusic.path.clear(); // Preserve both files on mux failure.
                if(!Mux(probe.ffmpegPath))return "音画合并失败，已保留视频与音轨。";
            }else if(!MoveFileW(raw.c_str(),file.c_str()))return "无法命名成片，已保留临时视频。";
            return issue;
        }
    };
    std::unique_ptr<Session> session;
    MovieSettings settings;
    MovieReadback reader;
    UnityIl2CppBridge* bridge{};
    void ClearReadback() {
        if(bridge)reader.Release(*bridge);
        bridge=nullptr;
    }
    std::string stage,reason,lastFault,lastGpuStatus,selectedVocal;
    unsigned faults{};
    bool renderHook{},armedClean{};
    int64_t lastRender{};
    unsigned renderSubmits{},tickSubmits{},lastEncoded{},lastRepeats{},lastSkipped{};
    int64_t missingSince{};
    GakuLogService* captureLog{};
    void Report(const std::string& event,bool warning){
        if(!captureLog || !captureLog->write)return;
        auto line="[GakuStage] movie "+event+" stage="+stage+" faults="+std::to_string(faults)+
            " lastFault="+lastFault+" renderSubmits="+std::to_string(renderSubmits)+" tickSubmits="+std::to_string(tickSubmits);
        captureLog->write(captureLog->context,warning?GAKU_LOG_WARNING:GAKU_LOG_INFO,line.c_str());
    }
    void Fault(Session& s,const char* fault){
        ++faults;++s.skipped;lastFault=fault;
        if(faults<=4 || faults%120==0)Report("async frame="+std::to_string(s.encoded.load()),true);
    }
    std::filesystem::path folder,lastFile,pluginRoot;
    bool requested{},withAudio{};
    float position{};
    bool running{},passed{},finished{};
    bool syncPlay{},playSent{},playConfirmed{};
    int64_t syncSince{};
    bool Gate(Session& s,int64_t now){
        if(syncPlay && !playConfirmed){
            s.gatedAt=now;
            if(!syncSince)syncSince=now;
            if(now-syncSince>100000000){reason="等待演出播放超时，已取消录制。";Stop(s,now);}
            return false;
        }
        if(!settings.range)return true;
        if(!s.origin){
            if(passed || finished || position>=settings.outPoint){
                reason="已错过入点，请定位到入点之前，等待准备完成再播放。";
                Stop(s,now);return false;
            }
            if(!running || position+.00051f<settings.inPoint){s.gatedAt=now;return false;}
            return true;
        }
        if(!s.closing && (finished || position>=settings.outPoint)){
            s.closing=true;s.cutoff=now;
        }
        if(!running || s.closing){
            s.gatedAt=now;
            if(!s.paused){s.cuts.Hold(true,now);s.paused=true;}
            if(s.closing && ((!s.pending && !reader.Pending()) || now-s.cutoff>2500000))
                Stop(s,s.cutoff);
            return false;
        }
        if(s.paused){
            s.cuts.Hold(false,now);s.paused=false;s.nextDue=now;
        }
        return true;
    }
    unsigned rate{30};
    int64_t requestedAt{};
    static void Stop(Session& s,int64_t when){
        if(!s.end)s.end=when;
        s.cv.notify_one();
    }
    bool AwaitOfflineSlot(Session& s){
        if(s.end || s.abort)return false;
        if(s.Full()){
            // Motion hands us a borrowed frame which cannot be retried next tick.
            // Stage owns its clock: OfflineTime() only advances after ++write.
            const bool motion=s.track.exactFrames!=0;
            const auto start=GetTickCount64();
            const auto budget=motion?10000u:(s.fullSince?50u:500u);
            if(!s.fullSince)s.fullSince=start;
            while(s.Full() && !s.end && !s.abort){
                if(s.job.wait_for(std::chrono::milliseconds(1))==std::future_status::ready){
                    FailOffline("离线编码已中断。");return false;
                }
                if(GetTickCount64()-start>=budget)break;
            }
        }
        if(s.end || s.abort)return false;
        if(s.fullSince){
            const auto elapsed=GetTickCount64()-s.fullSince;
            s.maxQueueWaitMs=std::max<uint64_t>(s.maxQueueWaitMs,elapsed);
            if(s.Full()){
                if(s.track.exactFrames){FailOffline("离线编码队列超时。");return false;}
                // Release the stage lock for stop/status requests. Keep this frame
                // pending without submitting, skipping or advancing the timeline.
                s.gatedAt=MovieTime();
                if(!s.queueYields++)Report("offline queue full, holding frame="+std::to_string(s.write.load()),false);
                return false;
            }
            s.fullSince=0;
        }
        return true;
    }
    void CancelPending(const GakuHostApi& host,Session& s){
        Service service{};
        if(s.pending && capture(host,service) && service.context==s.provider) service.cancelPresentCapture(service.context);
        s.pending=0;
    }
    void Finish(const GakuHostApi& host){
        if(!session || session->job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        auto& s=*session;
        CancelPending(host,s);
        try{
            auto problem=s.job.get();
            if(!problem.empty())reason=reason.empty()?problem:reason+" "+problem;
            std::error_code ec;
            if(std::filesystem::exists(s.file,ec))lastFile=s.file;
            else if(s.encoded && std::filesystem::exists(s.raw,ec))lastFile=s.raw;
        } catch(...) {reason="录制失败，请检查保存目录和编码资源。";}
        lastGpuStatus=s.gpuStatus;lastEncoded=s.encoded;lastRepeats=s.duplicates;lastSkipped=s.skipped;
        Report("finish frames="+std::to_string(s.encoded.load())+" repeats="+std::to_string(s.duplicates.load())+
            " input="+std::to_string(s.sourceW)+"x"+std::to_string(s.sourceH)+
            " range="+std::to_string(s.settings.range)+" windowFrames="+std::to_string(s.windowFrames)+
            " swapFallback="+s.swapFallback+" captureInterval100ns="+std::to_string(s.captureInterval)+
            " rateControl="+s.settings.rateControl+" peakMbps="+std::to_string(s.settings.peakMbps)+" customCq="+std::to_string(s.settings.customCq)+
            " bitrateMbps="+std::to_string(s.settings.bitrateMbps)+" audioCodec="+(s.audio?s.settings.audioCodec:"mute")+" audioKbps="+std::to_string(s.audio&&s.settings.audioCodec=="aac"?s.settings.audioKbps:0)+
            (s.settings.lightSharpen?" lightSharpen=5x5@0.22":"")+" gpu="+s.gpuStatus+(s.settings.offline && (s.actual=="hevc_nvenc" || s.actual=="h264_nvenc") ?
                std::string(s.settings.nvencP7?" nvencPreset=P7":" nvencPreset=P3")+" nvencMultipass=fullres requestedLookahead="+std::to_string(s.Direct()?s.gpu->lookahead:(s.settings.nvencP7?31:16)) : "")+" readback="+(s.Direct()?"none":std::to_string(s.gpu?s.outW:s.w)+"x"+std::to_string(s.gpu?s.outH:s.h))+
            " output="+std::to_string(s.outW)+"x"+std::to_string(s.outH)+
            " pipe="+(s.Direct()?"bitstream":s.packed?"i420":s.settings.window && !s.gpu?"bgra":"rgba")+
            " harvestMs="+std::to_string(s.harvestTime/1.e4/std::max(1u,s.harvestCalls))+
            " submitMs="+std::to_string(s.submitTime/1.e4/std::max(1u,renderSubmits+tickSubmits))+
            " nvAsyncPeak="+std::to_string(s.gpu?s.gpu->peakPending:0)+
            " queueYields="+std::to_string(s.queueYields)+" maxQueueWaitMs="+std::to_string(s.maxQueueWaitMs)+
            " pipeMs="+std::to_string(s.pipeTime/1.e4/std::max(1u,s.pipeCalls))+
            " skipped="+std::to_string(s.skipped)+" reason="+(reason.empty()?"completed":reason)+
            " file="+VideoExporter::util::WideToUtf8(lastFile.wstring()),!reason.empty());
        ClearReadback();
        session.reset();
    }
    static void Size(Session& s){
        s.settings.Dimensions(s.w,s.h,s.outW,s.outH);
    }
    void Begin(const GakuHostApi& host,Service& api,UnityIl2CppBridge* il,void* rt) {
        GakuScreenshotCapabilitiesV1 caps{};
        caps.structSize=sizeof(caps);caps.abiVersion=GAKU_SCREENSHOT_VERSION;
        requested=false;
        HWND window{};
        if(settings.window){
            StageWindowCapture::PhysicalPixels physical;
            window=camera_input::FindOwnUnityWindow();
            RECT client{};
            if(!window || IsIconic(window) || !GetClientRect(window,&client)){
                reason="请先恢复游戏窗口。";return;
            }
            caps.windowWidth=client.right;caps.windowHeight=client.bottom;
        }else if(settings.clean){
            if(!il || !reader.Dimensions(*il,rt,caps.windowWidth,caps.windowHeight)){
                reason="当前机位没有可读取的演出纹理，请切换到原演出镜头。";return;
            }
        }else if(api.getCapabilities(api.context,&caps)!=GAKU_OK || !caps.runtimeReady){
            reason="游戏画面服务未就绪。";return;
        }
        if(
           caps.windowWidth<64 || caps.windowHeight<64 || caps.windowWidth>4096 || caps.windowHeight>4096 ||
           uint64_t(caps.windowWidth)*caps.windowHeight>4096ULL*2160){
            reason="请恢复游戏窗口，录制输入上限为 4096 × 2160 像素。";return;
        }
        if(settings.clean && !settings.window){
            bridge=il;
            if(!reader.Prepare(*il)){
                reason="当前环境不支持异步 GPU 读回或接口不可用，未开始录像。";
                lastFault="async_unavailable";Report("start failed",true);ClearReadback();return;
            }
            Report("async ready",false);
        }
        auto item=std::make_unique<Session>();auto& s=*item;
        s.window=window;s.w=caps.windowWidth;s.h=caps.windowHeight;s.provider=api.context;
        s.settings=settings;Size(s);s.fps=rate;s.audio=withAudio;
        s.sourceW=s.w;s.sourceH=s.h;
        const bool unityScale=MovieReadback::CanScale(s.w,s.h,s.outW,s.outH) || (s.w==s.outW && s.h==s.outH);
        s.fitClean=settings.Overlay() || (settings.offline && !unityScale);
        if(settings.clean && il && (unityScale || s.fitClean)){
            // Keep the staging texture undistorted. The encoder shader fits it to the output.
            if(reader.PrepareScale(*il,rt,s.w,s.h,s.fitClean?s.w:s.outW,s.fitClean?s.h:s.outH)){
                s.w=s.outW;s.h=s.outH;
                if(!s.events.Connect(*il,reader.OutputTexture(*il)))s.gpuStatus="native_texture_or_event_unavailable";
                Report((s.fitClean?"GPU fit active ":"GPU scale active ")+std::to_string(s.sourceW)+"x"+std::to_string(s.sourceH)+
                       " -> "+std::to_string(s.w)+"x"+std::to_string(s.h),false);
            }else Report("GPU scale unavailable, full async input",true);
        }
        s.token=0x5649000000000000ULL | (uint64_t(MovieTime())&0x0000ffffffffffffULL);
        SYSTEMTIME t{}; GetLocalTime(&t);
        wchar_t name[128]{};
        swprintf_s(name,L"%s-%04u%02u%02u-%02u%02u%02u-%03u-%ufps",
            filePrefix,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,s.fps);
        s.outputStem=folder/name;
        s.plugins=pluginRoot;
        if(settings.offline){s.liveId=stage;s.vocal=selectedVocal;s.track=std::exchange(pendingTrack,OfflineTrack{});}
        if(settings.window && !StagePresent::Instance().Connect(host,window,&s,&Session::Present,s.finalApi))
            s.swapFallback="present_unavailable";
        s.job=std::async(std::launch::async,[&s]{
            GakuMotion::jsonlite::Value data;std::string error;
            const auto cfg=StageConfigDirectory(s.plugins)/L"Recorder.json";
            if(GakuMotion::jsonlite::ParseFile(VideoExporter::util::WideToUtf8(cfg.wstring()),data,error))
                s.ffmpeg=data.StringPath("ffmpegPathOverride","");
            s.ffmpeg=StageFfmpegPath(s.plugins,s.ffmpeg);
            return s.Run();
        });
        session=std::move(item);
    }
    void CleanTick(Session& s,UnityIl2CppBridge& il,NativePerformance* perf,int64_t now,bool take,
                   void* borrowedTarget=nullptr){
        if(s.gpu){
            if(!take || now<s.nextDue)return;
            if(s.Full()){++s.skipped;return;}
            const auto stamp=MovieTime();
            if(!reader.UpdateOutput(il,perf?perf->PhotoTarget(il):borrowedTarget)){
                if(!missingSince)missingSince=stamp;
                if(stamp-missingSince>=10000000){reason="GPU 录制源纹理持续不可用。";Stop(s,stamp);}
                return;
            }
            missingSince=0;
            unsigned slot=s.write.load()%slots;
            // Sample the current stage at submission, including EndCameraRendering.
            if(s.settings.Overlay()){
                if(!readOverlay){reason="无法获取当前舞台叠加设置。";Stop(s,stamp);return;}
                s.frames[slot].overlay=readOverlay(s.settings);
            }
            auto transfer=s.gpu->Start(slot);
            if(!s.events.Post(il,slot,[transfer]{transfer->Copy();})){
                reason="无法提交 GPU 纹理传输。";Stop(s,stamp);return;
            }
            if(!s.origin)s.origin=stamp;

            s.frames[slot].index=s.settings.offline ? int64_t(s.write.load()) : s.Index(stamp);
            ++s.write;s.cv.notify_one();
            s.submitTime+=MovieTime()-stamp;
            if(renderHook && lastRender==now)++renderSubmits;else ++tickSubmits;
            if(!s.settings.offline)s.Schedule(stamp);
            return;
        }
        auto began=MovieTime();
        if(!s.seeded){reader.Seed(s.buffers);s.seeded=true;}
        reader.Harvest(il,s.w,s.h,now);
        s.harvestTime+=MovieTime()-began;++s.harvestCalls;
        while(!s.Full()){
            int64_t stamp{};const char* fault{};
            auto& slot=s.frames[s.write%slots];
            int state=reader.Drain(il,slot.rgba,stamp,fault);
            if(!state)break;
            if(state<0){Fault(s,fault);continue;}
            slot.index=s.Index(stamp);
            ++s.write;s.cv.notify_all();
        }
        if(!take || now<s.nextDue)return;
        if(reader.Full()){++s.skipped;return;}
        auto* rt=perf?perf->PhotoTarget(il):borrowedTarget;
        const auto stamp=MovieTime();
        if(!reader.Submit(il,rt,s.w,s.h,stamp)){
            unsigned w{},h{};
            const bool valid=MovieReadback::Dimensions(il,rt,w,h);
            if(valid && w==s.sourceW && h==s.sourceH && reader.Async()){
                Fault(s,"submit_failed");return;
            }
            if(!missingSince){
                missingSince=now;
                lastFault=!valid?"target_missing":w!=s.sourceW || h!=s.sourceH?"size_changed":"submit_failed";
                Report("retry target="+std::to_string(w)+"x"+std::to_string(h),true);
            }
            if(now-missingSince>=10000000){
                reason="净画面连续一秒不可用，已停止录制。";Stop(s,now);
            }
            return;
        }
        s.submitTime+=MovieTime()-stamp;
        missingSince=0;
        if(!s.origin)s.origin=stamp;
        if(renderHook && lastRender==now)++renderSubmits;else ++tickSubmits;
        s.Schedule(stamp);
        if(MovieTime()-now>10000000/s.fps)++s.slowReads;
    }
public:
    bool OfflineBusy()const{return settings.offline&&Busy();}
    bool Offline()const{return settings.offline && session && session->ready && !session->end;}
    bool HoldingOfflineFrame()const{return Offline() && session->fullSince && !session->track.exactFrames;}
    void SetOverlayReader(MovieOverlay (*readerFn)(const MovieSettings&)){readOverlay=readerFn;}
    unsigned OfflineRate()const{return session->fps;}
    float OfflineTime()const{return float(settings.inPoint+double(session->write.load())/session->fps);}
    float OfflineScale()const{return settings.fast ? std::clamp(float(session->outW)/session->sourceW,.5f,1.f):1.f;}
    const std::string& Vocal()const{return selectedVocal;}
    void FailOffline(const char* error){
        reason=error;
        if(session)Stop(*session,MovieTime());
    }
    // Panel size probes can replay stop. Only the first request for this
    // stage may pause playback, never a retry while the file is being muxed.
    bool CanStopFor(const std::string& current)const{
        return stage==current && (requested || (session && !session->end && !session->closing));
    }
    bool WantsRender()const{return Busy() && !settings.offline && settings.clean && !settings.window;}
    void SetRenderHook(bool connected){renderHook=connected;}
    void AfterRender(UnityIl2CppBridge& il,NativePerformance& perf,void* camera){
        if(!armedClean || !session || !session->ready || session->end || !camera ||
           !il.OnRuntimeThread() || perf.RenderCamera(il)!=camera)return;
        lastRender=MovieTime();
        try{CleanTick(*session,il,&perf,lastRender,true);}
        catch(...){reason="渲染后异步采集异常。";Stop(*session,lastRender);}
    }
    // One request per session. Only the stage owns transport and time progression.
    bool TakePlayRequest(){
        if(!syncPlay || playSent || !session || !session->ready || session->end ||
           session->job.wait_for(std::chrono::seconds(0))==std::future_status::ready)return false;
        playSent=true;
        return true;
    }
    void CancelPlayRequest(){
        reason="舞台当前无法播放，已取消同步录制。";
        if(session)Stop(*session,MovieTime());
    }
    void Observe(float time,bool playing,bool atEnd=false){
        if(!Busy())return;
        if(syncPlay && playSent && playing)playConfirmed=true;
        if(!settings.range)return;
        position=time;running=playing;finished|=atEnd;
        if(time>settings.inPoint+.00051f && (!session || !session->ready))passed=true;
    }
    void Interrupt(bool seek=false){
        if(!Busy() || !settings.range)return;
        reason=seek?"时间轴发生跳转，区间录制已结束。":"舞台已切换，区间录制已结束。";
        requested=false;
        if(session)Stop(*session,MovieTime());
    }
    bool Busy()const{return requested || bool(session);}
    const char* Phase() const {
        auto* s=session.get();
        return !Busy()?"idle":!s?"preparing":(s->end || s->closing)?"finishing":
            s->paused?"paused":s->origin?"recording":playSent && !playConfirmed?"starting":s->ready && settings.range?"waiting":"preparing";
    }
    void Tick(const GakuHostApi& host,const std::string& current,bool loaded,
              UnityIl2CppBridge* il=nullptr,NativePerformance* perf=nullptr,GakuLogService* logger=nullptr,
              void* borrowedTarget=nullptr) {
        armedClean=false;captureLog=logger;
        if(!Busy())return;
        Finish(host);
        if(!Busy())return;
        const auto now=MovieTime();
        if(!loaded || current!=stage){
            if(settings.range)reason="舞台已切换，区间录制已结束。";
            requested=false;
            if(session){CancelPending(host,*session);Stop(*session,now);}
            return;
        }
        if(session && session->end){CancelPending(host,*session);ClearReadback();return;}
        if(session && !session->ready)return;
        Service api{};
        if(!settings.window && !settings.clean && (!capture(host,api) || (session && api.context!=session->provider))){
            reason="游戏画面服务不可用。";
            requested=false;if(session){session->pending=0;Stop(*session,now);}return;
        }
        if(requested){
            if(now-requestedAt>40000000){requested=false;reason="开始录制超时。";return;}
            try{Begin(host,api,il,settings.clean && il && perf ? perf->PhotoTarget(*il):borrowedTarget);}catch(...){ClearReadback();requested=false;reason="创建录制任务失败。";}return;
        }
        auto& s=*session;

        if(!s.announced && (settings.clean || settings.window)){
            s.announced=true;
            Report("transport="+s.gpuStatus+" codec="+s.actual+" size="+std::to_string(s.w)+"x"+std::to_string(s.h),false);
        }
        if(settings.offline){
            // The previous Unity frame has finished rendering. Queue its texture before
            // advancing the native Live. Never seek, pad or skip to recover throughput.
            if(!s.gpu || !il || (!perf && !borrowedTarget)){FailOffline("离线导出需要 D3D11 画面传输。");return;}
            if(!Gate(s,now)){
                if(playConfirmed && !running)FailOffline("演出已中断。");
                return;
            }
            const auto index=s.write.load();
            if(std::abs(position-OfflineTime())>.00051f){FailOffline("离线时间轴偏移。");return;}
            if(!AwaitOfflineSlot(s))return;
            try{CleanTick(s,*il,perf,now,true,borrowedTarget);}
            catch(...){FailOffline("离线纹理读取异常。");return;}
            if(s.write==index && !s.end)FailOffline("离线帧未能提交。");
            else if(s.write>=s.FrameLimit())Stop(s,MovieTime());
            return;
        }
        const bool take=Gate(s,now);
        if(settings.window){
            if(take && !s.end && !s.origin){s.origin=now;s.cv.notify_one();}
            return;
        }
        if(s.end || (!take && !reader.Pending() && !s.pending))return;
        if(settings.clean){
            if(!il || (!perf && !borrowedTarget)){reason="净画面服务不可用。";Stop(s,now);return;}
            bridge=il;
            armedClean=take;
            if(!lastRender)lastRender=now;
            // A pipeline without EndCameraRendering still uses asynchronous requests.
            const bool tickSubmit=take && (!renderHook || now-lastRender>1000000);
            try { CleanTick(s,*il,perf,now,tickSubmit,borrowedTarget); }
            catch(...) { reason="净画面读取异常。";Stop(s,now); }
            return;
        }
        if(s.pending){
            auto& slot=s.frames[s.write%slots];
            uint64_t got{}; GakuScreenshotFrameInfoV1 info{}; char msg[256]{};
            auto rc=api.consumePresentCapture(api.context,&got,slot.rgba.data(),slot.rgba.size(),&info,msg,sizeof(msg));
            if(rc!=GAKU_OK || (got && (got!=s.pending || info.width!=s.w || info.height!=s.h || info.rowPitch!=s.w*4))){
                reason="窗口尺寸变化或画面读取失败，录制已结束。";
                s.pending=0;Stop(s,now);return;
            }
            if(!got)return;
            slot.index=s.Index(s.armed);
            s.pending=0;++s.write;s.cv.notify_one();
        }
        if(!take || now<s.nextDue)return;
        if(s.Full()){++s.skipped;return;}
        auto ticket=++s.token;
        if(api.armPresentCapture(api.context,ticket,s.w,s.h,GAKU_PIXEL_RGBA8_SRGB_TOPDOWN)!=GAKU_OK){
            reason="无法预约游戏画面，已停止。";Stop(s,now);return;
        }
        s.pending=ticket;s.armed=MovieTime();
        if(!s.origin)s.origin=s.armed;
        // Allow small scheduling jitter, but do not sample a 60 Hz source half
        // a 30 Hz period early. Sampling never changes the director or simulation.
        s.Schedule(s.armed);
    }
    const char* Command(const GakuMotion::jsonlite::Value* args,const std::wstring& plugins,const std::string& current,
                        bool loaded,bool photoBusy,std::string& result,float duration=0,float time=0,std::string vocal={},const RoarAudio* liveAudio=nullptr,bool supersampling=false){
        if(!args)return "缺少录像参数。";
        const auto op=args->StringPath("op","");
        if(op=="start"){
            if(!loaded || plugins.empty())return "请先接入舞台。";
            if(Busy() || photoBusy)return "拍摄任务尚未结束。";
            rate=args->IntPath("fps",30);if(!MovieSettings::Rate(rate))return "不支持的录制帧率。";
            MovieSettings candidate;
            if(auto* error=candidate.Parse(*args))return error;
            candidate.offline=args->BoolPath("offline",false);
            candidate.fast=candidate.offline && !supersampling && args->BoolPath("fast",false);
            if(candidate.offline && ((rate!=60 && rate!=120) || !candidate.clean || !candidate.range ||
               std::abs(time-candidate.inPoint)>.00051f || !args->BoolPath("syncPlay",false)))
                return "离线导出请暂停在入点，使用净画面、同步播放、60 或 120 FPS。";
            if(candidate.range){
                if(!(duration>0))return "请先接入原生演出时间轴。";
                if(candidate.outPoint>duration+.00051f)return "出点超出演出时长。";
                candidate.outPoint=std::min(duration,candidate.outPoint);
                if(candidate.outPoint-candidate.inPoint<1.f/rate-.00002f)return "录制区间至少需要一帧。";
                if(time>candidate.inPoint+.00051f)return "请先将播放器定位到入点或更早的位置。";
                position=time;running=passed=finished=false;
            }
            pendingTrack={};
            if(candidate.offline && args->BoolPath("audio",true) && liveAudio && !liveAudio->Native() &&
               !liveAudio->CopyOfflinePcm(pendingTrack.samples,pendingTrack.hz))
                return "当前 Live 音源尚未就绪，请稍后重试或选择静音。";
            syncPlay=args->BoolPath("syncPlay",false);
            playSent=playConfirmed=false;syncSince=0;
            selectedVocal=std::move(vocal);
            settings=candidate;
            withAudio=args->BoolPath("audio",true);
            stage=current;folder=StageCaptureDirectory::Get(plugins,true);
            pluginRoot=plugins;
            lastGpuStatus.clear();lastEncoded=lastRepeats=lastSkipped=0;faults=renderSubmits=tickSubmits=0;lastRender=0;armedClean=false;missingSince=0;lastFault.clear();
            requestedAt=MovieTime();requested=true;reason.clear();lastFile.clear();
        }else if(op=="stop"){
            requested=false;if(session)Stop(*session,MovieTime());
        }else if(op=="open" && !lastFile.empty()){
            ShellExecuteW(nullptr,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        }
        auto* s=session.get();
        std::string phase=Phase();
        result="{\"phase\":\""+phase+"\",\"fps\":"+std::to_string(rate)+
            ",\"bars\":"+(settings.bars?"true":"false")+
            ",\"lyrics\":"+(settings.lyrics?"true":"false")+
            ",\"fast\":"+(settings.fast?"true":"false")+
            ",\"offline\":"+(settings.offline?"true":"false")+
            ",\"syncPlay\":"+(syncPlay?"true":"false")+
            ",\"range\":"+(settings.range?"true":"false")+
            ",\"inPoint\":"+std::to_string(settings.inPoint)+",\"outPoint\":"+std::to_string(settings.outPoint)+
            ",\"audio\":"+(withAudio?"true":"false")+
            ",\"windowCapture\":"+(settings.window?"true":"false")+
            ",\"clean\":"+(settings.clean?"true":"false")+
            ",\"format\":\""+settings.format+"\",\"encoder\":\""+settings.encoder+
            "\",\"size\":\""+settings.size+"\",\"customW\":"+std::to_string(settings.width)+
            ",\"customH\":"+std::to_string(settings.height)+
            ",\"audioCodec\":\""+settings.audioCodec+"\""+
            ",\"lightSharpen\":"+std::string(settings.lightSharpen?"true":"false")+",\"nvencP7\":"+std::string(settings.nvencP7?"true":"false")+",\"rateControl\":\""+settings.rateControl+"\",\"peakMbps\":"+std::to_string(settings.peakMbps)+",\"customCq\":"+std::to_string(settings.customCq)+
            ",\"bitrateMbps\":"+std::to_string(settings.bitrateMbps)+",\"audioKbps\":"+std::to_string(settings.audioCodec=="aac"?settings.audioKbps:0)+
            ",\"readbackFailures\":"+std::to_string(faults)+",\"lastFault\":"+ExternalPackages::JsonString(lastFault)+
            ",\"gpuTransport\":"+ExternalPackages::JsonString(s && s->ready?s->gpuStatus:lastGpuStatus)+
            ",\"syncFallback\":false,\"renderSubmits\":"+std::to_string(renderSubmits)+
            ",\"tickSubmits\":"+std::to_string(tickSubmits)+
            ",\"message\":"+ExternalPackages::JsonString(reason)+
            ",\"path\":"+ExternalPackages::JsonString(VideoExporter::util::WideToUtf8(lastFile.wstring()));
        if(s && s->ready){
            auto elapsed=s->origin ? s->Elapsed(s->end?s->end.load():MovieTime())/1.e7 : 0.;
            result+=",\"elapsed\":"+std::to_string(elapsed)+",\"frames\":"+std::to_string(s->write)+
                ",\"encoded\":"+std::to_string(s->encoded)+",\"repeats\":"+std::to_string(s->duplicates)+
                ",\"pressure\":"+std::to_string(s->skipped)+",\"width\":"+std::to_string(s->outW)+
                ",\"height\":"+std::to_string(s->outH)+",\"codec\":\""+s->actual+"\""+
                ",\"inputW\":"+std::to_string(s->sourceW)+",\"inputH\":"+std::to_string(s->sourceH)+
                ",\"readbackW\":"+std::to_string(s->Direct()?0:s->gpu?s->outW:s->w)+",\"readbackH\":"+std::to_string(s->Direct()?0:s->gpu?s->outH:s->h)+
                ",\"slowReads\":"+std::to_string(s->slowReads)+",\"async\":"+(reader.Async()?"true":"false");
        }
        if(!s)result+=",\"encoded\":"+std::to_string(lastEncoded)+",\"repeats\":"+std::to_string(lastRepeats)+
            ",\"pressure\":"+std::to_string(lastSkipped);
        result+="}";return nullptr;
    }
    void Close(const GakuHostApi& host){
        ClearReadback();
        requested=false;
        if(session){
            CancelPending(host,*session);Stop(*session,MovieTime());
            session->job.wait();Finish(host);
        }
    }
};
}
