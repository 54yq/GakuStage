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
    void *getSource{}, *getCue{};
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
        std::string report;
        for(uintptr_t i=0;i<il.arrayLength(list);++i) {
            auto* p=items[i];
            if(!p || (!il.ReadBool(playing,p) && !il.ReadBool(paused,p))) continue;
            const auto cue=Cue(il,p);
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
