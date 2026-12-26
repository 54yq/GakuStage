#pragma once
#include "../include/GakuStageCapture.h"
#include "StageFrameCap.hpp"
#include "StagePhoto.hpp"
#include "StageMovie.hpp"
#include <cmath>

namespace GakuStage {
// Serialized by StageRuntimeState::mutex, including the Stage panel's admission
// checks. Clean textures are borrowed only inside the Unity-thread update.
// Never call Motion while this lock is held. The client drives its own clock.
class MotionCapture {
    friend struct MovieTest;
    using State = GakuStageCaptureStateV1;
    using Value = GakuMotion::jsonlite::Value;
    StageMovie movie;
    StagePhoto photo;
    static constexpr uint64_t timeoutMs = 10000;
    const std::string source{"GakuMotion"};
    uint64_t serial{}, lastUpdate{};
    bool takingPhoto{};
    bool borrowed{}, tickSeen{};
    uint64_t admitted{}, previousUnityFrame{};
    uint64_t preRollFrames{}, preRollAccepted{};
    StageFrameCap::CaptureClock clock;
    State current{GAKU_STAGE_CAPTURE_VERSION, sizeof(State)};

    template<size_t N>
    static void Copy(char (&dst)[N], std::string_view value) noexcept {
        size_t n=std::min(N-1,value.size());
        while(n && n<value.size() && (static_cast<unsigned char>(value[n])&0xc0)==0x80)--n;
        if(n)std::memcpy(dst,value.data(),n);
        dst[n]=0;
    }
    void EndMovie(const char* message=nullptr) {
        if(message)Copy(current.message,message);
        movie.requested=false;
        if(movie.session)StageMovie::Stop(*movie.session,MovieTime());
        else current.ticket=0;
    }
    void Snapshot(uint64_t ticket,bool stageBusy,State& out) const {
        out=current;
        const bool owned=Busy() && ticket==current.ticket;
        if(!owned)out.ticket=0;
        out.busy=Busy() || (!ticket && stageBusy);
        if(out.busy && !owned){
            out.whole=0;
            Copy(out.phase,"busy");
            Copy(out.message,Busy()?"Motion 正在拍摄，请等待当前任务结束。":"Stage 正在拍摄或准备画面，请稍后重试。");
        }else if(!owned){
            Copy(out.phase,"idle");
        }else if(takingPhoto){
            Copy(out.phase,"photo");
        }else{
            Copy(out.phase,movie.Phase());
            auto* session=movie.session.get();
            if(session && session->ready){
                const auto end=session->end.load();
                out.elapsed=session->settings.offline?double(session->write.load())/session->fps:
                    session->origin?session->Elapsed(end?end:MovieTime())/1.e7:0.;
                out.encoded=session->encoded.load();
                out.repeats=session->duplicates.load();
            }
        }
    }
    static void Option(Value& args,const char* name,bool enabled){
        Value flag;flag.type=GakuMotion::jsonlite::Type::Bool;flag.boolValue=enabled;
        args.objectMembers.emplace_back(name,std::move(flag));
    }
    static void Points(Value& args,float duration){
        Value point;point.type=GakuMotion::jsonlite::Type::Number;
        args.objectMembers.emplace_back("inPoint",point);
        point.numberValue=duration;
        args.objectMembers.emplace_back("outPoint",point);
    }
    static bool LocalWave(const char* path,std::filesystem::path& wave){
        if(!path || !*path)return false;
        wave=std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(path)));
        auto root=wave.root_name().native();
        return wave.is_absolute() && root.size()==2 && root[1]==L':' &&
            !_wcsicmp(wave.extension().c_str(),L".wav");
    }
public:
    MotionCapture(){
        movie.filePrefix=photo.filePrefix=L"Motion";
        photo.buildPreview=false;
    }
    bool Busy()const noexcept{return current.ticket!=0;}
    bool Offline()const noexcept{return Busy() && !takingPhoto && movie.settings.offline;}
    static GakuStatus Error(State& out,GakuStatus code,const char* reason) noexcept {
        Copy(out.message,reason);
        if(!out.phase[0])Copy(out.phase,"idle");
        return code;
    }
    GakuStatus Command(std::string_view op,uint64_t ticket,const char* options,State& out,
                       const std::wstring& plugins,bool stageBusy,bool extended=false,
                       uint64_t frames=0,const char* wave=nullptr,bool stagePlaying=false) {
        Snapshot(ticket,stageBusy,out);
        if(op=="status" || (extended && op=="rangeSupport"))return GAKU_OK;
        if(op=="stop"){
            if(!ticket || current.ticket!=ticket || takingPhoto)
                return Error(out,GAKU_E_CONFLICT,"录像票据已失效。");
            EndMovie();
            Snapshot(ticket,stageBusy,out);
            return GAKU_OK;
        }
        const bool range=extended && op=="startRange";
        if(op!="start" && op!="photo" && !range)return Error(out,GAKU_E_INVALID_ARGUMENT,"拍摄操作无效。");
        if(ticket)return Error(out,GAKU_E_CONFLICT,"新拍摄不能沿用旧票据。");
        if(Busy() || stageBusy)return GAKU_E_CONFLICT;
        if(plugins.empty())return Error(out,GAKU_E_UNAVAILABLE,"拍摄目录尚未就绪。");
        Value args;
        // Legacy photo has no optionsJson but still needs an object for
        // JsonLite::Find to see the synthesized "take" and direct-save flags.
        args.type=GakuMotion::jsonlite::Type::Object;
        std::string result,error;
        const bool picture=op=="photo";
        if((!picture || extended) && (!options || !GakuMotion::jsonlite::ParseText(options,args,error) || !args.IsObject()))
            return Error(out,GAKU_E_INVALID_ARGUMENT,"缺少有效的拍摄参数。");
        for(auto key:{"whole","clean","offline","audio"})
            if(auto* flag=args.Find(key);flag && !flag->IsBool())return Error(out,GAKU_E_INVALID_ARGUMENT,"拍摄选项无效。");
        const bool whole=!picture && args.BoolPath("whole",false);
        const bool offline=extended && args.BoolPath("offline",false);
        const bool clean=extended && args.BoolPath("clean",false);
        uint64_t preRoll{};
        if(range){
            if(!offline)return Error(out,GAKU_E_INVALID_ARGUMENT,"Motion 区间录制仅支持离线导出。");
            const auto* count=args.Find("preRollFrames");
            if(!count || !count->IsNumber() || !std::isfinite(count->numberValue) ||
               count->numberValue<0 || count->numberValue>UINT32_MAX || std::trunc(count->numberValue)!=count->numberValue)
                return Error(out,GAKU_E_INVALID_ARGUMENT,"Motion 预演帧数必须是有效的非负整数。");
            preRoll=static_cast<uint64_t>(count->numberValue);
        }
        float duration{};
        StageMovie::OfflineTrack track;
        if(offline){
            if(stagePlaying)return Error(out,GAKU_E_CONFLICT,"请先暂停 Stage 演出，再开始 Motion 离线导出。");
            const auto fps=args.IntPath("fps",0);
            if(!whole || !clean || (fps!=60 && fps!=120) || !frames || frames>UINT32_MAX)
                return Error(out,GAKU_E_INVALID_ARGUMENT,"离线导出需要整段净画面、有效帧数和 60 或 120 FPS。");
            if(args.BoolPath("audio",true) && (!LocalWave(wave,track.motionWave) || frames*192000/fps>INT32_MAX))
                return Error(out,GAKU_E_INVALID_ARGUMENT,"Motion 离线导出需要有效的本机 WAV 音轨。");
            track.exactFrames=frames;
            duration=float(double(frames)/fps);
            Points(args,duration);
        }
        // JsonLite uses the last occurrence. Keep the original v1 client on
        // the window path and never borrow Stage's camera, lyrics or timeline.
        Value operation;operation.type=GakuMotion::jsonlite::Type::String;
        operation.stringValue=picture?"take":"start";
        args.objectMembers.emplace_back("op",std::move(operation));
        for(auto key:{"legacyPresent","fast","bars","lyrics"})Option(args,key,false);
        Option(args,"save",true);Option(args,"clean",clean);Option(args,"offline",offline);
        Option(args,"range",offline);Option(args,"syncPlay",whole);
        const char* failure{};
        try{
            if(picture)failure=photo.Request(&args,plugins,source,true,result);
            else failure=movie.Command(&args,plugins,source,true,false,result,duration);
        }catch(...){
            // Neither request has left the panel thread. Roll back a request
            // even when allocating its JSON response fails after admission.
            if(picture)photo.phase=StagePhoto::Phase::Idle;
            else movie.requested=false;
            throw;
        }
        if(failure)return Error(out,GAKU_E_INVALID_ARGUMENT,failure);
        takingPhoto=picture;
        borrowed=clean;
        preRollFrames=preRoll;
        preRollAccepted=0;
        if(offline)movie.pendingTrack=std::move(track);
        admitted=lastUpdate=GetTickCount64();
        tickSeen=false;
        if(!++serial)++serial;
        current.ticket=serial;
        current.whole=whole;
        current.message[0]=0;
        if(picture)current.photoPath[0]=0;
        else {
            current.path[0]=0;
            current.elapsed=0;
            current.encoded=current.repeats=0;
        }
        Snapshot(serial,false,out);
        return GAKU_OK;
    }
    GakuStatus Update(uint64_t ticket,bool playing,uint32_t& requestPlay) {
        requestPlay=0;
        if(!ticket || current.ticket!=ticket)return GAKU_E_CONFLICT;
        if(borrowed)return GAKU_E_CONFLICT;
        if(takingPhoto)return GAKU_OK;
        if(!movie.CanStopFor(source))return GAKU_E_CONFLICT;
        lastUpdate=GetTickCount64();
        if(!current.whole)return GAKU_OK;
        if(movie.TakePlayRequest())requestPlay=1;
        else if(playing && movie.playSent && !movie.playConfirmed){
            // The next Present can precede StageTick. Open the same start gate
            // immediately on the transport acknowledgement to keep frame zero.
            movie.Observe(0,true);
            auto& s=*movie.session;
            const auto now=MovieTime();
            if(!s.origin && !s.end && movie.Gate(s,now)){s.origin=now;s.cv.notify_one();}
        }
        return GAKU_OK;
    }
    GakuStatus FailFrame(const char* message){
        if(takingPhoto){
            photo.Fail(message);
            Copy(current.message,message);
        }else{
            EndMovie(message);
            clock.Restore();
        }
        return GAKU_E_CONFLICT;
    }
    GakuStatus Frame(const GakuHostApi& host,UnityIl2CppBridge& il,NativePerformance& performance,
                     GakuLogService* log,uint64_t ticket,bool playing,uint64_t index,
                     uint64_t unityFrame,void* target,uint32_t& action) try {
        action=0;
        if(!ticket || ticket!=current.ticket)return GAKU_E_CONFLICT;
        if(!borrowed)return Update(ticket,playing,action);
        if(!il.OnRuntimeThread())return GAKU_E_UNAVAILABLE;
        if(takingPhoto && photo.phase!=StagePhoto::Phase::Requested)return GAKU_OK;
        if(!takingPhoto && !movie.CanStopFor(source)){
            clock.Restore();
            return GAKU_E_CONFLICT;
        }
        lastUpdate=GetTickCount64();
        tickSeen=false;
        unsigned w{},h{};
        if(!target || (!movie.session && !MovieReadback::Dimensions(il,target,w,h))){
            if(!movie.session && lastUpdate-admitted<1000)return GAKU_OK;
            return FailFrame("未取得 Motion 相机的净画面纹理，拍摄已停止。");
        }
        if(takingPhoto){
            photo.Tick(host,il,performance,source,true,target);
            return GAKU_OK;
        }
        auto submit=[&]{movie.Tick(host,source,true,&il,nullptr,log,target);};
        if(!Offline()){
            if(movie.playSent && !movie.playConfirmed && playing){
                movie.Observe(0,true);
                return GAKU_OK; // rendered only after this acknowledgement
            }
            submit();
            if(!movie.CanStopFor(source))return GAKU_E_CONFLICT;
            if(current.whole && movie.TakePlayRequest())action=GAKU_STAGE_CAPTURE_PLAY;
            return GAKU_OK;
        }
        if(clock.owned && clock.get()!=clock.written)return FailFrame("Unity 固定步长被其他插件更改，导出已停止。");
        if(!movie.playSent){
            if(index!=UINT64_MAX)return FailFrame("编码器尚未准备好，收到意外的离线画面。");
            submit();
            if(!movie.CanStopFor(source)){clock.Restore();return GAKU_E_CONFLICT;}
            if(!movie.Offline())return GAKU_OK;
            if(!clock.owned){
                if(!clock.Begin(movie.rate,true))return FailFrame("Unity 固定步长已被占用或无法启用。");
                // captureDeltaTime takes effect at the next Unity frame.
                previousUnityFrame=unityFrame;
                return GAKU_OK;
            }
            if(unityFrame!=previousUnityFrame+1 || !movie.TakePlayRequest())
                return FailFrame("启用固定步长时画面不连续，未开始离线导出。");
            previousUnityFrame=unityFrame;
            action=GAKU_STAGE_CAPTURE_PLAY;
            return GAKU_OK;
        }
        if(!playing || !clock.owned || !movie.session || index!=preRollAccepted+movie.session->write.load() ||
           unityFrame!=previousUnityFrame+1)
            return FailFrame("Motion 的动作或 Unity 出画帧不连续，离线导出已停止。");
        if(index<preRollFrames){
            // Keep the encoder's no-input watchdog alive only for consecutive
            // simulation frames. Don't open the movie gate or copy the texture.
            movie.Finish(host);
            if(!movie.CanStopFor(source)){clock.Restore();return GAKU_E_CONFLICT;}
            movie.session->gatedAt=MovieTime();
            previousUnityFrame=unityFrame;
            ++preRollAccepted;
            action=GAKU_STAGE_CAPTURE_ACCEPTED;
            return GAKU_OK;
        }
        movie.Observe(movie.OfflineTime(),true);
        submit(); // may wait for encoder capacity, never advance on a miss
        lastUpdate=GetTickCount64();
        auto* session=movie.session.get();
        if(!session || session->write.load()!=index-preRollFrames+1){
            clock.Restore();
            return GAKU_E_CONFLICT;
        }
        previousUnityFrame=unityFrame;
        if(session->write.load()==session->track.exactFrames){
            clock.Restore();
            action=GAKU_STAGE_CAPTURE_FINISHED;
        }else action=GAKU_STAGE_CAPTURE_ACCEPTED;
        return GAKU_OK;
    }catch(...){return FailFrame("净画面读取异常，拍摄已停止。");}
    void Tick(const GakuHostApi& host,UnityIl2CppBridge& il,NativePerformance& performance,GakuLogService* log) try {
        if(!Busy())return;
        if(takingPhoto){
            if(!borrowed)photo.Tick(host,il,performance,source,true);
            else if(photo.phase==StagePhoto::Phase::Requested && GetTickCount64()-admitted>=1000)
                photo.Fail("未取得 Motion 相机的净画面纹理，已取消截图。");
            if(photo.Busy())return;
            if(photo.phase==StagePhoto::Phase::Saved)
                Copy(current.photoPath,VideoExporter::util::WideToUtf8(photo.saved.wstring()));
            else Copy(current.message,photo.failure);
            photo.Close(host);
            current.ticket=0;
            return;
        }
        if(movie.CanStopFor(source)){
            if(GetTickCount64()-lastUpdate>timeoutMs)EndMovie("Motion 拍摄连接超时，录像已停止。");
            else if(clock.owned && std::exchange(tickSeen,true))EndMovie("Motion 未提交下一帧，已停止导出。");
        }
        // The update callback is the only producer for borrowed textures.
        // StageTick can finish the worker even when the client disappeared.
        if(borrowed)movie.Finish(host);
        if(!movie.CanStopFor(source))clock.Restore();
        if(!borrowed || !movie.CanStopFor(source))movie.Tick(host,source,true,nullptr,nullptr,log);
        // Do not release the ticket to another exporter while Unity is still
        // reporting our delta. The next main-thread tick retries restoration.
        if(movie.Busy() || clock.owned)return;
        if(!movie.reason.empty())Copy(current.message,movie.reason);
        current.encoded=movie.lastEncoded;
        current.repeats=movie.lastRepeats;
        current.elapsed=movie.rate?double(current.encoded)/movie.rate:0.;
        Copy(current.path,VideoExporter::util::WideToUtf8(movie.lastFile.wstring()));
        current.ticket=0;
    }catch(...){
        clock.Restore();
        Copy(current.message,"拍摄异常，当前任务已停止。");
        if(takingPhoto){
            photo.Close(host);
            current.ticket=0;
        }else{
            if(movie.session && !movie.session->job.valid())movie.session.reset();
            EndMovie();
        }
    }
    void Close(const GakuHostApi& host){
        clock.Restore();
        movie.Close(host);
        photo.Close(host);
        current.ticket=0;
    }
};
}
