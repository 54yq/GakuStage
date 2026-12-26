#pragma once
#include "../include/GakuStageCapture.h"
#include "StagePhoto.hpp"
#include "StageMovie.hpp"

namespace GakuStage {
// Serialized by StageRuntimeState::mutex, including the Stage panel's admission
// checks. Only StageTick and shutdown touch the window, workers or Present.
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
                out.elapsed=session->origin?session->Elapsed(end?end:MovieTime())/1.e7:0.;
                out.encoded=session->encoded.load();
                out.repeats=session->duplicates.load();
            }
        }
    }
    static const char* MovieArguments(const char* options,Value& args,bool& whole){
        std::string error;
        if(!options || !GakuMotion::jsonlite::ParseText(options,args,error) || !args.IsObject())
            return "缺少有效的录像参数。";
        // JsonLite looks up the last occurrence. Only the window and process
        // loopback paths work without a Stage Live, regardless of client input.
        if(auto* flag=args.Find("whole");flag && !flag->IsBool())return "整段录制选项无效。";
        whole=args.BoolPath("whole",false);
        Value op;op.type=GakuMotion::jsonlite::Type::String;op.stringValue="start";
        args.objectMembers.emplace_back("op",std::move(op));
        Value flag;flag.type=GakuMotion::jsonlite::Type::Bool;
        for(auto key:{"offline","range","clean","legacyPresent"})args.objectMembers.emplace_back(key,flag);
        flag.boolValue=whole;
        args.objectMembers.emplace_back("syncPlay",flag);
        return nullptr;
    }
public:
    MotionCapture(){
        movie.filePrefix=photo.filePrefix=L"Motion";
        photo.buildPreview=false;
    }
    bool Busy()const noexcept{return current.ticket!=0;}
    static GakuStatus Error(State& out,GakuStatus code,const char* reason) noexcept {
        Copy(out.message,reason);
        if(!out.phase[0])Copy(out.phase,"idle");
        return code;
    }
    GakuStatus Command(std::string_view op,uint64_t ticket,const char* options,State& out,
                       const std::wstring& plugins,bool stageBusy) {
        Snapshot(ticket,stageBusy,out);
        if(op=="status")return GAKU_OK;
        if(op=="stop"){
            if(!ticket || current.ticket!=ticket || takingPhoto)
                return Error(out,GAKU_E_CONFLICT,"录像票据已失效。");
            EndMovie();
            Snapshot(ticket,stageBusy,out);
            return GAKU_OK;
        }
        if(op!="start" && op!="photo")return Error(out,GAKU_E_INVALID_ARGUMENT,"拍摄操作无效。");
        if(ticket)return Error(out,GAKU_E_CONFLICT,"新拍摄不能沿用旧票据。");
        if(Busy() || stageBusy)return GAKU_E_CONFLICT;
        if(plugins.empty())return Error(out,GAKU_E_UNAVAILABLE,"拍摄目录尚未就绪。");
        Value args;
        std::string result,error;
        bool whole=false;
        const bool picture=op=="photo";
        const char* failure{};
        try{
            if(picture){
                if(!GakuMotion::jsonlite::ParseText(R"({"op":"take","save":true,"clean":false})",args,error))
                    return Error(out,GAKU_E_INTERNAL,"无法初始化照片参数。");
                failure=photo.Request(&args,plugins,source,true,result);
            }else{
                failure=MovieArguments(options,args,whole);
                if(!failure)failure=movie.Command(&args,plugins,source,true,false,result);
            }
        }catch(...){
            // Neither request has left the panel thread. Roll back a request
            // even when allocating its JSON response fails after admission.
            if(picture)photo.phase=StagePhoto::Phase::Idle;
            else movie.requested=false;
            throw;
        }
        if(failure)return Error(out,GAKU_E_INVALID_ARGUMENT,failure);
        takingPhoto=picture;
        lastUpdate=GetTickCount64();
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
    void Tick(const GakuHostApi& host,UnityIl2CppBridge& il,NativePerformance& performance,GakuLogService* log) try {
        if(!Busy())return;
        if(takingPhoto){
            photo.Tick(host,il,performance,source,true);
            if(photo.Busy())return;
            if(photo.phase==StagePhoto::Phase::Saved)
                Copy(current.photoPath,VideoExporter::util::WideToUtf8(photo.saved.wstring()));
            else Copy(current.message,photo.failure);
            photo.Close(host);
            current.ticket=0;
            return;
        }
        if(GetTickCount64()-lastUpdate>timeoutMs && movie.CanStopFor(source))
            EndMovie("Motion 拍摄连接超时，录像已停止。");
        movie.Tick(host,source,true,nullptr,nullptr,log);
        if(movie.Busy())return;
        if(!movie.reason.empty())Copy(current.message,movie.reason);
        current.encoded=movie.lastEncoded;
        current.repeats=movie.lastRepeats;
        current.elapsed=movie.rate?double(current.encoded)/movie.rate:0.;
        Copy(current.path,VideoExporter::util::WideToUtf8(movie.lastFile.wstring()));
        current.ticket=0;
    }catch(...){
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
        movie.Close(host);
        photo.Close(host);
        current.ticket=0;
    }
};
}
