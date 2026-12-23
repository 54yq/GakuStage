#pragma once
#include "StageSwing.h"
#include "swing/SwingHost.hpp"
#include "../include/GkJsonLite.hpp"
#include <string>
#include <filesystem>
#include <fstream>
namespace GakuStage {
struct SwingConfigMonitor {
    std::filesystem::path file;
    uint64_t next{};
    unsigned revision{};
    int fix=-1,solver=-1,cap=-1;
    void Poll(bool loaded,uint64_t now){
        if(!loaded||file.empty()||now<next)return;
        next=now+1000;
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        if(!in||in.tellg()<=0||in.tellg()>2*1024*1024)return;
        std::string text(size_t(in.tellg()),'\0');
        in.seekg(0);
        if(!in.read(text.data(),text.size()))return;
        GakuMotion::jsonlite::Value cfg;
        std::string error;
        if(!GakuMotion::jsonlite::ParseText(text,cfg,error))return;
        int enabled=cfg.BoolPath("fixSwingPhysicsFramerate",false);
        int mode=cfg.IntPath("swingSolverMode",-1),fps=cfg.IntPath("targetFrameRate",-1);
        if(enabled!=fix||solver!=mode||cap!=fps){
            ++revision;
            fix=enabled;solver=mode;cap=fps;
        }
    }
};
inline SwingConfigMonitor swingConfig;
struct StagePhysics {
    int mode=2,hz=60,wind{},percent=100;
    bool interpolate=true,warm=true;
    bool Read(const GakuMotion::jsonlite::Value& v){
        mode=v.IntPath("physics",mode);
        // The old default (0) was fixed 60 Hz. Only explicit fixed mode opts in.
        if(mode==0)mode=2;
        hz=v.IntPath("hz",hz);
        wind=v.IntPath("wind",wind);
        percent=v.IntPath("percent",percent);
        interpolate=v.BoolPath("interpolate",interpolate);
        warm=v.BoolPath("warm",warm);
        return mode>=1&&mode<=3&&hz>=15&&hz<=240&&wind>=0&&wind<=2&&percent>=0&&percent<=200;
    }
    std::string Fields()const{
        return R"(,"physics":)"+std::to_string(mode)+R"(,"hz":)"+std::to_string(hz)+
            R"(,"wind":)"+std::to_string(wind)+R"(,"percent":)"+std::to_string(percent)+
            R"(,"interpolate":)"+(interpolate?"true":"false")+R"(,"warm":)"+(warm?"true":"false");
    }
    float Gain()const{return wind==1?0.f:wind==2?percent*.01f:1.f;}
};
struct StagePhysicsLink {
    bool opened{};
    StageSwingPolicy policy{};
    StageSwingStats stats{};
    uint64_t last{},count{},hits{};
    unsigned rate{};
    bool active{};
    void Open(){
        opened=true;
    }
    void Close(){
        if(opened)Swing::session.Close();
        *this={};
    }
    void Publish(){
        if(!opened)return;
        active=Swing::session.Publish(policy,stats);
        swingConfig.Poll(Swing::session.localify,GetTickCount64());
        if(!active){stats={};responding=false;last=rate=0;return;}
        auto now=GetTickCount64();
        if(!last||now-last>=1000){
            rate=last&&stats.steps>=count?unsigned((stats.steps-count)*1000./double(now-last)+.5):0;
            responding=last&&hits!=stats.matches;
            hits=stats.matches;count=stats.steps;last=now;
        }
    }
    bool responding{};
    std::string Status()const{
        return std::string(R"({"route":")")+Swing::session.route+R"(","localify":)"+
            (Swing::session.localify?"true":"false")+R"(,"fix":)"+std::to_string(swingConfig.fix)+
            R"(,"mismatch":)"+(Swing::session.mismatch?"true":"false")+
            R"(,"configRevision":)"+std::to_string(swingConfig.revision)+
            R"(,"service":)"+(active?"true":"false")+
            R"(,"ready":)"+(stats.available?"true":"false")+R"(,"responding":)"+(responding?"true":"false")+
            R"(,"bound":)"+std::to_string(stats.bound)+R"(,"rate":)"+std::to_string(rate)+
            R"(,"smooth":)"+(stats.smooth?"true":"false")+R"(,"steps":)"+std::to_string(stats.steps)+
            R"(,"holds":)"+std::to_string(stats.holds)+R"(,"matches":)"+std::to_string(stats.matches)+
            R"(,"nested":)"+std::to_string(stats.duplicates)+R"(,"repaired":)"+std::to_string(stats.repaired)+R"(,"warmSteps":)"+std::to_string(stats.warmSteps)+"}";
    }
};
}
