#pragma once
#include "ExamCue.hpp"
#include <utility>
#include "UnityStageRuntime.hpp"

namespace GakuStage {
// StageTick owns all Unity calls. Only scalar snapshots cross to the WebView.
// Keep a separate sound lease: PlayBgm would replace the photography BGM.
class CampusExamAudio {
    friend struct CampusExamAudioTest;
    using IL=UnityIl2CppBridge;
    struct Api {
        void* (*klass)(void*){};
        void* (*fromType)(void*){};
        void* (*result)(void*){};
        void* (*allocate)(void*){};
        bool (*valueType)(void*){};
        void *manager{}, *player{}, *source{}, *cts{}, *preload{}, *token{}, *ctor{}, *cancel{}, *dispose{};
        void *getAwaiter{}, *complete{}, *finish{}, *taskClass{}, *awaitClass{}, *current{}, *getSource{};
        void *play{}, *playAt{}, *pause{}, *resume{}, *stop{}, *playing{}, *paused{}, *getTime{}, *block{};
        void *volume{}, *getVolume{}, *getPlayer{}, *setBlock{}, *sourceStop{};
        bool valid{};
        bool Init(IL& il) {
            if(valid) return true;
            auto module=GetModuleHandleW(L"GameAssembly.dll");
            if(!module || !il.methodGetParam || !il.objectUnbox) return false;
            klass=reinterpret_cast<decltype(klass)>(GetProcAddress(module,"il2cpp_object_get_class"));
            fromType=reinterpret_cast<decltype(fromType)>(GetProcAddress(module,"il2cpp_class_from_type"));
            result=reinterpret_cast<decltype(result)>(GetProcAddress(module,"il2cpp_method_get_return_type"));
            allocate=reinterpret_cast<decltype(allocate)>(GetProcAddress(module,"il2cpp_object_new"));
            valueType=reinterpret_cast<decltype(valueType)>(GetProcAddress(module,"il2cpp_class_is_valuetype"));
            if(!klass || !fromType || !result || !allocate || !valueType) return false;
            manager=il.FindClass("Campus.Common","CampusSoundManager");
            player=il.FindClass("Campus.Common.Sound","CampusSoundPlayer");
            cts=il.FindClass("System.Threading","CancellationTokenSource");
            source=il.FindClass("CriWare","CriAtomSourceBase");
            auto* cri=il.FindClass("CriWare","CriAtomExPlayer");
            auto* boolean=il.FindClass("System","Boolean");
            auto* i32=il.FindClass("System","Int32");
            if(!manager || !player || !cts || !source || !cri || !boolean || !i32) return false;
            preload=il.FindMethodWithParams(manager,"PreloadAsync",4,"System.String","CancellationToken");
            auto param=[&](void* m,int i){return fromType(il.methodGetParam(m,i));};
            if(!preload || param(preload,0)!=il.FindClass("System","String") ||
               param(preload,1)!=il.FindClass("System.Threading","CancellationToken") ||
               param(preload,2)!=il.FindClass("UnityEngine","GameObject") || param(preload,3)!=boolean) return false;
            taskClass=fromType(result(preload));
            if(!taskClass || !valueType(taskClass)) return false;
            getAwaiter=il.classGetMethod(taskClass,"GetAwaiter",0);
            awaitClass=getAwaiter?fromType(result(getAwaiter)):nullptr;
            if(!awaitClass || !valueType(awaitClass)) return false;
            complete=il.classGetMethod(awaitClass,"get_IsCompleted",0);
            finish=il.classGetMethod(awaitClass,"GetResult",0);
            if(!complete || !finish || fromType(result(complete))!=boolean ||
               (fromType(result(finish))!=il.FindClass("Campus.Common","ICampusSoundPlayer") &&
                fromType(result(finish))!=player)) return false;
            ctor=il.classGetMethod(cts,".ctor",0);
            token=il.classGetMethod(cts,"get_Token",0);
            cancel=il.classGetMethod(cts,"Cancel",0);
            dispose=il.classGetMethod(cts,"Dispose",0);
            current=il.classGetMethod(manager,"GetCurrentBgmPlayer",0);
            getSource=il.classGetMethod(player,"get_Source",0);
            play=il.classGetMethod(player,"Play",0);
            playAt=il.classGetMethod(player,"PlayWithStartTime",1);
            pause=il.classGetMethod(player,"Pause",0);
            resume=il.classGetMethod(player,"Unpause",0);
            stop=il.classGetMethod(player,"Stop",0);
            playing=il.classGetMethod(player,"IsPlaying",0);
            paused=il.classGetMethod(player,"IsPaused",0);
            getTime=il.classGetMethod(player,"GetTimeMs",0);
            block=il.classGetMethod(player,"GetCurrentBlockIndex",0);
            getVolume=il.classGetMethod(source,"get_volume",0);
            volume=il.classGetMethod(source,"set_volume",1);
            getPlayer=il.classGetMethod(source,"get_player",0);
            sourceStop=il.classGetMethod(source,"Stop",0);
            setBlock=il.classGetMethod(cri,"SetFirstBlockIndex",1);
            valid=ctor && token && cancel && dispose && current && getSource && play && playAt &&
                pause && resume && stop && playing && paused && getTime && block && getVolume && volume &&
                getPlayer && sourceStop && setBlock && param(playAt,0)==i32 && param(setBlock,0)==i32 &&
                fromType(result(getTime))==il.FindClass("System","Int64") &&
                fromType(result(getPlayer))==cri;
            return valid;
        }
    } api;
    struct Lease {
        const ExamCue* cue{};
        void *cts{}, *player{}, *awaiter{};
        float originalVolume{1.f};
        bool cancelled{};
        ULONGLONG deadline{};
    } live,loading;
    void* pausedScene{};
    double base{}, position{};
    float lastGain{-1.f};
    bool started{},running{},ended{},logged{};
    ULONGLONG playAtTick{};
    std::string rejected;
    static void Note(GakuLogService* log,const std::string& text,bool warn=false) {
        if(log && log->write) log->write(log->context,warn?GAKU_LOG_WARNING:GAKU_LOG_INFO,
            ("[GakuStage] native exam audio "+text).c_str());
    }
    static void Drop(IL& il,void*& pin) {
        if(pin) il.gcFree(std::exchange(pin,nullptr));
    }
    void Cancel(IL& il,Lease& lease) {
        if(lease.cts && !lease.cancelled) {
            lease.cancelled=true;
            il.InvokeSetter(api.cancel,il.gcTarget(lease.cts),nullptr);
        }
    }
    void Free(IL& il,Lease& lease) {
        if(lease.player) {
            auto* p=il.gcTarget(lease.player);
            auto* src=il.Invoke(api.getSource,p);
            if(src) {
                void* gain[]{&lease.originalVolume};
                il.InvokeSetter(api.volume,src,gain);
                auto* cri=il.Invoke(api.getPlayer,src);
                int first=0; void* args[]{&first};
                if(cri) il.InvokeSetter(api.setBlock,cri,args);
            }
            il.InvokeSetter(api.stop,p,nullptr);
        }
        Cancel(il,lease);
        if(lease.cts) il.InvokeSetter(api.dispose,il.gcTarget(lease.cts),nullptr);
        Drop(il,lease.player); Drop(il,lease.cts); Drop(il,lease.awaiter);
        lease={};
    }
    void Fail(IL& il,Lease& lease,GakuLogService* log,const char* why) {
        rejected=lease.cue?lease.cue->name:"";
        Note(log,rejected+" "+why,true);
        if(&lease==&live) running=started=false;
        Free(il,lease);
    }
    void Begin(IL& il,const ExamCue& cue,GakuLogService* log) {
        loading.cue=&cue;
        if(!api.Init(il)) return Fail(il,loading,log,"game API unavailable");
        auto* c=api.allocate(api.cts);
        if(!c || !il.InvokeSetter(api.ctor,c,nullptr) || !(loading.cts=il.gcNew(c,false)))
            return Fail(il,loading,log,"cancellation source unavailable");
        auto* t=il.Invoke(api.token,c);
        bool loop=false; // Use the authored block sequence, not whole-cue repetition.
        void* args[]{il.stringNew(cue.name.data()),t?il.objectUnbox(t):nullptr,nullptr,&loop};
        auto* task=args[0] && args[1]?il.Invoke(api.preload,nullptr,args):nullptr;
        auto* a=task && api.klass(task)==api.taskClass?il.Invoke(api.getAwaiter,il.objectUnbox(task)):nullptr;
        if(!a || api.klass(a)!=api.awaitClass || !(loading.awaiter=il.gcNew(a,true)))
            return Fail(il,loading,log,"PreloadAsync failed");
        loading.deadline=GetTickCount64()+30000;
        Note(log,"PreloadAsync "+std::string(cue.name));
    }
public:
    bool Ready() const {return live.player!=nullptr;}
    bool Running() const {return running;}
    bool Failed() const {return !rejected.empty();}
    bool Pending() const {return loading.awaiter!=nullptr;}
    double Duration() const {return Ready()?live.cue->Length():0.;}
    double Position() const {return position;}
    bool Ended() const {return ended;}
    std::string_view Active() const {return Ready()?live.cue->name:std::string_view{};}
    void Retry(){rejected.clear();}
    void Retire(IL& il) {
        Cancel(il,loading);
        Free(il,live);
        started=running=ended=logged=false; position=base=0.; rejected.clear();
    }
    // Always drain cancelled UniTasks, including after a stage has been unloaded.
    bool Poll(IL& il,GakuLogService* log) {
        if(!Pending()) return false;
        auto* a=il.objectUnbox(il.gcTarget(loading.awaiter));
        if(!il.ReadValue<bool>(api.complete,a,false)) {
            if(!loading.cancelled && GetTickCount64()>=loading.deadline) {
                rejected=loading.cue->name;
                Note(log,rejected+" preload timeout",true);
                Cancel(il,loading);
            }
            return false;
        }
        auto* p=il.Invoke(api.finish,a);
        Drop(il,loading.awaiter);
        if(loading.cancelled) {Free(il,loading);return false;}
        if(!p || api.klass(p)!=api.player || p==il.Invoke(api.current,nullptr) ||
           (live.player && p==il.gcTarget(live.player)) || !(loading.player=il.gcNew(p,false))) {
            Fail(il,loading,log,"player missing or not independent"); return false;
        }
        auto* src=il.Invoke(api.getSource,p);
        if(!src){Fail(il,loading,log,"missing CRI source");return false;}
        loading.originalVolume=il.ReadValue<float>(api.getVolume,src,1.f);
        Free(il,live);
        live=std::exchange(loading,Lease{});
        base=position=0.;lastGain=-1.f;
        started=running=ended=logged=false;
        Note(log,"CampusSoundPlayer ready "+std::string(live.cue->name));
        return true;
    }
    void Request(IL& il,std::string_view name,GakuLogService* log) {
        if(name.empty()) {if(Ready() || Pending() || Failed()) Retire(il);return;}
        if(Pending() && loading.cue->name!=name) Cancel(il,loading);
        if(Pending() || Active()==name || rejected==name) return;
        if(auto* cue=FindExamCue(name)) Begin(il,*cue,log);
    }
    // Pause only the photography BGM, never mute CRI MasterOut during exam playback.
    void Scene(IL& il,bool suppress) {
        if(!pausedScene && !suppress) return;
        if(!api.valid) return;
        auto* bgm=il.Invoke(api.current,nullptr);
        if(pausedScene && (!suppress || il.gcTarget(pausedScene)!=bgm)) {
            if(bgm && il.gcTarget(pausedScene)==bgm && il.ReadBool(api.paused,bgm))
                il.InvokeSetter(api.resume,bgm,nullptr);
            Drop(il,pausedScene);
        }
        if(suppress && bgm && api.klass(bgm)==api.player &&
           (!live.player || bgm!=il.gcTarget(live.player)) && il.ReadBool(api.playing,bgm) &&
           !il.ReadBool(api.paused,bgm)) {
            if(!pausedScene) pausedScene=il.gcNew(bgm,false);
            if(pausedScene && !il.InvokeSetter(api.pause,bgm,nullptr)) Drop(il,pausedScene);
        }
    }
    void Shutdown(IL& il) {
        Scene(il,false); Retire(il); Poll(il,nullptr);
        if(Pending()) Free(il,loading);
    }
    void Tick(IL& il,bool play,bool repeat,float gain,double seek,GakuLogService* log) {
        if(!Ready()) return;
        auto* p=il.gcTarget(live.player);
        auto* src=il.Invoke(api.getSource,p);
        if(!src) return Fail(il,live,log,"source lost");
        if(seek>=0) {
            if(started && !il.InvokeSetter(api.sourceStop,src,nullptr))
                return Fail(il,live,log,"seek stop failed");
            base=position=std::clamp(seek,0.,Duration()-1./48000);
            lastGain=-1.f;
            started=running=ended=logged=false;
        }
        if(lastGain!=gain) {
            float value=live.originalVolume*gain; void* v[]{&value};
            if(!il.InvokeSetter(api.volume,src,v)) return Fail(il,live,log,"volume failed");
            lastGain=gain;
        }
        if(play && !started && !ended) {
            auto* cri=il.Invoke(api.getPlayer,src);
            int block=live.cue->Block(base),ms=live.cue->SeekMs(base);
            void* b[]{&block}; void* t[]{&ms};
            if(!cri || !il.InvokeSetter(api.setBlock,cri,b) ||
               !il.InvokeSetter(ms?api.playAt:api.play,p,ms?t:nullptr))
                return Fail(il,live,log,"play failed");
            started=running=true;playAtTick=GetTickCount64();
            Note(log,"start "+std::string(live.cue->name)+" block="+std::to_string(block)+" ms="+std::to_string(ms));
        }
        if(!started || ended) return;
        if(play!=running) {
            if(!il.InvokeSetter(play?api.resume:api.pause,p,nullptr))
                return Fail(il,live,log,"pause/resume failed");
            running=play;
            if(play) playAtTick=GetTickCount64();
        }
        if(!running) return;
        const auto ms=il.ReadValue<int64_t>(api.getTime,p,-1);
        if(ms<0 || !il.ReadBool(api.playing,p)) {
            if(GetTickCount64()-playAtTick>3000) Fail(il,live,log,"native clock unavailable");
            return;
        }
        if(!logged && ms>0) {
            Note(log,"playing "+std::string(live.cue->name)+" block="+
                std::to_string(il.ReadValue<int>(api.block,p,-1))+" timeMs="+std::to_string(ms));
            logged=true;
        }
        if(!logged && ms==0 && base>0.) return;
        const double next=live.cue->Position(live.cue->Readback(base,ms),true);
        if(next+.002<position && !repeat) {
            il.InvokeSetter(api.pause,p,nullptr);
            running=false;ended=true;position=Duration();
        } else position=next;
    }
};
}
