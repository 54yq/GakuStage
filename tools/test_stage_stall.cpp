#include "../src/StageStall.hpp"
#include <windows.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>

using namespace GakuStage;
int main() {
    CameraWriteWatchdog w;
    w.Arm(100);
    assert(!w.Expired(3099) && w.Expired(3100)); // no initial confirmation
    w.Written(10000);
    assert(!w.Expired(10016));
    assert(!w.Expired(17167) && w.grace); // 7051ms catch-up + capped step
    w.Written(17180);
    assert(!w.grace && !w.Expired(17195));
    for (int i=17196;i<20180;++i) assert(!w.Expired(i));
    assert(w.Expired(20200) && !w.grace);
    w.Written(25000);
    assert(!w.Expired(27999) && w.grace);
    assert(!w.Expired(28748) && w.Expired(28749));
    assert(w.Expired(39000)); // no repeated renewal
    w.Arm(40000);
    assert(w.Expired(47000));
    w.Written(50000);
    assert(!w.Expired(58000));
    w.Written(58001);
    assert(!w.Expired(65000) && w.grace);
    w={};
    assert(!w.confirmed && !w.grace && !w.deadline);

    StallSample s;
    s.Begin(100); assert(!s.Finish(105,true));
    s.Begin(7256); s.Mark("lock",7256); s.Mark("camera",7276);
    assert(s.Finish(7278,true) && s.outside==7151 && s.longest==20);
    assert(!std::strcmp(s.phase,"camera"));
    s.Begin(7300); assert(!s.Finish(7600,true)); // rate limit
    s.Begin(7610); s.Mark("actors",14610);
    assert(s.Finish(14620,true) && s.outside==10 && s.longest==7000);
    assert(!s.Finish(15000,false));
    s.Begin(40000); assert(!s.Finish(40010,true) && !s.outside);
    s.Begin(40020); assert(!s.Finish(40269,true));
    s.Begin(40280); assert(s.Finish(40530,true));

    constexpr int count=1000000;
    s={};
    auto start=std::chrono::steady_clock::now();
    unsigned reports=0;
    for(int i=0;i<count;++i){
        s.Begin(GetTickCount64());
        for(int j=0;j<12;++j) s.Mark("phase",GetTickCount64());
        reports+=s.Finish(GetTickCount64(),true);
    }
    double ns=std::chrono::duration<double,std::nano>(
        std::chrono::steady_clock::now()-start).count()/count;
    std::printf("PASS stall / watchdog, timer loop %.1f ns per iteration, reports=%u, last=%llu",ns,reports,s.longest);
}
