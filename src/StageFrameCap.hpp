#pragma once
#include "StagePaths.hpp"
#include "StagePhysics.hpp"
#include "UnityStageRuntime.hpp"
#include "../include/GkJsonLite.hpp"
#include "StageFsr.hpp"
#include <array>
#include <fstream>
#include <chrono>
#include <thread>
namespace GakuStage {
class StageFrameCap {
    static constexpr std::array<std::string_view,8> names{"game","60","30","90","120","144","165","240"};
    static constexpr int rates[]{0,60,30,90,120,144,165,240};
    bool fallback{};
    int selected{1}, applied{};
    std::filesystem::path path;
    bool limited{};
    uint64_t nextCheck{};
    struct Setting {
        void *get{}, *set{};
        int saved{}, written{};
        bool owned{},blocked{};
        int rejectedValue{};
        template<class IL> bool Update(IL& il,bool active,int target,const char* type,const char* getter,const char* setter){
            if(!active && !owned)return true;
            if(!get || !set){
                auto c=il.FindClass("UnityEngine",type);
                if(!c)return false;
                get=il.classGetMethod(c,getter,0);
                set=il.classGetMethod(c,setter,1);
                if(!get || !set)return false;
            }
            auto read=[&]()->int*{
                auto box=il.Invoke(get,nullptr);
                return box?static_cast<int*>(il.objectUnbox(box)):nullptr;
            };
            auto current=read();
            if(!current)return false;
            // An external owner took over. Observe it without repeatedly
            // calling a setter that is redirected by another plugin.
            if(owned && *current!=written){
                owned=false;
                blocked=active;
                rejectedValue=*current;
            }
            if(!active){
                if(!owned)return true;
                target=saved;
            }
            if(*current==target){blocked=false;if(!active)owned=false;return true;}
            if(active && blocked && *current==rejectedValue)return false;
            blocked=false;
            if(!owned)saved=*current;
            void* args[]{&target};
            il.Invoke(set,nullptr,args);
            auto result=read();
            if(!result || *result!=target){
                if(active && result){
                    rejectedValue=*result;
                    blocked=true;
                    if(owned && written!=*result)owned=false;
                }
                return false;
            }
            written=target;
            owned=active;
            return true;
        }
    } fps,sync;
public:
    // Stage and a borrowed Motion export keep separate restoration state.
    struct CaptureClock {
        float (*get)(){};
        void (*set)(float){};
        float saved{},written{};
        bool owned{};
        bool Begin(unsigned fps,bool requireIdle=false){
            if(fps!=60 && fps!=120)return false;
            if(requireIdle && owned)return false;
            const float step=1.f/fps;
            if(!get || !set){
                auto module=GetModuleHandleW(L"GameAssembly.dll");
                auto resolve=module?reinterpret_cast<void*(*)(const char*)>(GetProcAddress(module,"il2cpp_resolve_icall")):nullptr;
                if(!resolve)return false;
                get=reinterpret_cast<decltype(get)>(resolve("UnityEngine.Time::get_captureDeltaTime"));
                set=reinterpret_cast<decltype(set)>(resolve("UnityEngine.Time::set_captureDeltaTime"));
                if(!get || !set)return false;
            }
            saved=get();
            if(!std::isfinite(saved) || saved<0 || (requireIdle && saved!=0))return false;
            set(step);
            written=get();
            owned=written!=saved;
            if(std::isfinite(written) && std::abs(written-step)<1.e-6f)return true;
            set(saved);owned=false;return false;
        }
        void Restore(){
            if(!owned)return;
            if(get()==written)set(saved);
            owned=get()==written;
        }
    };
private:
    CaptureClock capture;
    // Optional URP render scale, owned only for an explicitly accelerated export.
    void *pipelinePin{}, *getScale{}, *setScale{};
    float originalScale{}, appliedScale{};
    friend struct OfflineClockTest;
    static int Parse(std::string_view value) {
        for (int i=0; i<int(names.size()); ++i) if (names[i]==value) return i;
        return -1;
    }
public:
    StagePhysics physics;
    StageFsr fsr;
    StageFsr::Runtime upscaler;
    void Load(const std::filesystem::path& plugins) {
        path=StageConfigDirectory(plugins)/L"FrameRate.json";
        selected=0;
        physics={};fsr={};
        std::ifstream file(path,std::ios::binary);
        char text[1025]{};
        if (!file || file.read(text,sizeof text) || !file.eof()) return;
        GakuMotion::jsonlite::Value config;
        std::string error;
        if (GakuMotion::jsonlite::ParseText(text,config,error) && config.IsObject()) {
            fsr.Read(config);
            if(!physics.Read(config))physics={};
            const auto value=config.StringPath("mode","");
            if(value=="unlimited"){
                file.close();
                Save("60");
                return;
            }
            const int mode=Parse(value);
            if (mode>=0) selected=mode;
        }
    }
    const char* Save(std::string_view value,const GakuMotion::jsonlite::Value* config=nullptr) {
        auto next=physics;
        auto graphics=fsr;
        if(config&&!graphics.Read(*config))return "FSR 档位或锐化超出范围。";
        if(config && !next.Read(*config))return "物理频率应为 15–240 Hz，风力应为 0–200%。";
        const int mode=Parse(value);
        if (mode<0) return "未知的最大帧率模式。";
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(),ec);
        if (ec) return "无法创建最大帧率配置目录。";
        auto temp=path;
        temp+=L".tmp";
        std::ofstream file(temp,std::ios::binary|std::ios::trunc);
        file<<"{\"mode\":\""<<names[mode]<<"\""<<next.Fields()<<graphics.Fields()<<"}\n";
        file.close();
        if (!file || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            return "最大帧率配置保存失败，已保留原设置。";
        physics=next;fsr=graphics;
        selected=mode;
        fps.blocked=sync.blocked=false;
        nextCheck=0;
        return nullptr;
    }

    std::string Status() const {
        return std::string("{\"mode\":\"")+std::string(names[selected])+
          "\",\"overridden\":"+(limited?"true":"false")+physics.Fields()+fsr.Fields()+R"(,"fsrStatus":")"+upscaler.status+"\""+R"(,"fallback":)"+(fallback?"true":"false")+"}";
    }
    template<class IL> int Tick(IL& il,bool mounted,uint64_t now,bool unavailable=false,bool offline=false){
        if(!offline)capture.Restore();
        fallback=mounted&&unavailable&&physics.mode==1&&(selected==0||rates[selected]>60);
        const int mode=mounted?(offline?7:fallback?1:selected):0;
        if(mode!=applied || now>=nextCheck){
            nextCheck=now+500;
            if(mode!=applied)fps.blocked=sync.blocked=false;
            applied=mode;
            const bool v=sync.Update(il,mode!=0,0,"QualitySettings","get_vSyncCount","set_vSyncCount");
            const bool f=fps.Update(il,mode!=0,rates[mode],"Application","get_targetFrameRate","set_targetFrameRate");
            limited=!v || !f;
        }
        return limited && mode!=0 ? rates[mode] : 0;
    }
    bool BeginOffline(unsigned fps){return capture.Begin(fps);}
    void ScaleForExport(UnityIl2CppBridge& il,float ratio){
        if(ratio>=1 || pipelinePin)return;
        auto* graphics=il.FindClass("UnityEngine.Rendering","GraphicsSettings");
        auto* type=il.FindClass("UnityEngine.Rendering.Universal","UniversalRenderPipelineAsset");
        auto* current=graphics?il.classGetMethod(graphics,"get_currentRenderPipeline",0):nullptr;
        auto* pipeline=current?il.Invoke(current,nullptr):nullptr;
        auto module=GetModuleHandleW(L"GameAssembly.dll");
        auto klass=module?reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_object_get_class")):nullptr;
        if(!klass || !pipeline || !type || klass(pipeline)!=type)return;
        getScale=il.classGetMethod(type,"get_renderScale",0);
        setScale=il.classGetMethod(type,"set_renderScale",1);
        if(!getScale || !setScale)return;
        originalScale=il.ReadValue<float>(getScale,pipeline,NAN);
        if(!(originalScale>ratio && originalScale<=2))return;
        pipelinePin=il.gcNew(pipeline,false);
        if(!pipelinePin)return;
        void* args[]{&ratio};
        il.InvokeSetter(setScale,pipeline,args);
        appliedScale=il.ReadValue<float>(getScale,pipeline,ratio);
    }
    float ExportScale()const{return pipelinePin?appliedScale:0;}
    void RestoreScale(UnityIl2CppBridge& il){
        if(!pipelinePin)return;
        auto* pipeline=il.gcTarget(pipelinePin);
        if(pipeline && il.ReadValue<float>(getScale,pipeline,NAN)==appliedScale){
            void* args[]{&originalScale};
            il.InvokeSetter(setScale,pipeline,args);
        }
        il.gcFree(pipelinePin);pipelinePin=nullptr;
    }
    float CaptureStep()const{return capture.get?capture.get():0.f;}
    static void Pace(int rate){
        using Clock=std::chrono::steady_clock;
        struct Timer {
            Clock::time_point deadline{};
            int previousRate{};
            HANDLE h=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_MODIFY_STATE|SYNCHRONIZE);
            ~Timer(){if(h)CloseHandle(h);}
        };
        static thread_local Timer timer;
        auto& deadline=timer.deadline;
        auto& previousRate=timer.previousRate;
        const auto now=Clock::now();
        if(rate!=previousRate || !rate){
            previousRate=rate;
            deadline=now;
            return;
        }
        // Advance from the scheduled instant, not from the wakeup. After
        // a stall rebase instead of running physics ticks back to back.
        deadline+=std::chrono::nanoseconds(1000000000/rate);
        if(now>=deadline){deadline=now;return;}
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(deadline-Clock::now()).count();
        if(ns>0){
            LARGE_INTEGER due{};
            due.QuadPart=-((ns+99)/100);
            if(timer.h && SetWaitableTimer(timer.h,&due,0,nullptr,nullptr,FALSE))
                WaitForSingleObject(timer.h,50);
            if(Clock::now()<deadline)std::this_thread::sleep_until(deadline);
        }
        const auto woke=Clock::now();
        if(woke-deadline>std::chrono::milliseconds(3))deadline=woke;
    }
};
}
