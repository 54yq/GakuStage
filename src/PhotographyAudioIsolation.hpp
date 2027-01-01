#pragma once
#include "UnityStageRuntime.hpp"
#include <algorithm>

namespace GakuStage {
// Photography can play ambience independently of GetCurrentBgmPlayer.
// Follow the playback ID, not the pooled GameObject, when releasing a pause.
class PhotographyAudioIsolation {
    friend struct PhotographyAudioTest;
    using IL = UnityIl2CppBridge;
    struct Lease { void* handle; uint32_t id; };
    std::vector<Lease> held;
    void *player{}, *info{}, *playback{}, *playing{}, *paused{}, *pause{}, *resume{};
    void *getSource{}, *getCue{}, *stop{};
    // Windows x64 IL2CPP: UniTask is a source reference and a short token.
    // A zero-initialized UniTask is completed. No audio player is allocated.
    struct Task { void* source; int16_t token; };
    using VoiceFn=Task(*)(void*,void*,int32_t,void*,void*,void*);
    static inline VoiceFn original{};
    static inline std::atomic<DWORD> ownerThread{};
    static inline PhotographyAudioIsolation* current{};
    IL* bridge{};
    GakuHookService hooks{};
    void* target{};
    void* lastWait{};
    void* invokeAction{};
    void (*readField)(void*,void*,void*){};
    unsigned stopped{},blocked{},passed{};
    bool attempted{};
    static bool IdleVoice(std::string_view cue) {
        return cue.starts_with("sud_vo_system_photo_") && cue.find("-wait-")!=cue.npos;
    }
    void StopIdle(IL& il,void* p) {
        if(stop && il.InvokeSetter(stop,p,nullptr) && !il.ReadBool(playing,p)) ++stopped;
    }
    bool WaitRequest(void* actor,void* id) const {
        if(!actor || !id) return false;
        auto name=LiveBundleMountRunner::ReadString(id);
        if(name.empty()) return false;
        if(name.find(L"-wait-")!=name.npos) return true;
        // The request can carry the master's voice ID instead of the final cue.
        void* picked{};
        if(lastWait && readField) readField(actor,lastWait,&picked);
        return picked && (picked==id || LiveBundleMountRunner::ReadString(picked)==name);
    }
    static Task Voice(void* actor,void* id,int32_t delay,void* done,void* ct,void* method) {
        if(ownerThread.load()==GetCurrentThreadId()) {
            auto* self=current;
            if(self && self->WaitRequest(actor,id)) {
                ++self->blocked;
                if(done) self->bridge->InvokeSetter(self->invokeAction,done,nullptr);
                return {};
            }
            if(self) ++self->passed;
        }
        return original(actor,id,delay,done,ct,method);
    }
    void* RequestEntry(IL& il) {
        auto* mod=GetModuleHandleW(L"GameAssembly.dll");
        auto from=reinterpret_cast<void*(*)(void*)>(GetProcAddress(mod,"il2cpp_class_from_type"));
        auto size=reinterpret_cast<int(*)(void*,uint32_t*)>(GetProcAddress(mod,"il2cpp_class_value_size"));
        auto field=reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(mod,"il2cpp_class_get_field_from_name"));
        auto type=reinterpret_cast<void*(*)(void*)>(GetProcAddress(mod,"il2cpp_field_get_type"));
        readField=reinterpret_cast<decltype(readField)>(GetProcAddress(mod,"il2cpp_field_get_value"));
        auto* actor=il.FindClass("Campus.Photography","PhotographyActor");
        auto* action=il.FindClass("System","Action");
        auto* str=il.FindClass("System","String");
        auto* task=il.FindClass("Cysharp.Threading.Tasks","UniTask");
        auto* token=il.FindClass("System.Threading","CancellationToken");
        auto* m=il.FindMethodWithParams(actor,"PlayVoiceAsync",4,"System.String","System.Int32");
        uint32_t alignment{};
        if(!m || !from || !size || !il.methodGetReturnType || !action || !str || !task || !token ||
           from(il.methodGetParam(m,2))!=action || from(il.methodGetParam(m,3))!=token ||
           from(il.methodGetReturnType(m))!=task || size(task,&alignment)!=sizeof(Task) ||
           size(token,&alignment)!=sizeof(void*)) return nullptr;
        invokeAction=il.classGetMethod(action,"Invoke",0);
        lastWait=field?field(actor,"_lastPlayingRandomVoiceId"):nullptr;
        if(lastWait && (!type || from(type(lastWait))!=str)) lastWait=nullptr;
        return invokeAction?*static_cast<void**>(m):nullptr;
    }
    ULONGLONG nextScan{};
    std::string lastReport;
    static constexpr uint32_t invalid = ~0u;
    bool Bind(IL& il) {
        if (player) return true;
        auto* cls=il.FindClass("Campus.Common.Sound","CampusSoundPlayer");
        if (!cls || !il.mFindObjectsOfType) return false;
        auto method=[&](const char* n){return il.classGetMethod(cls,n,0);};
        info=method("get_SoundInfo"); playback=method("get_PlayBack");
        playing=method("IsPlaying"); paused=method("IsPaused");
        pause=method("Pause"); resume=method("Unpause");
        stop=method("Stop");
        getSource=method("get_Source");
        if(auto* source=il.FindClass("CriWare","CriAtomSource"))
            getCue=il.classGetMethod(source,"get_cueName",0);
        if(!info || !playback || !playing || !paused || !pause || !resume) return false;
        player=cls;
        return true;
    }
    static bool SceneCue(std::string_view name) {
        if(name.empty() || name.starts_with("sud_bgm_produce_")) return false;
        return name.starts_with("sud_bgm_") || name.starts_with("sud_se_adv_env") ||
               name.starts_with("sud_se_general_photo_background_") ||
               name.starts_with("sud_music_") || name.starts_with("sud_song_");
    }
    std::string Cue(IL& il,void* p) const {
        // Campus.Common.SoundInfo is a value type with cueSheetName and cueName
        // as its first two string references. Read the boxed value before other calls.
        struct Names { void* sheet; void* cue; };
        auto names=il.ReadValue<Names>(info,p,{});
        auto value=LiveBundleMountRunner::ReadString(names.cue);
        if(value.empty()) value=LiveBundleMountRunner::ReadString(names.sheet);
        if(value.empty() && getSource && getCue)
            if(auto* source=il.Invoke(getSource,p))
                value=LiveBundleMountRunner::ReadString(il.Invoke(getCue,source));
        std::string key;
        for (auto ch : value) {
            if (ch > 127) return {};
            key.push_back(static_cast<char>(ch));
        }
        return key;
    }
public:
    void VoiceGate(IL& il,const GakuHostApi& host,bool active,const GakuLogService* log) {
        if(!active) {
            ownerThread.store(0);
            current=nullptr;
            if(target && hooks.release(hooks.context,target)==GAKU_OK) target=nullptr;
            attempted=false;
            return;
        }
        if(!attempted && il.ready) {
            attempted=true;
            auto* entry=RequestEntry(il);
            int result=-1;
            if(!target && entry && host.queryService &&
               host.queryService(host.hostContext,GAKU_SERVICE_HOOKS,1,sizeof(hooks),&hooks)==GAKU_OK &&
               hooks.acquire && hooks.release) {
                result=hooks.acquire(hooks.context,entry,reinterpret_cast<void*>(&Voice),
                    reinterpret_cast<void**>(&original));
                if(result==GAKU_OK) target=entry;
            }
            if(log && log->write) {
                auto msg="[GakuStage][ExamSceneAudio] idleVoice request="+std::to_string(target!=nullptr)+
                    " signature="+std::to_string(entry!=nullptr)+" result="+std::to_string(result)+
                    " picker="+std::to_string(lastWait && readField);
                log->write(log->context,GAKU_LOG_INFO,msg.c_str());
            }
        }
        if(target) {bridge=&il;current=this;ownerThread.store(GetCurrentThreadId());}
    }
    size_t Count() const { return held.size(); }
    void Tick(IL& il,bool active,const GakuLogService* log) {
        if(!active && held.empty()) {nextScan=0;lastReport.clear();return;}
        if(!Bind(il)) return;
        std::erase_if(held,[&](const Lease& lease){
            auto* p=il.gcTarget(lease.handle);
            if(p && il.ReadValue<uint32_t>(playback,p,invalid)==lease.id) {
                if(active) {
                    if(!il.ReadBool(paused,p) && il.ReadBool(playing,p)) il.InvokeSetter(pause,p,nullptr);
                    return false;
                }
                if(il.ReadBool(paused,p)) il.InvokeSetter(resume,p,nullptr);
            }
            il.gcFree(lease.handle);
            return true;
        });
        if(!active) {nextScan=0;lastReport.clear();return;}
        const auto now=GetTickCount64();
        if(now<nextScan) return;
        nextScan=now+500;
        bool inactive=false;
        void* args[]{il.typeGetObject(il.classGetType(player)),&inactive};
        auto* list=args[0]?il.Invoke(il.mFindObjectsOfType,nullptr,args):nullptr;
        auto* pin=list?il.gcNew(list,true):nullptr;
        if(!pin) return;
        auto** items=reinterpret_cast<void**>(static_cast<char*>(list)+32);
        std::string report=" idleBlocked="+std::to_string(blocked)+" voicePassed="+std::to_string(passed)+
            " idleStopped="+std::to_string(stopped);
        for(uintptr_t i=0;i<il.arrayLength(list);++i) {
            auto* p=items[i];
            if(!p || (!il.ReadBool(playing,p) && !il.ReadBool(paused,p))) continue;
            const auto cue=Cue(il,p);
            if(IdleVoice(cue) && !il.ReadBool(paused,p)) {
                StopIdle(il,p);
                report+=" "+cue.substr(0,72)+(il.ReadBool(playing,p)?"[playing]":"[stopped]");
                continue;
            }
            const auto id=il.ReadValue<uint32_t>(playback,p,invalid);
            if(SceneCue(cue) && id!=invalid && !il.ReadBool(paused,p) &&
               std::none_of(held.begin(),held.end(),[&](auto& e){return il.gcTarget(e.handle)==p;})) {
                if(auto* h=il.gcNew(p,false)) {
                    if(il.InvokeSetter(pause,p,nullptr)) held.push_back({h,id});
                    else il.gcFree(h);
                }
            }
            if(report.size()<350) report+=" "+cue.substr(0,72)+(il.ReadBool(paused,p)?"[paused]":"[playing]");
        }
        il.gcFree(pin);
        if(log && log->write && report!=lastReport) {
            lastReport=report;
            auto msg="[GakuStage][ExamSceneAudio] owned="+std::to_string(held.size())+report;
            log->write(log->context,GAKU_LOG_INFO,msg.c_str());
        }
    }
};
}
