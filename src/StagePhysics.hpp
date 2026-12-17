#pragma once
#include "StageSwing.h"
#include "../include/GkJsonLite.hpp"
#include <string>
namespace GakuStage {
struct StagePhysics {
    int mode{},hz=60,wind{},percent=100;
    bool interpolate=true,warm=true;
    bool Read(const GakuMotion::jsonlite::Value& v){
        mode=v.IntPath("physics",mode);
        hz=v.IntPath("hz",hz);
        wind=v.IntPath("wind",wind);
        percent=v.IntPath("percent",percent);
        interpolate=v.BoolPath("interpolate",interpolate);
        warm=v.BoolPath("warm",warm);
        return mode>=0&&mode<=2&&hz>=15&&hz<=240&&wind>=0&&wind<=2&&percent>=0&&percent<=200;
    }
    std::string Fields()const{
        return R"(,"physics":)"+std::to_string(mode)+R"(,"hz":)"+std::to_string(hz)+
            R"(,"wind":)"+std::to_string(wind)+R"(,"percent":)"+std::to_string(percent)+
            R"(,"interpolate":)"+(interpolate?"true":"false")+R"(,"warm":)"+(warm?"true":"false");
    }
    float Gain()const{return wind==1?0.f:wind==2?percent*.01f:1.f;}
};
struct StagePhysicsLink {
    StageSwingFn send{};
    StageSwingPolicy policy{};
    StageSwingStats stats{};
    uint64_t last{},count{},hits{};
    unsigned rate{};
    bool active{};
    void Open(){
        if(auto h=GetModuleHandleW(L"GakuLocalify.dll"))
            send=reinterpret_cast<StageSwingFn>(GetProcAddress(h,"Z_GakuLocalify_StageSwingV1"));
    }
    void Close(){
        if(send && active){ StageSwingPolicy clear; send(&clear,nullptr); }
        *this={};
    }
    void Publish(){
        if(!send)return;
        active=send(&policy,&stats);
        auto now=GetTickCount64();
        if(!last||now-last>=1000){
            rate=last&&stats.steps>=count?unsigned((stats.steps-count)*1000./double(now-last)+.5):0;
            responding=last&&hits!=stats.matches;
            hits=stats.matches;count=stats.steps;last=now;
        }
    }
    bool responding{};
    std::string Status()const{
        return std::string(R"({"service":)")+(active?"true":"false")+
            R"(,"ready":)"+(stats.available?"true":"false")+R"(,"responding":)"+(responding?"true":"false")+
            R"(,"bound":)"+std::to_string(stats.bound)+R"(,"rate":)"+std::to_string(rate)+
            R"(,"smooth":)"+(stats.smooth?"true":"false")+R"(,"steps":)"+std::to_string(stats.steps)+
            R"(,"holds":)"+std::to_string(stats.holds)+R"(,"matches":)"+std::to_string(stats.matches)+
            R"(,"nested":)"+std::to_string(stats.duplicates)+R"(,"repaired":)"+std::to_string(stats.repaired)+R"(,"warmSteps":)"+std::to_string(stats.warmSteps)+"}";
    }
};
}
